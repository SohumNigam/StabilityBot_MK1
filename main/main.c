#include <stdio.h>
#include <esp_log.h>
//#include "driver/i2c_master.h"
#include "esp_timer.h"
#include "math.h"

#include "bmi320.h"
#include "motors.h"
#include "telemetry.h"
#include "AS5600.h"

#include "esp_wifi.h"
#include "esp_event.h"
#include "nvs_flash.h"

#include "esp_spiffs.h"


#define WIFI_SSID "RobotAP"
#define WIFI_PASS "robot1234"

float target_angle = 93.0f;



//Paste LQR calculated values here:
#define K1 (-69.1295f)
#define K2 (-5.9151f)
#define K3 (-1.407172f)
#define K4 (-5.441497f)
#define K5 (0.750000f)

#define ENC_SIGN_L ( 1.0f)
#define ENC_SIGN_R (-1.0f) // mirrored motor; flip if both don't count the same direction
#define V_ALPHA 0.9f       // velocity low-pass: 1.0 = no filtering, smaller = smoother but laggier

#define CTRL_SIGN (-1.0f)   // flip to -1.0f if the bench sign test fails

#define DEG2RAD 0.01745329f

#define M_PER_TURN 0.20263f  // wheel circumference, m
#define TRACK_M    0.15f     // distance between wheel centres, m (MEASURE)
#define YAW_SIGN   (-1.0f)    // flip to -1.0f if the yaw bench test fails
#define YAW_MAX    0.15f     // most of u that yaw may use

#define TAG "MAIN"

void wifi_init_softap(void) {
    nvs_flash_init();
    esp_netif_init();
    esp_event_loop_create_default();
    esp_netif_create_default_wifi_ap();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_wifi_init(&cfg);

    wifi_config_t ap_config = {
        .ap = {
            .ssid          = WIFI_SSID,
            .password      = WIFI_PASS,
            .ssid_len      = strlen(WIFI_SSID),
            .max_connection = 2,
            .authmode      = WIFI_AUTH_WPA2_PSK,
        },
    };
    esp_wifi_set_mode(WIFI_MODE_AP);
    esp_wifi_set_config(WIFI_IF_AP, &ap_config);
    esp_wifi_start();
    // Connect to http://192.168.4.1 on your phone/laptop to see telemetry data
}


void spiffs_init(void) {
    esp_vfs_spiffs_conf_t conf = {
        .base_path = "/web",
        .partition_label = "storage",
        .max_files = 5,
        .format_if_mount_failed = true
    };

    esp_err_t ret = esp_vfs_spiffs_register(&conf);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "SPIFFS mount failed: %s", esp_err_to_name(ret));
    }
}

//Imu pins
#define BMI320_PIN_SCK   GPIO_NUM_25
#define BMI320_PIN_MOSI  GPIO_NUM_26
#define BMI320_PIN_MISO  GPIO_NUM_27
#define BMI320_PIN_CS    GPIO_NUM_4

#define RAD_TO_DEG 57.2957795f

#define motor_min_speed 35 // minimum speed to overcome static friction

static inline float clampf(float x, float lo, float hi) {
    return (x < lo) ? lo : (x > hi) ? hi : x;
}

static inline int clampi(int x, int lo, int hi) {
    return (x < lo) ? lo : (x > hi) ? hi : x;
}

// u in -1..1 to a motor command, with the deadband offset
static inline int u_to_speed(float u) {
    float ramp = fminf(fabsf(u) / 0.05f, 1.0f);   // offset fades in over u = 0 to 0.05
    float mag  = motor_min_speed * ramp + fabsf(u) * (255 - motor_min_speed);
    return clampi((int)copysignf(mag, u), -255, 255);
}


motor_t motor_left = {
    .channel = 0,
    .timer = 0,
    .pin_a = 15,
    .pin_b = 12,
    .en_pin = 14
};

motor_t motor_right = {
    .channel = 1,
    .timer = 1,
    .pin_a = 13,
    .pin_b = 33,
    .en_pin = 32
};


//encoders
AS5600_t enc_l;
AS5600_t enc_r;

float diff = 0.0f;  // difference between left and right encoder readings, for LQR control

//imu
bmi320_t dev;

static int64_t last_time = 0;

float prev_err = 0.0f;

float total_error = 0.0f; // for integral term



int motor_speed_l;
int motor_speed_r;



void control_task(void *arg){
    
    last_time = esp_timer_get_time();
    TickType_t last_wake = xTaskGetTickCount();

    float x_turns = 0.0f, x_prev = 0.0f, v_turns = 0.0f;
    AS5600_reset_position(&enc_l);
    AS5600_reset_position(&enc_r);
    AS5600_update_position(&enc_l, NULL);   // re-seeds the tracker so count = 0 here
    AS5600_update_position(&enc_r, NULL);
    
    while (1) {
        



        //IMU calclulations
        int64_t now = esp_timer_get_time();
        float dt = (now - last_time) / 1000000.0f; // convert to seconds
        last_time = now;

        if (bmi320_read_data(&dev, dt) != ESP_OK) {
            vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(5));
            continue;
        }

        //ESP_LOGI(TAG, "Accel: X: %.2f, Y: %.2f, Z: %.2f | Gyro: X: %.2f, Y: %.2f, Z: %.2f | Pitch: %.2f | dt: %.3f ms",
          //       dev.accel_x, dev.accel_y, dev.accel_z,
            //     dev.gyro_x, dev.gyro_y, dev.gyro_z,
              //   dev.y, dt * 1000.0f);

        
        float err = dev.y - target_angle;
        float err_dot = dev.gyro_x;

        float err_rad = err * DEG2RAD;
        float err_dot_rad = err_dot * DEG2RAD;

        if (fabsf(err_rad) > 0.52f) {
            // Fallen over: keep position pinned at zero so "x = 0" means
            // "where I was when I got picked back up".
            AS5600_reset_position(&enc_l);
            AS5600_reset_position(&enc_r);
            AS5600_update_position(&enc_l, NULL);
            AS5600_update_position(&enc_r, NULL);
            x_turns = x_prev = v_turns = 0.0f;
            diff = 0.0f;
        } else {
            esp_err_t el = AS5600_update_position(&enc_l, NULL);
            esp_err_t er = AS5600_update_position(&enc_r, NULL);

            if (el == ESP_OK && er == ESP_OK) {

                x_turns = 0.5f * (ENC_SIGN_L * AS5600_total_revolutions(&enc_l)
                                + ENC_SIGN_R * AS5600_total_revolutions(&enc_r));
                float v_raw = (x_turns - x_prev) / dt;
                v_turns += V_ALPHA * (v_raw - v_turns);
                x_prev = x_turns;

                diff = ENC_SIGN_L * AS5600_total_revolutions(&enc_l)
                           - ENC_SIGN_R * AS5600_total_revolutions(&enc_r);

            }   // on a failed read, hold the last values rather than inject a spike
        }

        //LQR control calculations

        float u = CTRL_SIGN * -(K1*err_rad + K2*err_dot_rad + K3*x_turns + K4*v_turns);

        float psi = diff * M_PER_TURN / TRACK_M;                  // heading error, rad
        float u_yaw = clampf(YAW_SIGN * K5 * psi, -YAW_MAX, YAW_MAX);

        
        if (fabsf(err_rad) > 0.52f) {
            motor_speed_l = 0;
            motor_speed_r = 0;
        } else {
            motor_speed_l = u_to_speed(u + u_yaw);
            motor_speed_r = u_to_speed(u - u_yaw);
        }

        set_motor_speed(&motor_left, motor_speed_l);
        set_motor_speed(&motor_right, motor_speed_r);




        if (xSemaphoreTake(g_telemetry_mutex, 0) == pdTRUE) {
            g_telemetry.pitch        = dev.y;
            g_telemetry.err          = err;
            g_telemetry.total_offset = u;
            g_telemetry.motor_speed_l = motor_speed_l;
            g_telemetry.motor_speed_r = motor_speed_r;
            g_telemetry.dt_ms        = dt * 1000.0f;
            g_telemetry.term1 = -CTRL_SIGN * K1 * err_rad;
            g_telemetry.term2 = -CTRL_SIGN * K2 * err_dot_rad;
            g_telemetry.term3 = -CTRL_SIGN * K3 * x_turns;
            g_telemetry.term4 = -CTRL_SIGN * K4 * v_turns;
            g_telemetry.term5 = u_yaw;
            g_telemetry.k1           = K1;
            g_telemetry.k2           = K2;
            g_telemetry.k3           = K3;
            g_telemetry.k4           = K4;
            g_telemetry.k5           = K5;
            xSemaphoreGive(g_telemetry_mutex);
        }

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(5));  // 200 Hz control loop

    }
}


void telemetry_task(void *arg) {
    while (1) {
        ws_broadcast_telemetry();
        vTaskDelay(pdMS_TO_TICKS(50));  // 20 Hz broadcast
    }
}





static void i2c_scan(i2c_port_num_t port, int sda, int scl) {
    i2c_master_bus_config_t cfg = {
        .i2c_port = port,
        .sda_io_num = sda,
        .scl_io_num = scl,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,   // on purpose: rules out missing pull-ups
    };
    i2c_master_bus_handle_t bus;
    if (i2c_new_master_bus(&cfg, &bus) != ESP_OK) { printf("bus create failed\n"); return; }
    printf("Scan port %d (SDA %d, SCL %d):\n", port, sda, scl);
    for (uint8_t a = 0x08; a < 0x78; a++) {
        if (i2c_master_probe(bus, a, 50) == ESP_OK) printf("  found 0x%02X\n", a);
    }
    i2c_del_master_bus(bus);   // frees the port so AS5600_init can claim it afterwards
}



void app_main(void)
{
    
    //IMU init, calibration, and sanity check

    bmi320_accel_config_t accel_cfg = {
        .odr = BMI3_ODR_200HZ,
        .bandwidth = BMI3_BW_ODR_OVER_2,
        .range = BMI3_ACC_RANGE_8G,
        .mode = BMI3_MODE_NORMAL
    };
    
    bmi320_gyro_config_t gyro_cfg = {
        .odr = BMI3_ODR_200HZ,
        .bandwidth = BMI3_BW_ODR_OVER_2,
        .range = BMI3_GYR_RANGE_2000DPS,
        .mode = BMI3_MODE_NORMAL
    };

    esp_err_t err = bmi320_init(&dev, SPI2_HOST, BMI320_PIN_MISO, BMI320_PIN_MOSI, BMI320_PIN_SCK, BMI320_PIN_CS, 1000000, &accel_cfg, &gyro_cfg);//1 Mhz SPI speed
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "bmi320_init failed: %s", esp_err_to_name(err));
        return;
    }
    
    
    motor_init(&motor_left);
    motor_init(&motor_right);

    AS5600_config_t cfg_l = {
        .port = I2C_NUM_0,
        .sda = 18,
        .scl = 19,
        .scl_speed_hz = 400000,
        .enable_internal_pullup = false,  // true only if your board has no external pull-ups
    };
    AS5600_config_t cfg_r = {
        .port = I2C_NUM_1,
        .sda = 22,
        .scl = 23,
        .scl_speed_hz = 400000,
        .enable_internal_pullup = false,  // true only if your board has no external pull-ups
    };

    i2c_scan(I2C_NUM_0, 18, 19);
    i2c_scan(I2C_NUM_1, 22, 23);

    esp_err_t el = AS5600_init(&enc_l, &cfg_l);
    esp_err_t er = AS5600_init(&enc_r, &cfg_r);
    if (el != ESP_OK || er != ESP_OK) { ESP_LOGE(TAG, "encoder init failed"); return; }

    bool md_l = false, md_r = false;
    AS5600_magnet_detected(&enc_l, &md_l);
    AS5600_magnet_detected(&enc_r, &md_r);
    printf("Encoder L magnet: %s | R magnet: %s\n", md_l ? "YES" : "NO", md_r ? "YES" : "NO");

    AS5600_update_position(&enc_l, NULL);
    AS5600_update_position(&enc_r, NULL);

    spiffs_init();

    wifi_init_softap();
    ws_server_start();
    
    xTaskCreatePinnedToCore(control_task,   "control_task", 4096, NULL, 10, NULL, 1);  // core 1
    xTaskCreatePinnedToCore(telemetry_task, "telemetry",    4096, NULL, 3,  NULL, 0);  // core 0
    
    


}
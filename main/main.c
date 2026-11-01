#include <stdio.h>
#include <esp_log.h>
//#include "driver/i2c_master.h"
#include "esp_timer.h"
#include "math.h"

#include "bmi320.h"
#include "motors.h"
#include "telemetry.h"

#include "esp_wifi.h"
#include "esp_event.h"
#include "nvs_flash.h"

#include "esp_spiffs.h"


#define WIFI_SSID "RobotAP"
#define WIFI_PASS "robot1234"

float target_angle = 93.0f;

#define BOOST            0.0f   // 0 = off; 0.8 means angle gain grows up to 1.8x
#define BOOST_START_DEG  6.0f   // no boost below this error, so the center is unchanged
#define BOOST_FULL_DEG   12.0f   // full boost at this error

#define K1 (-41.0339f)
#define K2 (-2.2966f)
#define CTRL_SIGN (-1.0f)   // flip to -1.0f if the bench sign test fails

#define DEG2RAD 0.01745329f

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
};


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





bmi320_t dev;

static int64_t last_time = 0;

float prev_err = 0.0f;

float total_error = 0.0f; // for integral term

int motor_speed;

void control_task(void *arg){
    
    last_time = esp_timer_get_time();
    TickType_t last_wake = xTaskGetTickCount();
    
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

        //LQR control calculations
        float x     = (fabsf(err) - BOOST_START_DEG) / (BOOST_FULL_DEG - BOOST_START_DEG);
        float boost = 1.0f + BOOST * clampf(x, 0.0f, 1.0f);
        float u = CTRL_SIGN * -(K1 * boost * err_rad + K2 * err_dot_rad);


        /*
        if (fabsf(err_rad) > 0.52f) {
            motor_speed = 0;
        } else {
            float ramp = fminf(fabsf(u) / 0.05f, 1.0f);        // offset fades in over u = 0 to 0.05
            float mag  = motor_min_speed * ramp + fabsf(u) * (255 - motor_min_speed);
            motor_speed = (int)copysignf(mag, u);
        }
        */


        motor_speed = clampi((int)(u * 255.0f), -255, 255);

        set_motor_speed(&motor_left, motor_speed);
        set_motor_speed(&motor_right, motor_speed);




        if (xSemaphoreTake(g_telemetry_mutex, 0) == pdTRUE) {
            g_telemetry.pitch        = dev.y;
            g_telemetry.err          = err;
            g_telemetry.total_offset = u;
            g_telemetry.motor_speed  = motor_speed;
            g_telemetry.dt_ms        = dt * 1000.0f;
            g_telemetry.term1 = -CTRL_SIGN * K1 * boost * err_rad;
            g_telemetry.term2 = -CTRL_SIGN * K2 * err_dot_rad;
            g_telemetry.k1           = K1;
            g_telemetry.k2           = K2;
            xSemaphoreGive(g_telemetry_mutex);
        }

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(5));  // 100 Hz control loop

    }
}


void telemetry_task(void *arg) {
    while (1) {
        ws_broadcast_telemetry();
        vTaskDelay(pdMS_TO_TICKS(50));  // 20 Hz broadcast
    }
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

    set_motor_speed(&motor_right, 50);
    set_motor_speed(&motor_left, 50);
    vTaskDelay(pdMS_TO_TICKS(1000));
    
    spiffs_init();

    wifi_init_softap();
    ws_server_start();
    
    xTaskCreatePinnedToCore(control_task,   "control_task", 4096, NULL, 10, NULL, 1);  // core 1
    xTaskCreatePinnedToCore(telemetry_task, "telemetry",    4096, NULL, 3,  NULL, 0);  // core 0
    
    


}

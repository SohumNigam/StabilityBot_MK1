#include <stdio.h>
#include <esp_log.h>
//#include "driver/i2c_master.h"
#include "esp_timer.h"

#include "bmi320.h"
#include "motors.h"
#include "telemetry.h"

#include "esp_wifi.h"
#include "esp_event.h"
#include "nvs_flash.h"

#include "esp_spiffs.h"


#define WIFI_SSID "RobotAP"
#define WIFI_PASS "robot1234"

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

#define motor_min_speed 172 // minimum speed to overcome static friction

float Kp = 1.2f;
float Ki = 0.0f;
float Kd = 0.0f;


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

float target_angle = 90.0f;
float prev_err = 0.0f;

float total_error = 0.0f; // for integral term

int motor_speed;

void control_task(void *arg){

    
    while (1) {
        



        //IMU calclulations
        int64_t now = esp_timer_get_time();
        float dt = (now - last_time) / 1000000.0f; // convert to seconds
        last_time = now;

        if (bmi320_read_data(&dev, dt) != ESP_OK) {

            ESP_LOGE(TAG, "Failed to read BMI320 data");
                vTaskDelay(pdMS_TO_TICKS(100));

        }else {
            ESP_LOGI(TAG, "Pitch: %.2f°, Roll: %.2f°, Yaw: %.2f°", dev.x, dev.y, dev.z);
            
        }


        
        //PID control calculations
        float err = target_angle - dev.y;
        total_error += err * dt;
        
        // Reset integral term if error changes sign
        if ((err > 0 && prev_err < 0) || (err < 0 && prev_err > 0)) {
            total_error = 0.0f;
        }

        float offset_p = Kp * err;
        float offset_i = Ki * total_error;
        float offset_d = Kd * (err - prev_err) / dt;

        // Anti-windup: Clamp the integral term
        if (offset_i > 5.0f) offset_i = 5.0f;
        if (offset_i < -5.0f) offset_i = -5.0f;



        float total_offset = offset_p + offset_i + offset_d;

        prev_err = err;
        //ESP_LOGI(TAG, "Offset: P=%.2f, I=%.2f, D=%.2f, Total=%.2f", offset_p, offset_i, offset_d, total_offset);



        //motor output 
        if (abs((int)err) > 70){
            total_offset = 0;
        }


        if(total_offset < 0) {
            motor_speed = -1 * (motor_min_speed) + (int)total_offset; // reverse direction for negative offset
        }else if(total_offset > 0) {
            motor_speed = motor_min_speed + (int)total_offset;
        }else{
            motor_speed = 0;
        }

        if (motor_speed > 255) motor_speed = 255;
        if (motor_speed < -255) motor_speed = -255;


        //ESP_LOGI(TAG, "Motor speed: %d", motor_speed);

        set_motor_speed(&motor_left, motor_speed);
        set_motor_speed(&motor_right, motor_speed);




        //telemetry update  
        if (xSemaphoreTake(g_telemetry_mutex, 0) == pdTRUE) {
            g_telemetry.pitch        = dev.y;
            g_telemetry.err          = err;
            g_telemetry.p_term       = offset_p;
            g_telemetry.i_term       = offset_i;
            g_telemetry.d_term       = offset_d;
            g_telemetry.total_offset = total_offset;
            g_telemetry.motor_speed  = motor_speed;
            g_telemetry.dt_ms        = dt * 1000.0f;
            xSemaphoreGive(g_telemetry_mutex);
        }
    
        vTaskDelay(pdMS_TO_TICKS(10));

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
        .odr = BMI3_ODR_100HZ,
        .bandwidth = BMI3_BW_ODR_OVER_2,
        .range = BMI3_ACC_RANGE_8G,
        .mode = BMI3_MODE_NORMAL
    };
    
    bmi320_gyro_config_t gyro_cfg = {
        .odr = BMI3_ODR_100HZ,
        .bandwidth = BMI3_BW_ODR_OVER_2,
        .range = BMI3_GYR_RANGE_2000DPS,
        .mode = BMI3_MODE_NORMAL
    };

    esp_err_t err = bmi320_init(&dev, SPI2_HOST, BMI320_PIN_MISO, BMI320_PIN_MOSI, BMI320_PIN_SCK, BMI320_PIN_CS, 100*1000, &accel_cfg, &gyro_cfg);//10 Mhz SPI speed
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "bmi320_init failed: %s", esp_err_to_name(err));
        return;
    }
    
    
    motor_init(&motor_left);
    motor_init(&motor_right);

    set_motor_speed(&motor_right, 255);
    set_motor_speed(&motor_left, 255);

    vTaskDelay(pdMS_TO_TICKS(1000));

    spiffs_init();

    wifi_init_softap();
    ws_server_start();
    
    xTaskCreatePinnedToCore(control_task, "control_task", 4096, NULL, 5, NULL, 0);
    xTaskCreatePinnedToCore(telemetry_task, "telemetry", 4096, NULL, 3, NULL, 1);
    
    


}

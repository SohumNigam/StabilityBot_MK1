#pragma once

#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_log.h"

#define BMI3_CONF_ODR_SHIFT    0   
#define BMI3_CONF_RANGE_SHIFT  4   
#define BMI3_CONF_BW_SHIFT     7   
#define BMI3_CONF_MODE_SHIFT   12  


typedef struct {
    spi_device_handle_t spi;

    uint16_t data[9];  //buffer for all contiguous data registers in this order: accelXYZ, gyroXYZ, temp, timereg 1 2

    uint16_t conversion_factor_accel; //LSB per g
    uint16_t conversion_factor_gyro;  //LSB per deg/s


    //data after parsing
    float accel_x;
    float accel_y;
    float accel_z;
    float gyro_x;
    float gyro_y;
    float gyro_z;
    float temp;
    float time;

    //gyro based orientation data
    float gx;
    float gy;
    float gz;

    //actual orientation
    float x;
    float y;
    float z;

    //kalman filter variables
    
    float kf_bias_x, kf_bias_y;        // gyro bias estimates
    float kf_P_x[2][2], kf_P_y[2][2];  // error covariance matrices

    // Tunables — shared across axes unless you find you need to split them
    float kf_Q_angle;
    float kf_Q_bias;
    float kf_R_measure;

} bmi320_t;


// ---- Field values: MODE (shared meaning for accel and gyro) ----
typedef enum {
    BMI3_MODE_SUSPEND    = 0x0, // sensor off, data registers hold stale/reset values
    BMI3_MODE_NORMAL     = 0x4, // actively sampling at the configured ODR
    BMI3_MODE_HIGH_PERFORMANCE = 0x7, // sensor off, data registers hold stale/reset values
    // Add BMI3_MODE_LOW_POWER, etc. here once confirmed against your datasheet.
} bmi3_mode_t;

// ---- Field values: Output Data Rate ----
typedef enum {
    BMI3_ODR_25HZ   = 0x6,
    BMI3_ODR_50HZ   = 0x7,
    BMI3_ODR_100HZ  = 0x8,
    BMI3_ODR_200HZ  = 0x9,
    // Extend as needed -- confirm each code against your ODR table.
} bmi3_odr_t;

// ---- Field values: Bandwidth / averaging ----
typedef enum {
    BMI3_BW_ODR_OVER_2  = 0x0, // lighter filtering, more responsive, more noise
    BMI3_BW_ODR_OVER_4  = 0x1, // heavier filtering, smoother, more lag
} bmi3_bandwidth_t;

// ---- Field values: Accelerometer range ----
typedef enum {
    BMI3_ACC_RANGE_2G  = 0x0,
    BMI3_ACC_RANGE_4G  = 0x1,
    BMI3_ACC_RANGE_8G  = 0x2,
    BMI3_ACC_RANGE_16G = 0x3,
} bmi3_acc_range_t;

// ---- Field values: Gyroscope range ----
typedef enum {
    BMI3_GYR_RANGE_125DPS  = 0x0,
    BMI3_GYR_RANGE_250DPS  = 0x1,
    BMI3_GYR_RANGE_500DPS  = 0x2,
    BMI3_GYR_RANGE_1000DPS = 0x3,
    BMI3_GYR_RANGE_2000DPS = 0x4,
} bmi3_gyr_range_t;


typedef struct {
    bmi3_mode_t       mode;
    bmi3_odr_t        odr;
    bmi3_bandwidth_t  bandwidth;
    bmi3_acc_range_t  range;
} bmi320_accel_config_t;

typedef struct {
    bmi3_mode_t       mode;
    bmi3_odr_t        odr;
    bmi3_bandwidth_t  bandwidth;
    bmi3_gyr_range_t  range;
} bmi320_gyro_config_t;

// Packs an accel config struct into the 16-bit value ACC_CONF expects.
static inline uint16_t bmi320_build_acc_conf(const bmi320_accel_config_t *cfg)
{
    return (uint16_t)(
        ((uint16_t)cfg->odr       << BMI3_CONF_ODR_SHIFT)   |
        ((uint16_t)cfg->range     << BMI3_CONF_RANGE_SHIFT) |
        ((uint16_t)cfg->bandwidth << BMI3_CONF_BW_SHIFT)    |
        ((uint16_t)cfg->mode      << BMI3_CONF_MODE_SHIFT)
    );
}

// Packs a gyro config struct into the 16-bit value GYR_CONF expects.
static inline uint16_t bmi320_build_gyr_conf(const bmi320_gyro_config_t *cfg)
{
    return (uint16_t)(
        ((uint16_t)cfg->odr       << BMI3_CONF_ODR_SHIFT)   |
        ((uint16_t)cfg->range     << BMI3_CONF_RANGE_SHIFT) |
        ((uint16_t)cfg->bandwidth << BMI3_CONF_BW_SHIFT)    |
        ((uint16_t)cfg->mode      << BMI3_CONF_MODE_SHIFT)
    );
}

// Returns the accel LSB-per-g conversion factor for a given range setting.
// Uses the 32768 / full_scale formula discussed earlier.
static inline float bmi320_acc_lsb_per_g(bmi3_acc_range_t range)
{
    switch (range) {
        case BMI3_ACC_RANGE_2G:  return 16384.0f;
        case BMI3_ACC_RANGE_4G:  return 8192.0f;
        case BMI3_ACC_RANGE_8G:  return 4096.0f;
        case BMI3_ACC_RANGE_16G: return 2048.0f;
        default:
        return 4096.0f; // safe fallback, but this should never hit
    }
}

// Returns the gyro LSB-per-(deg/s) conversion factor for a given range setting.
static inline float bmi320_gyr_lsb_per_dps(bmi3_gyr_range_t range)
{
    switch (range) {
        case BMI3_GYR_RANGE_125DPS:  return 32768.0f / 125.0f;
        case BMI3_GYR_RANGE_250DPS:  return 32768.0f / 250.0f;
        case BMI3_GYR_RANGE_500DPS:  return 32768.0f / 500.0f;
        case BMI3_GYR_RANGE_1000DPS: return 32768.0f / 1000.0f;
        case BMI3_GYR_RANGE_2000DPS: return 32768.0f / 2000.0f;
        default: return 1.0f;
    }
}

esp_err_t bmi320_init(bmi320_t *dev, spi_host_device_t host,
                       gpio_num_t pin_miso, gpio_num_t pin_mosi,
                       gpio_num_t pin_sck, gpio_num_t pin_cs,
                       int clock_speed_hz, bmi320_accel_config_t *accel_cfg, bmi320_gyro_config_t *gyro_cfg);

esp_err_t bmi320_read_regs(bmi320_t *dev, uint8_t reg_addr, uint16_t *out, size_t num_words);

/** Writes a single 16-bit value to one register. */
esp_err_t bmi320_write_reg(bmi320_t *dev, uint8_t reg_addr, uint16_t value);

esp_err_t bmi320_read_data(bmi320_t *dev, float dt);

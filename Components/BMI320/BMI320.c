#include <string.h>
#include <stdbool.h>
#include "bmi320.h"
#include "bmi320_regs.h"
#include "esp_log.h"
#include "math.h"

/*
 * REQUIRED CHANGE in bmi320.h -- add these members to bmi320_t:
 *
 *     // Kalman state, index 0 = pitch, 1 = roll
 *     float kf_angle[2];
 *     float kf_bias[2];
 *     float kf_P[2][2][2];
 *     bool  kf_init[2];
 *     float pitch, roll, yaw;          // filtered angles, deg
 *     float pitch_rate, roll_rate;     // bias-corrected rates, deg/s
 *
 * (dev->x / y / z are still filled: x = pitch, y = roll, z = yaw.)
 */

static const char *TAG = "bmi320";

#define RAD_TO_DEG 57.2957795131f

// Kalman tuning -- starting points. Adjust KF_R_MEASURE first.
#define KF_Q_ANGLE    0.001f   // process noise: angle
#define KF_Q_BIAS     0.003f   // process noise: gyro bias
#define KF_R_MEASURE  0.03f    // measurement noise: accelerometer angle

#define KF_PITCH 0
#define KF_ROLL  1

static float wrap_180(float a)
{
    while (a >= 180.0f) a -= 360.0f;
    while (a < -180.0f) a += 360.0f;
    return a;
}

/*
 * 2-state Kalman filter (angle, gyro bias) for one axis.
 *   axis       : KF_PITCH or KF_ROLL
 *   gyro_rate  : deg/s
 *   accel_angle: deg
 *   wrap       : true if the angle wraps at +/-180 (roll)
 * Returns the filtered angle; bias-corrected rate is written to *rate_out.
 */
static float bmi320_kalman_update(bmi320_t *dev, int axis, float gyro_rate,
                                  float accel_angle, float dt, bool wrap,
                                  float *rate_out)
{
    // First sample: snap to the accelerometer instead of converging from 0.
    if (!dev->kf_init[axis]) {
        dev->kf_angle[axis] = accel_angle;
        dev->kf_bias[axis] = 0.0f;
        dev->kf_P[axis][0][0] = 1.0f; dev->kf_P[axis][0][1] = 0.0f;
        dev->kf_P[axis][1][0] = 0.0f; dev->kf_P[axis][1][1] = 1.0f;
        dev->kf_init[axis] = true;
        *rate_out = gyro_rate;
        return accel_angle;
    }

    float (*P)[2] = dev->kf_P[axis];

    // ---- Predict ----
    float rate = gyro_rate - dev->kf_bias[axis];
    dev->kf_angle[axis] += dt * rate;
    if (wrap) dev->kf_angle[axis] = wrap_180(dev->kf_angle[axis]);

    // P = F P F^T + Q, F = [[1, -dt], [0, 1]]
    P[0][0] += dt * (dt * P[1][1] - P[0][1] - P[1][0] + KF_Q_ANGLE);
    P[0][1] -= dt * P[1][1];
    P[1][0] -= dt * P[1][1];
    P[1][1] += KF_Q_BIAS * dt;

    // ---- Update ----
    float y = accel_angle - dev->kf_angle[axis];   // innovation
    if (wrap) y = wrap_180(y);

    float S  = P[0][0] + KF_R_MEASURE;
    float K0 = P[0][0] / S;
    float K1 = P[1][0] / S;

    dev->kf_angle[axis] += K0 * y;
    dev->kf_bias[axis]  += K1 * y;
    if (wrap) dev->kf_angle[axis] = wrap_180(dev->kf_angle[axis]);

    float P00 = P[0][0];
    float P01 = P[0][1];
    P[0][0] -= K0 * P00;
    P[0][1] -= K0 * P01;
    P[1][0] -= K1 * P00;
    P[1][1] -= K1 * P01;

    *rate_out = rate;
    return dev->kf_angle[axis];
}


esp_err_t bmi320_read_regs(bmi320_t *dev, uint8_t reg_addr, uint16_t *out, size_t num_words)
{
    // Frame: [addr | READ_BIT] [dummy byte] [data_lsb data_msb] x num_words
    size_t total_len = 2 + (2 * num_words);
    if (total_len > 64) {
        return ESP_ERR_INVALID_SIZE;
    }

    uint8_t tx[64] = {0};
    uint8_t rx[64] = {0};
    tx[0] = (reg_addr & 0x7F) | BMI3_READ_BIT;

    spi_transaction_t t = {
        .length = total_len * 8,
        .tx_buffer = tx,
        .rx_buffer = rx,
    };

    esp_err_t err = spi_device_transmit(dev->spi, &t);
    if (err != ESP_OK) {
        return err;
    }

    for (size_t i = 0; i < num_words; i++) {
        size_t idx = 2 + (2 * i);
        out[i] = (uint16_t)((rx[idx + 1] << 8) | rx[idx]);
    }
    return ESP_OK;
}

esp_err_t bmi320_write_reg(bmi320_t *dev, uint8_t reg_addr, uint16_t value)
{
    // Frame: [addr, READ_BIT clear] [data_lsb] [data_msb]. No dummy byte on writes.
    uint8_t tx[3];
    tx[0] = reg_addr & 0x7F;
    tx[1] = (uint8_t)(value & 0xFF);
    tx[2] = (uint8_t)(value >> 8);

    spi_transaction_t t = {
        .length = 24,
        .tx_buffer = tx,
        .rx_buffer = NULL,
    };

    return spi_device_transmit(dev->spi, &t);
}

esp_err_t bmi320_init(bmi320_t *dev, spi_host_device_t host,
                       gpio_num_t pin_miso, gpio_num_t pin_mosi,
                       gpio_num_t pin_sck, gpio_num_t pin_cs,
                       int clock_speed_hz, bmi320_accel_config_t *accel_cfg, bmi320_gyro_config_t *gyro_cfg)
{
    spi_bus_config_t buscfg = {
        .miso_io_num = pin_miso,
        .mosi_io_num = pin_mosi,
        .sclk_io_num = pin_sck,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 64,
    };
    esp_err_t err = spi_bus_initialize(host, &buscfg, SPI_DMA_DISABLED);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "spi_bus_initialize failed: %s", esp_err_to_name(err));
        return err;
    }

    spi_device_interface_config_t devcfg = {
        .clock_speed_hz = clock_speed_hz,
        .mode = 0,
        .spics_io_num = pin_cs,
        .queue_size = 1,
    };
    err = spi_bus_add_device(host, &devcfg, &dev->spi);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "spi_bus_add_device failed: %s", esp_err_to_name(err));
        return err;
    }

    uint16_t chip_ID;
    err = bmi320_read_regs(dev, BMI3_REG_CHIP_ID, &chip_ID, 1);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read chip ID: %s", esp_err_to_name(err));
        return err;
    }
    ESP_LOGI(TAG, "Chip ID read as: 0x%04X", chip_ID);

    uint16_t accel_conf = bmi320_build_acc_conf(accel_cfg);
    uint16_t gyro_conf = bmi320_build_gyr_conf(gyro_cfg);

    err = bmi320_write_reg(dev, BMI3_REG_ACC_CONF, accel_conf);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to write ACC_CONF: %s", esp_err_to_name(err));
        return err;
    }
    err = bmi320_write_reg(dev, BMI3_REG_GYR_CONF, gyro_conf);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to write GYR_CONF: %s", esp_err_to_name(err));
        return err;
    }

    dev->conversion_factor_accel = bmi320_acc_lsb_per_g(accel_cfg->range);
    dev->conversion_factor_gyro = bmi320_gyr_lsb_per_dps(gyro_cfg->range);

    // Reset filter state
    for (int i = 0; i < 2; i++) {
        dev->kf_init[i] = false;
        dev->kf_angle[i] = 0.0f;
        dev->kf_bias[i] = 0.0f;
    }
    dev->pitch = dev->roll = dev->yaw = 0.0f;
    dev->pitch_rate = dev->roll_rate = 0.0f;
    dev->x = dev->y = dev->z = 0.0f;

    return ESP_OK;
}

esp_err_t bmi320_read_data(bmi320_t *dev, float dt)
{
    // Nine contiguous words: accel xyz, gyro xyz, temp, 32-bit sensor time.
    esp_err_t err = bmi320_read_regs(dev, BMI3_REG_ACC_DATA_X, dev->data, 9);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read data: %s", esp_err_to_name(err));
        return err;
    }

    dev->accel_x = (float)(int16_t)dev->data[0] / dev->conversion_factor_accel;
    dev->accel_y = (float)(int16_t)dev->data[1] / dev->conversion_factor_accel;
    dev->accel_z = (float)(int16_t)dev->data[2] / dev->conversion_factor_accel;
    dev->gyro_x  = (float)(int16_t)dev->data[3] / dev->conversion_factor_gyro;
    dev->gyro_y  = (float)(int16_t)dev->data[4] / dev->conversion_factor_gyro;
    dev->gyro_z  = (float)(int16_t)dev->data[5] / dev->conversion_factor_gyro;
    // Temp is signed: cast the raw word before dividing.
    dev->temp = 23.0f + (float)(int16_t)dev->data[6] / 512.0f;
    dev->time = (float)(((uint32_t)dev->data[8] << 16) | dev->data[7]) * 0.000009765625f;

    // Skip the filter on a bad dt so it can't blow up.
    if (dt <= 0.0f || dt > 0.1f) {
        return ESP_OK;
    }

    // Accelerometer angles (deg).
    // roll  = rotation about X -> pairs with gyro_x
    // pitch = rotation about Y -> pairs with gyro_y
    float roll_a  = atan2f(dev->accel_y, dev->accel_z) * RAD_TO_DEG;
    float pitch_a = atan2f(-dev->accel_x,
                           sqrtf(dev->accel_y * dev->accel_y + dev->accel_z * dev->accel_z)) * RAD_TO_DEG;

    dev->pitch = bmi320_kalman_update(dev, KF_PITCH, dev->gyro_y, pitch_a, dt, false, &dev->pitch_rate);
    dev->roll  = bmi320_kalman_update(dev, KF_ROLL,  dev->gyro_x, roll_a,  dt, true,  &dev->roll_rate);

    // Yaw: gyro-only (no magnetometer), will drift.
    dev->yaw += dev->gyro_z * dt;

    dev->x = dev->pitch;
    dev->y = dev->roll;
    dev->z = dev->yaw;

    return ESP_OK;
}
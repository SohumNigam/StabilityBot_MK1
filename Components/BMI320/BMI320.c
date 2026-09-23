#include <string.h>
#include "bmi320.h"
#include "bmi320_regs.h"
#include "esp_log.h"
#include "math.h"

static const char *TAG = "bmi320";

#define RAD_TO_DEG 57.2957795131


esp_err_t bmi320_read_regs(bmi320_t *dev, uint8_t reg_addr, uint16_t *out, size_t num_words)
{
    // Frame: [addr | READ_BIT] [dummy byte] [data_lsb data_msb] x num_words
    // Confirmed against the BMI320 SPI protocol section: exactly 1 dummy byte,
    // always dropped, regardless of how many words you're reading.

    size_t total_len = 2 + (2 * num_words); // 1 addr byte + 1 dummy byte + 2 bytes per word
    if (total_len > 64) {
        return ESP_ERR_INVALID_SIZE; // guard against overrunning the stack buffers below
    }

    uint8_t tx[64] = {0};
    uint8_t rx[64] = {0};
    tx[0] = (reg_addr & 0x7F) | BMI3_READ_BIT;
    // Everything else in tx[] stays 0x00 -- the sensor stops looking at MOSI
    // content after decoding this first address byte, so the rest is just
    // clock filler, not meaningful data.

    spi_transaction_t t = {
        .length = total_len * 8,   // spi_transaction_t wants BITS, not bytes
        .tx_buffer = tx,
        .rx_buffer = rx,     // NULL is fine here if caller doesn't need the response
    };

    esp_err_t err = spi_device_transmit(dev->spi, &t);
    if (err != ESP_OK) {
        return err;
    }

    // rx[0] = garbage (captured during address byte)
    // rx[1] = garbage (captured during the mandatory dummy byte)
    // rx[2..] = real data, LSB then MSB, per word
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
        .length = 24,   // spi_transaction_t wants BITS, not bytes
        .tx_buffer = tx,
        .rx_buffer = NULL,     // NULL is fine here if caller doesn't need the response
    };
    
    esp_err_t err = spi_device_transmit(dev->spi, &t);
    return err;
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
        .mode = 0,               // CPOL=0, CPHA=0 -- confirmed against the datasheet's
                                  // "driven on falling edge, sampled on rising edge" description
        .spics_io_num = pin_cs,  // let the driver own CS timing rather than bit-banging it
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

    bmi320_write_reg(dev, BMI3_REG_ACC_CONF, accel_conf);
    bmi320_write_reg(dev, BMI3_REG_GYR_CONF, gyro_conf);

    dev->conversion_factor_accel = bmi320_acc_lsb_per_g(accel_cfg->range);
    dev->conversion_factor_gyro = bmi320_gyr_lsb_per_dps(gyro_cfg->range);

    return ESP_OK;
}

esp_err_t bmi320_read_data(bmi320_t *dev, float dt){


    
    esp_err_t err = bmi320_read_regs(dev, BMI3_REG_ACC_DATA_X, dev->data, 9);//read nine words to aqquire all contiguous register data in one read
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read data: %s", esp_err_to_name(err));
        return err;
    }

    dev->accel_x = (float)(int16_t)dev->data[0]/dev->conversion_factor_accel;
    dev->accel_y = (float)(int16_t)dev->data[1]/dev->conversion_factor_accel;
    dev->accel_z = (float)(int16_t)dev->data[2]/dev->conversion_factor_accel;
    dev->gyro_x = (float)(int16_t)dev->data[3]/dev->conversion_factor_gyro;
    dev->gyro_y = (float)(int16_t)dev->data[4]/dev->conversion_factor_gyro;
    dev->gyro_z = (float)(int16_t)dev->data[5]/dev->conversion_factor_gyro;
    dev->temp = (float)(int16_t) 23 + dev->data[6]/512.0f; //temperature in degrees C, 512 LSB per degree, 23 degrees offset
    dev->time = (float)(((uint32_t)dev->data[8] << 16) | dev->data[7]) * 0.000009765625f;


    float roll_a  = atan2f(dev->accel_y, dev->accel_z) * RAD_TO_DEG;
    float pitch_a = atan2f(-dev->accel_x, sqrtf(dev->accel_y * dev->accel_y + dev->accel_z * dev->accel_z)) * RAD_TO_DEG;


    // Complementary filter fusion
    const float alpha = 0.90f; // gyro weight 0 for testing

    // starting work on implementing integrated kalman filter
    dev->x = alpha * (dev->x + dev->gyro_x * dt) + (1 - alpha) * pitch_a;
    dev->y = alpha * (dev->y + dev->gyro_y * dt) + (1 - alpha) * roll_a;
    dev->z = dev->z + dev->gyro_z * dt;

    return ESP_OK;

}
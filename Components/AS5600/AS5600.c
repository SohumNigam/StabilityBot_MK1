/**
 * @file AS5600.c
 * @brief ESP-IDF v5.x driver for the ams AS5600 (I2C mode).
 */
#include "AS5600.h"

#include <math.h>
#include <string.h>

#include "esp_log.h"

static const char *TAG = "AS5600";

#define AS5600_I2C_TIMEOUT_MS 100

#ifndef M_TWOPI
#define M_TWOPI 6.28318530717958647692
#endif

/* ------------------------------------------------------------------------- */
/* Low-level register access                                                 */
/* ------------------------------------------------------------------------- */

esp_err_t AS5600_read_reg8(AS5600_t *dev, uint8_t reg, uint8_t *val)
{
    if (!dev || !dev->dev || !val) {
        return ESP_ERR_INVALID_ARG;
    }
    return i2c_master_transmit_receive(dev->dev, &reg, 1, val, 1,
                                       AS5600_I2C_TIMEOUT_MS);
}

/* Reads reg_high then reg_high+1 in one transaction (address auto-increments).
 * For ANGLE / RAW ANGLE / MAGNITUDE the datasheet requires pointing at the
 * high byte, which is what callers do. */
esp_err_t AS5600_read_reg16(AS5600_t *dev, uint8_t reg_high, uint16_t *val)
{
    if (!dev || !dev->dev || !val) {
        return ESP_ERR_INVALID_ARG;
    }
    uint8_t buf[2];
    esp_err_t err = i2c_master_transmit_receive(dev->dev, &reg_high, 1, buf, 2,
                                                AS5600_I2C_TIMEOUT_MS);
    if (err != ESP_OK) {
        return err;
    }
    *val = ((uint16_t)buf[0] << 8) | buf[1];
    return ESP_OK;
}

esp_err_t AS5600_write_reg8(AS5600_t *dev, uint8_t reg, uint8_t val)
{
    if (!dev || !dev->dev) {
        return ESP_ERR_INVALID_ARG;
    }
    uint8_t buf[2] = { reg, val };
    return i2c_master_transmit(dev->dev, buf, sizeof(buf), AS5600_I2C_TIMEOUT_MS);
}

esp_err_t AS5600_write_reg16(AS5600_t *dev, uint8_t reg_high, uint16_t val)
{
    if (!dev || !dev->dev) {
        return ESP_ERR_INVALID_ARG;
    }
    uint8_t buf[3] = { reg_high, (uint8_t)(val >> 8), (uint8_t)(val & 0xFF) };
    return i2c_master_transmit(dev->dev, buf, sizeof(buf), AS5600_I2C_TIMEOUT_MS);
}

/* ------------------------------------------------------------------------- */
/* Lifecycle                                                                 */
/* ------------------------------------------------------------------------- */

esp_err_t AS5600_init_on_bus(AS5600_t *dev, i2c_master_bus_handle_t bus,
                             uint32_t scl_speed_hz)
{
    if (!dev || !bus) {
        return ESP_ERR_INVALID_ARG;
    }

    bool owns_bus = dev->owns_bus; /* preserved if called from AS5600_init() */
    memset(dev, 0, sizeof(*dev));
    dev->bus = bus;
    dev->owns_bus = owns_bus;

    /* Probe first so a wiring problem gives a clear error message. */
    esp_err_t err = i2c_master_probe(bus, AS5600_I2C_ADDR, AS5600_I2C_TIMEOUT_MS);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "No ACK from 0x%02X (%s). Check SDA/SCL, pull-ups, 5V supply.",
                 AS5600_I2C_ADDR, esp_err_to_name(err));
        return err;
    }

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address  = AS5600_I2C_ADDR,
        .scl_speed_hz    = scl_speed_hz,
    };
    err = i2c_master_bus_add_device(bus, &dev_cfg, &dev->dev);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "add_device failed: %s", esp_err_to_name(err));
        return err;
    }
    return ESP_OK;
}

esp_err_t AS5600_init(AS5600_t *dev, const AS5600_config_t *cfg)
{
    if (!dev || !cfg) {
        return ESP_ERR_INVALID_ARG;
    }

    i2c_master_bus_config_t bus_cfg = {
        .i2c_port          = cfg->port,
        .sda_io_num        = cfg->sda,
        .scl_io_num        = cfg->scl,
        .clk_source        = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = cfg->enable_internal_pullup,
    };

    i2c_master_bus_handle_t bus = NULL;
    esp_err_t err = i2c_new_master_bus(&bus_cfg, &bus);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2c_new_master_bus failed: %s", esp_err_to_name(err));
        return err;
    }

    memset(dev, 0, sizeof(*dev));
    dev->owns_bus = true;

    err = AS5600_init_on_bus(dev, bus, cfg->scl_speed_hz);
    if (err != ESP_OK) {
        i2c_del_master_bus(bus);
        memset(dev, 0, sizeof(*dev));
        return err;
    }
    return ESP_OK;
}

esp_err_t AS5600_deinit(AS5600_t *dev)
{
    if (!dev) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t err = ESP_OK;
    if (dev->dev) {
        err = i2c_master_bus_rm_device(dev->dev);
        dev->dev = NULL;
    }
    if (dev->owns_bus && dev->bus) {
        esp_err_t err2 = i2c_del_master_bus(dev->bus);
        if (err == ESP_OK) {
            err = err2;
        }
    }
    dev->bus = NULL;
    return err;
}

/* ------------------------------------------------------------------------- */
/* Angle readout                                                             */
/* ------------------------------------------------------------------------- */

esp_err_t AS5600_get_raw_angle(AS5600_t *dev, uint16_t *raw)
{
    uint16_t v;
    esp_err_t err = AS5600_read_reg16(dev, AS5600_REG_RAW_ANGLE_H, &v);
    if (err == ESP_OK && raw) {
        *raw = v & AS5600_12BIT_MASK;
    }
    return err;
}

esp_err_t AS5600_get_angle(AS5600_t *dev, uint16_t *angle)
{
    uint16_t v;
    esp_err_t err = AS5600_read_reg16(dev, AS5600_REG_ANGLE_H, &v);
    if (err == ESP_OK && angle) {
        *angle = v & AS5600_12BIT_MASK;
    }
    return err;
}

esp_err_t AS5600_get_angle_deg(AS5600_t *dev, float *deg)
{
    uint16_t raw;
    esp_err_t err = AS5600_get_raw_angle(dev, &raw);
    if (err == ESP_OK && deg) {
        *deg = (float)raw * (360.0f / AS5600_COUNTS_PER_REV);
    }
    return err;
}

esp_err_t AS5600_get_angle_rad(AS5600_t *dev, float *rad)
{
    uint16_t raw;
    esp_err_t err = AS5600_get_raw_angle(dev, &raw);
    if (err == ESP_OK && rad) {
        *rad = (float)raw * ((float)M_TWOPI / AS5600_COUNTS_PER_REV);
    }
    return err;
}

/* ------------------------------------------------------------------------- */
/* Multi-turn tracking                                                       */
/* ------------------------------------------------------------------------- */

esp_err_t AS5600_update_position(AS5600_t *dev, int32_t *total_counts)
{
    uint16_t raw;
    esp_err_t err = AS5600_get_raw_angle(dev, &raw);
    if (err != ESP_OK) {
        return err;
    }

    if (!dev->tracker_valid) {
        dev->tracker_valid = true;
        dev->last_raw = raw;
        dev->total_counts = 0;
    } else {
        int32_t delta = (int32_t)raw - (int32_t)dev->last_raw;
        if (delta > AS5600_COUNTS_PER_REV / 2) {
            delta -= AS5600_COUNTS_PER_REV;
        } else if (delta < -AS5600_COUNTS_PER_REV / 2) {
            delta += AS5600_COUNTS_PER_REV;
        }
        dev->total_counts += delta;
        dev->last_raw = raw;
    }

    if (total_counts) {
        *total_counts = dev->total_counts;
    }
    return ESP_OK;
}

float AS5600_total_revolutions(const AS5600_t *dev)
{
    return dev ? (float)dev->total_counts / AS5600_COUNTS_PER_REV : 0.0f;
}

void AS5600_reset_position(AS5600_t *dev)
{
    if (dev) {
        dev->total_counts = 0;
        dev->tracker_valid = false; /* re-seeds last_raw on next update */
    }
}

/* ------------------------------------------------------------------------- */
/* Status / diagnostics                                                      */
/* ------------------------------------------------------------------------- */

esp_err_t AS5600_get_status(AS5600_t *dev, uint8_t *status)
{
    return AS5600_read_reg8(dev, AS5600_REG_STATUS, status);
}

esp_err_t AS5600_magnet_detected(AS5600_t *dev, bool *detected)
{
    uint8_t s;
    esp_err_t err = AS5600_get_status(dev, &s);
    if (err == ESP_OK && detected) {
        *detected = (s & AS5600_STATUS_MD) != 0;
    }
    return err;
}

esp_err_t AS5600_get_agc(AS5600_t *dev, uint8_t *agc)
{
    return AS5600_read_reg8(dev, AS5600_REG_AGC, agc);
}

esp_err_t AS5600_get_magnitude(AS5600_t *dev, uint16_t *magnitude)
{
    uint16_t v;
    esp_err_t err = AS5600_read_reg16(dev, AS5600_REG_MAGNITUDE_H, &v);
    if (err == ESP_OK && magnitude) {
        *magnitude = v & AS5600_12BIT_MASK;
    }
    return err;
}

esp_err_t AS5600_get_zmco(AS5600_t *dev, uint8_t *zmco)
{
    uint8_t v;
    esp_err_t err = AS5600_read_reg8(dev, AS5600_REG_ZMCO, &v);
    if (err == ESP_OK && zmco) {
        *zmco = v & 0x03;
    }
    return err;
}

/* ------------------------------------------------------------------------- */
/* Configuration                                                             */
/* ------------------------------------------------------------------------- */

esp_err_t AS5600_get_conf(AS5600_t *dev, uint16_t *conf)
{
    uint16_t v;
    esp_err_t err = AS5600_read_reg16(dev, AS5600_REG_CONF_H, &v);
    if (err == ESP_OK && conf) {
        *conf = v & 0x3FFF; /* bits 15:14 are unused */
    }
    return err;
}

esp_err_t AS5600_set_conf(AS5600_t *dev, uint16_t conf)
{
    return AS5600_write_reg16(dev, AS5600_REG_CONF_H, conf & 0x3FFF);
}

/* Read-modify-write one CONF field, as the datasheet recommends. */
static esp_err_t update_conf_field(AS5600_t *dev, uint16_t mask, uint8_t shift,
                                   uint8_t value)
{
    uint16_t conf;
    esp_err_t err = AS5600_get_conf(dev, &conf);
    if (err != ESP_OK) {
        return err;
    }
    conf = (conf & ~mask) | (((uint16_t)value << shift) & mask);
    return AS5600_set_conf(dev, conf);
}

esp_err_t AS5600_set_power_mode(AS5600_t *dev, uint8_t pm)
{
    return update_conf_field(dev, AS5600_CONF_PM_MASK, AS5600_CONF_PM_SHIFT, pm);
}

esp_err_t AS5600_set_hysteresis(AS5600_t *dev, uint8_t hyst)
{
    return update_conf_field(dev, AS5600_CONF_HYST_MASK, AS5600_CONF_HYST_SHIFT, hyst);
}

esp_err_t AS5600_set_output_stage(AS5600_t *dev, uint8_t outs)
{
    return update_conf_field(dev, AS5600_CONF_OUTS_MASK, AS5600_CONF_OUTS_SHIFT, outs);
}

esp_err_t AS5600_set_pwm_freq(AS5600_t *dev, uint8_t pwmf)
{
    return update_conf_field(dev, AS5600_CONF_PWMF_MASK, AS5600_CONF_PWMF_SHIFT, pwmf);
}

esp_err_t AS5600_set_slow_filter(AS5600_t *dev, uint8_t sf)
{
    return update_conf_field(dev, AS5600_CONF_SF_MASK, AS5600_CONF_SF_SHIFT, sf);
}

esp_err_t AS5600_set_fast_filter_thresh(AS5600_t *dev, uint8_t fth)
{
    return update_conf_field(dev, AS5600_CONF_FTH_MASK, AS5600_CONF_FTH_SHIFT, fth);
}

esp_err_t AS5600_set_watchdog(AS5600_t *dev, bool enable)
{
    return update_conf_field(dev, AS5600_CONF_WD_MASK, AS5600_CONF_WD_SHIFT,
                             enable ? 1 : 0);
}

esp_err_t AS5600_get_zpos(AS5600_t *dev, uint16_t *zpos)
{
    uint16_t v;
    esp_err_t err = AS5600_read_reg16(dev, AS5600_REG_ZPOS_H, &v);
    if (err == ESP_OK && zpos) {
        *zpos = v & AS5600_12BIT_MASK;
    }
    return err;
}

esp_err_t AS5600_set_zpos(AS5600_t *dev, uint16_t zpos)
{
    return AS5600_write_reg16(dev, AS5600_REG_ZPOS_H, zpos & AS5600_12BIT_MASK);
}

esp_err_t AS5600_get_mpos(AS5600_t *dev, uint16_t *mpos)
{
    uint16_t v;
    esp_err_t err = AS5600_read_reg16(dev, AS5600_REG_MPOS_H, &v);
    if (err == ESP_OK && mpos) {
        *mpos = v & AS5600_12BIT_MASK;
    }
    return err;
}

esp_err_t AS5600_set_mpos(AS5600_t *dev, uint16_t mpos)
{
    return AS5600_write_reg16(dev, AS5600_REG_MPOS_H, mpos & AS5600_12BIT_MASK);
}
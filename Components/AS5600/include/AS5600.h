/**
 * @file AS5600.h
 * @brief ESP-IDF (v5.x, new i2c_master driver) driver for the ams AS5600
 *        12-bit magnetic rotary position sensor, I2C mode.
 *
 * Features: raw/scaled angle, degrees/radians, status + AGC + magnitude
 * diagnostics, CONF register helpers, and a multi-turn position tracker
 * (handles 4095 -> 0 wraparound) for use as a wheel encoder.
 *
 * Not thread safe per-handle: call from one task, or wrap with a mutex.
 */
#ifndef AS5600_H
#define AS5600_H

#include <stdbool.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_err.h"

#include "AS5600_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Configuration used when the driver creates (and owns) its own I2C bus. */
typedef struct {
    int      port;                   /**< I2C port number (I2C_NUM_0 / I2C_NUM_1) */
    gpio_num_t sda;                  /**< SDA GPIO */
    gpio_num_t scl;                  /**< SCL GPIO */
    uint32_t scl_speed_hz;           /**< 100000, 400000 or up to 1000000 */
    bool     enable_internal_pullup; /**< ESP32 internal ~45k pull-ups (weak) */
} AS5600_config_t;

#define AS5600_CONFIG_DEFAULT(sda_io, scl_io) { \
    .port = I2C_NUM_0,                          \
    .sda = (sda_io),                            \
    .scl = (scl_io),                            \
    .scl_speed_hz = 400000,                     \
    .enable_internal_pullup = false,            \
}

/** Driver handle. Treat as opaque, except for read-only inspection. */
typedef struct {
    i2c_master_bus_handle_t bus;
    i2c_master_dev_handle_t dev;
    bool     owns_bus;       /**< true if AS5600_init() created the bus */
    bool     tracker_valid;  /**< false until first AS5600_update_position() */
    uint16_t last_raw;       /**< last raw sample seen by the tracker */
    int32_t  total_counts;   /**< multi-turn position, 4096 counts/rev */
} AS5600_t;

/* ------------------------------------------------------------------------- */
/* Lifecycle                                                                 */
/* ------------------------------------------------------------------------- */

/** Create an I2C bus, attach the AS5600 and verify it ACKs at 0x36. */
esp_err_t AS5600_init(AS5600_t *dev, const AS5600_config_t *cfg);

/**
 * Attach the AS5600 to an existing bus (e.g. one shared with an IMU).
 * The bus is NOT deleted by AS5600_deinit().
 */
esp_err_t AS5600_init_on_bus(AS5600_t *dev, i2c_master_bus_handle_t bus,
                             uint32_t scl_speed_hz);

/** Remove the device (and the bus too if AS5600_init() created it). */
esp_err_t AS5600_deinit(AS5600_t *dev);

/* ------------------------------------------------------------------------- */
/* Angle readout                                                             */
/* ------------------------------------------------------------------------- */

/** RAW ANGLE register, 0..4095. Unscaled, ignores ZPOS/MPOS. */
esp_err_t AS5600_get_raw_angle(AS5600_t *dev, uint16_t *raw);

/** ANGLE register, 0..4095. Scaled/offset by ZPOS/MPOS/MANG, with hysteresis. */
esp_err_t AS5600_get_angle(AS5600_t *dev, uint16_t *angle);

/** Raw angle converted to degrees, 0..360. */
esp_err_t AS5600_get_angle_deg(AS5600_t *dev, float *deg);

/** Raw angle converted to radians, 0..2*pi. */
esp_err_t AS5600_get_angle_rad(AS5600_t *dev, float *rad);

/* ------------------------------------------------------------------------- */
/* Multi-turn tracking                                                       */
/* ------------------------------------------------------------------------- */

/**
 * Sample the raw angle and accumulate the signed delta into a multi-turn count.
 * Call faster than half a revolution per call (at 400 kHz a call costs ~100 us;
 * 100-1000 Hz is typical). Returns the updated total in counts (4096/rev).
 */
esp_err_t AS5600_update_position(AS5600_t *dev, int32_t *total_counts);

/** Total position from the tracker in revolutions. */
float AS5600_total_revolutions(const AS5600_t *dev);

/** Zero the multi-turn counter at the current position. */
void AS5600_reset_position(AS5600_t *dev);

/* ------------------------------------------------------------------------- */
/* Status / diagnostics                                                      */
/* ------------------------------------------------------------------------- */

/** STATUS register (see AS5600_STATUS_MD / ML / MH). */
esp_err_t AS5600_get_status(AS5600_t *dev, uint8_t *status);

/** True if the magnet is detected (MD bit). */
esp_err_t AS5600_magnet_detected(AS5600_t *dev, bool *detected);

/** AGC gain. 0..255 at 5 V, 0..128 at 3.3 V. Aim for mid-range via airgap. */
esp_err_t AS5600_get_agc(AS5600_t *dev, uint8_t *agc);

/** CORDIC magnitude, 12-bit. */
esp_err_t AS5600_get_magnitude(AS5600_t *dev, uint16_t *magnitude);

/** ZMCO: how many times ZPOS/MPOS have been burned to OTP (0..3). */
esp_err_t AS5600_get_zmco(AS5600_t *dev, uint8_t *zmco);

/* ------------------------------------------------------------------------- */
/* Configuration (volatile - reverts to OTP values on power cycle)           */
/* ------------------------------------------------------------------------- */

esp_err_t AS5600_get_conf(AS5600_t *dev, uint16_t *conf);
esp_err_t AS5600_set_conf(AS5600_t *dev, uint16_t conf);

esp_err_t AS5600_set_power_mode(AS5600_t *dev, uint8_t pm);         /**< AS5600_PM_*   */
esp_err_t AS5600_set_hysteresis(AS5600_t *dev, uint8_t hyst);       /**< AS5600_HYST_* */
esp_err_t AS5600_set_output_stage(AS5600_t *dev, uint8_t outs);     /**< AS5600_OUTS_* */
esp_err_t AS5600_set_pwm_freq(AS5600_t *dev, uint8_t pwmf);         /**< AS5600_PWMF_* */
esp_err_t AS5600_set_slow_filter(AS5600_t *dev, uint8_t sf);        /**< AS5600_SF_*   */
esp_err_t AS5600_set_fast_filter_thresh(AS5600_t *dev, uint8_t fth);/**< AS5600_FTH_*  */
esp_err_t AS5600_set_watchdog(AS5600_t *dev, bool enable);

/** Volatile start/stop position (12-bit). Not burned to OTP by this driver. */
esp_err_t AS5600_get_zpos(AS5600_t *dev, uint16_t *zpos);
esp_err_t AS5600_set_zpos(AS5600_t *dev, uint16_t zpos);
esp_err_t AS5600_get_mpos(AS5600_t *dev, uint16_t *mpos);
esp_err_t AS5600_set_mpos(AS5600_t *dev, uint16_t mpos);

/* ------------------------------------------------------------------------- */
/* Low-level register access                                                 */
/* ------------------------------------------------------------------------- */

esp_err_t AS5600_read_reg8(AS5600_t *dev, uint8_t reg, uint8_t *val);
esp_err_t AS5600_read_reg16(AS5600_t *dev, uint8_t reg_high, uint16_t *val);
esp_err_t AS5600_write_reg8(AS5600_t *dev, uint8_t reg, uint8_t val);
esp_err_t AS5600_write_reg16(AS5600_t *dev, uint8_t reg_high, uint16_t val);

#ifdef __cplusplus
}
#endif

#endif /* AS5600_H */
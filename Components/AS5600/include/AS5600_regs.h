/**
 * @file AS5600_regs.h
 * @brief Register map and bit definitions for the ams AS5600 12-bit magnetic
 *        rotary position sensor (datasheet v1-06).
 */
#ifndef AS5600_REGS_H
#define AS5600_REGS_H

#ifdef __cplusplus
extern "C" {
#endif

/* ---- I2C ---------------------------------------------------------------- */
#define AS5600_I2C_ADDR            0x36    /* 7-bit address, fixed            */
#define AS5600_I2C_MAX_HZ          1000000 /* Fast-mode Plus                  */

/* ---- Configuration registers (R/W/P: volatile until burned into OTP) ---- */
#define AS5600_REG_ZMCO            0x00    /* R   burn count for ZPOS/MPOS    */
#define AS5600_REG_ZPOS_H          0x01    /* R/W/P start position [11:8]     */
#define AS5600_REG_ZPOS_L          0x02    /*                      [7:0]      */
#define AS5600_REG_MPOS_H          0x03    /* R/W/P stop position  [11:8]     */
#define AS5600_REG_MPOS_L          0x04    /*                      [7:0]      */
#define AS5600_REG_MANG_H          0x05    /* R/W/P max angle      [11:8]     */
#define AS5600_REG_MANG_L          0x06    /*                      [7:0]      */
#define AS5600_REG_CONF_H          0x07    /* R/W/P WD, FTH, SF               */
#define AS5600_REG_CONF_L          0x08    /*       PWMF, OUTS, HYST, PM      */

/* ---- Output registers (read only) --------------------------------------- */
#define AS5600_REG_RAW_ANGLE_H     0x0C    /* unscaled, unmodified angle      */
#define AS5600_REG_RAW_ANGLE_L     0x0D
#define AS5600_REG_ANGLE_H         0x0E    /* scaled by ZPOS/MPOS/MANG        */
#define AS5600_REG_ANGLE_L         0x0F

/* ---- Status registers (read only) --------------------------------------- */
#define AS5600_REG_STATUS          0x0B
#define AS5600_REG_AGC             0x1A
#define AS5600_REG_MAGNITUDE_H     0x1B
#define AS5600_REG_MAGNITUDE_L     0x1C

/* ---- Burn command register (write only) --------------------------------- */
#define AS5600_REG_BURN            0xFF
#define AS5600_BURN_ANGLE_CMD      0x80    /* permanently write ZPOS/MPOS (max 3x) */
#define AS5600_BURN_SETTING_CMD    0x40    /* permanently write MANG/CONF (1x only)*/

/* ---- Data widths -------------------------------------------------------- */
#define AS5600_RESOLUTION_BITS     12
#define AS5600_COUNTS_PER_REV      4096
#define AS5600_12BIT_MASK          0x0FFF

/* ---- STATUS register bits ----------------------------------------------- */
#define AS5600_STATUS_MH           (1u << 3) /* magnet too strong (AGC min)   */
#define AS5600_STATUS_ML           (1u << 4) /* magnet too weak   (AGC max)   */
#define AS5600_STATUS_MD           (1u << 5) /* magnet detected               */

/* ---- CONF register (16-bit: CONF_H << 8 | CONF_L) ----------------------- */
#define AS5600_CONF_PM_SHIFT       0
#define AS5600_CONF_PM_MASK        (0x3u << AS5600_CONF_PM_SHIFT)
#define AS5600_CONF_HYST_SHIFT     2
#define AS5600_CONF_HYST_MASK      (0x3u << AS5600_CONF_HYST_SHIFT)
#define AS5600_CONF_OUTS_SHIFT     4
#define AS5600_CONF_OUTS_MASK      (0x3u << AS5600_CONF_OUTS_SHIFT)
#define AS5600_CONF_PWMF_SHIFT     6
#define AS5600_CONF_PWMF_MASK      (0x3u << AS5600_CONF_PWMF_SHIFT)
#define AS5600_CONF_SF_SHIFT       8
#define AS5600_CONF_SF_MASK        (0x3u << AS5600_CONF_SF_SHIFT)
#define AS5600_CONF_FTH_SHIFT      10
#define AS5600_CONF_FTH_MASK       (0x7u << AS5600_CONF_FTH_SHIFT)
#define AS5600_CONF_WD_SHIFT       13
#define AS5600_CONF_WD_MASK        (0x1u << AS5600_CONF_WD_SHIFT)

/* PM: power mode (supply current / polling time) */
#define AS5600_PM_NOM              0 /* always on, 6.5 mA                      */
#define AS5600_PM_LPM1             1 /* 3.4 mA, 5 ms polling                   */
#define AS5600_PM_LPM2             2 /* 1.8 mA, 20 ms polling                  */
#define AS5600_PM_LPM3             3 /* 1.5 mA, 100 ms polling                 */

/* HYST: output hysteresis */
#define AS5600_HYST_OFF            0
#define AS5600_HYST_1LSB           1
#define AS5600_HYST_2LSB           2
#define AS5600_HYST_3LSB           3

/* OUTS: output stage on the OUT pin (I2C readout works in every mode) */
#define AS5600_OUTS_ANALOG_FULL    0 /* 0..100 % of VDD                        */
#define AS5600_OUTS_ANALOG_REDUCED 1 /* 10..90 % of VDD                        */
#define AS5600_OUTS_PWM            2 /* digital PWM                            */

/* PWMF: PWM frequency */
#define AS5600_PWMF_115HZ          0
#define AS5600_PWMF_230HZ          1
#define AS5600_PWMF_460HZ          2
#define AS5600_PWMF_920HZ          3

/* SF: slow filter (step response delay / RMS noise)                          */
#define AS5600_SF_16X              0 /* 2.2 ms,   0.015 deg                    */
#define AS5600_SF_8X               1 /* 1.1 ms,   0.021 deg                    */
#define AS5600_SF_4X               2 /* 0.55 ms,  0.030 deg                    */
#define AS5600_SF_2X               3 /* 0.286 ms, 0.043 deg                    */

/* FTH: fast filter threshold (slow-to-fast switching) */
#define AS5600_FTH_SLOW_ONLY       0
#define AS5600_FTH_6LSB            1
#define AS5600_FTH_7LSB            2
#define AS5600_FTH_9LSB            3
#define AS5600_FTH_18LSB           4
#define AS5600_FTH_21LSB           5
#define AS5600_FTH_24LSB           6
#define AS5600_FTH_10LSB           7

#ifdef __cplusplus
}
#endif

#endif /* AS5600_REGS_H */
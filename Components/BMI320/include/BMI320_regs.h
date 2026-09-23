#pragma once

// Minimal register set for initial bring-up. Add more as you need them,
// once basic communication is confirmed working.

#define BMI3_REG_CHIP_ID     0x00
#define BMI3_REG_ACC_DATA_X  0x03   // ACC_DATA_X, Y, Z are contiguous: 0x03, 0x04, 0x05
#define BMI3_REG_ACC_CONF    0x20
#define BMI3_REG_GYR_CONF    0x21

#define BMI3_READ_BIT        0x80  // set in address byte's bit 7 to mean "read"
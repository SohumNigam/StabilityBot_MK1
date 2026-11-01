#pragma once
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

typedef struct {
    float pitch;          // deg
    float err;            // deg
    float total_offset;   // u, LQR control output
    float dt_ms;
    int   motor_speed;
    float term1;          // -K1 * theta
    float term2;          // -K2 * theta_dot
    float k1;             // gains currently in use
    float k2;
} telemetry_t;

extern telemetry_t g_telemetry;
extern SemaphoreHandle_t g_telemetry_mutex;

void ws_server_start(void);
void ws_broadcast_telemetry(void);
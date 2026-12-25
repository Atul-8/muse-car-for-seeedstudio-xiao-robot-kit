/*
 * Copyright (c) 2026 Seeed Studio and the XIAO Robot Kit contributors.
 *
 * Licensed under the MIT License (SPDX: MIT); see LICENSE for the full text.
 * License split: MIT covers this project's own code (car-app/, tools-xiao/,
 * docs); the vendored SDK under esp32/, xplat/ and protocols/ stays under the
 * Apache License, Version 2.0 -- see NOTICE and LICENSES/Apache-2.0.txt.
 */

#ifndef XIAO_CAR_MOTORS_H
#define XIAO_CAR_MOTORS_H

#include <stdbool.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define XIAO_CAR_WHEEL_M1 0
#define XIAO_CAR_WHEEL_M2 1
#define XIAO_CAR_SERVO0 0
#define XIAO_CAR_SERVO1 1

esp_err_t xiao_car_motors_init(void);
void xiao_car_motors_wheel_set(int idx, int speed_pct);
void xiao_car_motors_hand_set(int idx, int angle_deg);
void xiao_car_motors_stop_wheels(void);
bool xiao_car_motors_apply(const char *driver_key, int value);

#ifdef __cplusplus
}
#endif

#endif

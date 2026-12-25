/*
 * Copyright (c) 2026 Seeed Studio and the XIAO Robot Kit contributors.
 *
 * Licensed under the MIT License (SPDX: MIT); see LICENSE for the full text.
 * License split: MIT covers this project's own code (car-app/, tools-xiao/,
 * docs); the vendored SDK under esp32/, xplat/ and protocols/ stays under the
 * Apache License, Version 2.0 -- see NOTICE and LICENSES/Apache-2.0.txt.
 */

#ifndef XIAO_CAR_SAFETY_H
#define XIAO_CAR_SAFETY_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define XIAO_CAR_WHEEL_WATCHDOG_MS 5000
#define XIAO_CAR_SERVO_TICK_MS 20
#define XIAO_CAR_SERVO_MAX_DEG_PER_TICK 180

int xiao_car_safety_clamp_int(int v, int lo, int hi);
int xiao_car_safety_slew_step(int current, int target, int max_step);
void xiao_car_safety_watchdog_feed(uint32_t now_ms);
bool xiao_car_safety_watchdog_expired(uint32_t now_ms);

#ifdef __cplusplus
}
#endif

#endif

/*
 * Copyright (c) 2026 Seeed Studio and the XIAO Robot Kit contributors.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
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

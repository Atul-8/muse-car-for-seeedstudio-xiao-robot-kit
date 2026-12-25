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

#ifndef XIAO_CAR_SENSOR_MATH_H
#define XIAO_CAR_SENSOR_MATH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool imu_available;
    float ax;
    float ay;
    float az;
    float gx;
    float gy;
    float gz;
    float left_cps;
    float right_cps;
    int32_t left_count;
    int32_t right_count;
    uint32_t uptime_s;
} xiao_car_sensor_reading_t;

float xiao_car_sensor_cps(int32_t count_delta, uint32_t window_ms);
float xiao_car_sensor_gyro_bias(const float *samples, size_t n);
int32_t xiao_car_sensor_apply_sign(int32_t cps, bool inverted);
int xiao_car_sensor_json(const xiao_car_sensor_reading_t *r, char *buf, size_t cap);

#ifdef __cplusplus
}
#endif

#endif

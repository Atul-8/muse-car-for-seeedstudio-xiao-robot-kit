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

#include <stdio.h>

#include "xiao_car_sensor_math.h"

#define SENSOR_WINDOW_MS_PER_S 1000u

float xiao_car_sensor_cps(int32_t count_delta, uint32_t window_ms)
{
    if (window_ms == 0u) {
        return 0.0f;
    }
    return (float)count_delta * (float)SENSOR_WINDOW_MS_PER_S / (float)window_ms;
}

float xiao_car_sensor_gyro_bias(const float *samples, size_t n)
{
    size_t i;
    double sum = 0.0;
    if (samples == NULL || n == 0u) {
        return 0.0f;
    }
    for (i = 0; i < n; ++i) {
        sum += (double)samples[i];
    }
    return (float)(sum / (double)n);
}

int32_t xiao_car_sensor_apply_sign(int32_t cps, bool inverted)
{
    return inverted ? -cps : cps;
}

static int sensor_json_encoder_tail(char *buf, size_t cap, const xiao_car_sensor_reading_t *r, int n)
{
    return snprintf(buf + n, cap - (size_t)n,
                    "\"encoder\":{\"left_cps\":%.1f,\"right_cps\":%.1f,"
                    "\"left_count\":%ld,\"right_count\":%ld},\"uptime_s\":%lu}",
                    (double)r->left_cps, (double)r->right_cps, (long)r->left_count,
                    (long)r->right_count, (unsigned long)r->uptime_s);
}

int xiao_car_sensor_json(const xiao_car_sensor_reading_t *r, char *buf, size_t cap)
{
    int n;
    int tail;
    if (r == NULL || buf == NULL || cap < 2u) {
        return -1;
    }
    if (r->imu_available) {
        n = snprintf(buf, cap,
                     "{\"ok\":true,\"imu\":{\"ax\":%.2f,\"ay\":%.2f,\"az\":%.2f,"
                     "\"gx\":%.2f,\"gy\":%.2f,\"gz\":%.2f},",
                     (double)r->ax, (double)r->ay, (double)r->az, (double)r->gx,
                     (double)r->gy, (double)r->gz);
    } else {
        n = snprintf(buf, cap, "{\"ok\":true,\"imu\":null,\"error\":\"imu unavailable\",");
    }
    if (n < 0 || (size_t)n >= cap) {
        return -1;
    }
    tail = sensor_json_encoder_tail(buf, cap, r, n);
    if (tail < 0 || (size_t)(n + tail) >= cap) {
        return -1;
    }
    return n + tail;
}

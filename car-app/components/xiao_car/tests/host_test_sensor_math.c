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
#include <string.h>

#include "xiao_car_sensor_math.h"

static int s_failed;

#define SCHECK(cond)                                                    \
    do {                                                                \
        if (!(cond)) {                                                   \
            printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond);       \
            s_failed = 1;                                                \
        }                                                                \
    } while (0)

static int float_close(float a, float b)
{
    float d = a - b;
    if (d < 0) {
        d = -d;
    }
    return d < 0.01f;
}

static void test_cps(void)
{
    SCHECK(float_close(xiao_car_sensor_cps(222, 50), 4440.0f));
    SCHECK(xiao_car_sensor_cps(222, 0) == 0.0f);
    SCHECK(float_close(xiao_car_sensor_cps(-222, 50), -4440.0f));
    SCHECK(xiao_car_sensor_cps(0, 50) == 0.0f);
}

static void test_gyro_bias(void)
{
    float samples[3] = {1.0f, 2.0f, 3.0f};
    SCHECK(float_close(xiao_car_sensor_gyro_bias(samples, 3), 2.0f));
    SCHECK(xiao_car_sensor_gyro_bias(samples, 0) == 0.0f);
    SCHECK(xiao_car_sensor_gyro_bias(NULL, 3) == 0.0f);
}

static void test_apply_sign(void)
{
    SCHECK(xiao_car_sensor_apply_sign(100, true) == -100);
    SCHECK(xiao_car_sensor_apply_sign(100, false) == 100);
    SCHECK(xiao_car_sensor_apply_sign(-100, true) == 100);
}

static xiao_car_sensor_reading_t normal_reading(void)
{
    xiao_car_sensor_reading_t r;
    memset(&r, 0, sizeof(r));
    r.imu_available = true;
    r.ax = 0.01f;
    r.ay = -0.02f;
    r.az = 9.79f;
    r.gx = 0.3f;
    r.gy = -1.1f;
    r.gz = 0.0f;
    r.left_cps = 4440.0f;
    r.right_cps = 4440.0f;
    r.left_count = 1000;
    r.right_count = -1000;
    r.uptime_s = 12;
    return r;
}

static void test_json_normal(void)
{
    xiao_car_sensor_reading_t r = normal_reading();
    char buf[256];
    int n = xiao_car_sensor_json(&r, buf, sizeof(buf));
    SCHECK(n > 0);
    SCHECK(n == (int)strlen(buf));
    SCHECK(strstr(buf, "\"ok\":true") != NULL);
    SCHECK(strstr(buf, "\"imu\":{") != NULL);
    SCHECK(strstr(buf, "\"encoder\":{") != NULL);
    SCHECK(strstr(buf, "\"az\":9.79") != NULL);
    SCHECK(strstr(buf, "\"left_cps\":4440.0") != NULL);
    SCHECK(strstr(buf, "\"right_count\":-1000") != NULL);
    SCHECK(strstr(buf, "\"uptime_s\":12") != NULL);
    SCHECK(strstr(buf, "\"error\"") == NULL);
}

static void test_json_imu_missing(void)
{
    xiao_car_sensor_reading_t r = normal_reading();
    char buf[256];
    int n;
    r.imu_available = false;
    n = xiao_car_sensor_json(&r, buf, sizeof(buf));
    SCHECK(n > 0);
    SCHECK(strstr(buf, "\"imu\":null") != NULL);
    SCHECK(strstr(buf, "\"error\":\"imu unavailable\"") != NULL);
    SCHECK(strstr(buf, "\"encoder\":{") != NULL);
}

static void test_json_small_buffer(void)
{
    xiao_car_sensor_reading_t r = normal_reading();
    char zone[72];
    char *buf = zone;
    size_t cap = 8;
    int i;
    for (i = 0; i < (int)sizeof(zone); ++i) {
        zone[i] = (char)0x5a;
    }
    SCHECK(xiao_car_sensor_json(&r, buf, cap) < 0);
    for (i = (int)cap; i < (int)sizeof(zone); ++i) {
        SCHECK(zone[i] == (char)0x5a);
    }
    SCHECK(xiao_car_sensor_json(&r, buf, 1) < 0);
    SCHECK(xiao_car_sensor_json(NULL, buf, sizeof(zone)) < 0);
}

int main(void)
{
    test_cps();
    test_gyro_bias();
    test_apply_sign();
    test_json_normal();
    test_json_imu_missing();
    test_json_small_buffer();
    if (s_failed) {
        printf("SENSOR MATH TESTS FAILED\n");
        return 1;
    }
    printf("sensor math tests passed\n");
    return 0;
}

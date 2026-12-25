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

#include "xiao_car_safety.h"

int xiao_car_host_test_manifest_run(void);

static int s_failed;

#define CHECK(cond)                                                        \
    do {                                                                   \
        if (!(cond)) {                                                     \
            printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond);          \
            s_failed = 1;                                                  \
        }                                                                  \
    } while (0)

static void test_clamp(void)
{
    CHECK(xiao_car_safety_clamp_int(-150, -100, 100) == -100);
    CHECK(xiao_car_safety_clamp_int(150, -100, 100) == 100);
    CHECK(xiao_car_safety_clamp_int(0, -100, 100) == 0);
    CHECK(xiao_car_safety_clamp_int(-100, -100, 100) == -100);
    CHECK(xiao_car_safety_clamp_int(100, -100, 100) == 100);
    CHECK(xiao_car_safety_clamp_int(-1, 0, 180) == 0);
    CHECK(xiao_car_safety_clamp_int(181, 0, 180) == 180);
    CHECK(xiao_car_safety_clamp_int(90, 0, 180) == 90);
    CHECK(xiao_car_safety_clamp_int(0, 0, 180) == 0);
    CHECK(xiao_car_safety_clamp_int(180, 0, 180) == 180);
}

static void test_slew(void)
{
    int cur;
    int i;
    CHECK(xiao_car_safety_slew_step(90, 150, 8) == 98);
    cur = 90;
    for (i = 0; i < 100; ++i) {
        cur = xiao_car_safety_slew_step(cur, 150, 8);
        CHECK(cur >= 90 && cur <= 150);
    }
    CHECK(cur == 150);
    CHECK(xiao_car_safety_slew_step(90, 30, 8) == 82);
    cur = 90;
    for (i = 0; i < 100; ++i) {
        cur = xiao_car_safety_slew_step(cur, 30, 8);
        CHECK(cur <= 90 && cur >= 30);
    }
    CHECK(cur == 30);
    CHECK(xiao_car_safety_slew_step(120, 120, 8) == 120);
    CHECK(xiao_car_safety_slew_step(0, 180, 8) == 8);
    CHECK(xiao_car_safety_slew_step(180, 0, 8) == 172);
}

static void test_watchdog(void)
{
    CHECK(XIAO_CAR_WHEEL_WATCHDOG_MS == 5000);
    CHECK(XIAO_CAR_SERVO_TICK_MS == 20);
    CHECK(XIAO_CAR_SERVO_MAX_DEG_PER_TICK == 180);
    xiao_car_safety_watchdog_feed(0);
    CHECK(!xiao_car_safety_watchdog_expired(4999));
    CHECK(xiao_car_safety_watchdog_expired(5000));
    CHECK(!xiao_car_safety_watchdog_expired(5001));
    xiao_car_safety_watchdog_feed(6000);
    CHECK(!xiao_car_safety_watchdog_expired(10999));
    CHECK(xiao_car_safety_watchdog_expired(11000));
    xiao_car_safety_watchdog_feed(11001);
    CHECK(!xiao_car_safety_watchdog_expired(11001));
    CHECK(!xiao_car_safety_watchdog_expired(15999));
    CHECK(xiao_car_safety_watchdog_expired(16001));
}

int main(void)
{
    test_clamp();
    test_slew();
    test_watchdog();
    s_failed |= xiao_car_host_test_manifest_run();
    if (s_failed) {
        printf("HOST TESTS FAILED\n");
        return 1;
    }
    printf("all host tests passed\n");
    return 0;
}

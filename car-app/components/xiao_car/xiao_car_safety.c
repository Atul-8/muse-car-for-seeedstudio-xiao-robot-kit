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

#include "xiao_car_safety.h"

static uint32_t s_watchdog_last_ms;
static bool s_watchdog_armed;
static bool s_watchdog_tripped;

int xiao_car_safety_clamp_int(int v, int lo, int hi)
{
    if (v < lo) {
        return lo;
    }
    if (v > hi) {
        return hi;
    }
    return v;
}

int xiao_car_safety_slew_step(int current, int target, int max_step)
{
    int delta;
    if (max_step < 0) {
        max_step = 0;
    }
    delta = target - current;
    if (delta > max_step) {
        delta = max_step;
    } else if (delta < -max_step) {
        delta = -max_step;
    }
    return current + delta;
}

void xiao_car_safety_watchdog_feed(uint32_t now_ms)
{
    s_watchdog_last_ms = now_ms;
    s_watchdog_armed = true;
    s_watchdog_tripped = false;
}

bool xiao_car_safety_watchdog_expired(uint32_t now_ms)
{
    if (!s_watchdog_armed || s_watchdog_tripped) {
        return false;
    }
    if ((uint32_t)(now_ms - s_watchdog_last_ms) >= (uint32_t)XIAO_CAR_WHEEL_WATCHDOG_MS) {
        s_watchdog_tripped = true;
        return true;
    }
    return false;
}

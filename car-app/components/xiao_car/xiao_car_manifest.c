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

#include "xiao_car_manifest.h"

#include <string.h>

const xiao_car_unit_t xiao_car_manifest[] = {
    {"wheel_left", XIAO_CAR_MOTOR, "left wheel", "speed_pct", -100, 100, "%", "m2", "5s watchdog", true},
    {"wheel_right", XIAO_CAR_MOTOR, "right wheel", "speed_pct", -100, 100, "%", "m1", "5s watchdog", true},
    {"hand_left", XIAO_CAR_MOTOR, "left hand", "angle_deg", 0, 180, "deg", "servo1", "full speed", true},
    {"hand_right", XIAO_CAR_MOTOR, "right hand", "angle_deg", 0, 180, "deg", "servo0", "full speed", true},
    {"imu", XIAO_CAR_SENSOR, "IMU accel+gyro", NULL, 0, 0, NULL, "lsm6ds3", "null on i2c fail", true},
    {"encoder", XIAO_CAR_SENSOR, "wheel encoders", NULL, 0, 0, NULL, "pcnt", NULL, true},
};

const size_t xiao_car_manifest_count =
    sizeof(xiao_car_manifest) / sizeof(xiao_car_manifest[0]);

const xiao_car_unit_t *xiao_car_manifest_find(const char *id)
{
    size_t i;
    if (!id) {
        return NULL;
    }
    for (i = 0; i < xiao_car_manifest_count; ++i) {
        if (strcmp(xiao_car_manifest[i].id, id) == 0) {
            return &xiao_car_manifest[i];
        }
    }
    return NULL;
}

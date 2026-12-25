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

#include "xiao_car_manifest.h"

static int s_failed;

#define MCHECK(cond)                                                       \
    do {                                                                   \
        if (!(cond)) {                                                     \
            printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond);          \
            s_failed = 1;                                                  \
        }                                                                  \
    } while (0)

static void test_count_and_find(void)
{
    const xiao_car_unit_t *wheel_left;
    const xiao_car_unit_t *imu;
    MCHECK(xiao_car_manifest_count == 6);
    wheel_left = xiao_car_manifest_find("wheel_left");
    MCHECK(wheel_left != NULL);
    if (wheel_left) {
        MCHECK(wheel_left->kind == XIAO_CAR_MOTOR);
        MCHECK(wheel_left->param_min == -100);
        MCHECK(wheel_left->param_max == 100);
        MCHECK(wheel_left->available == true);
        MCHECK(wheel_left->param_name != NULL);
        MCHECK(strcmp(wheel_left->param_name, "speed_pct") == 0);
        MCHECK(strcmp(wheel_left->driver_key, "m2") == 0);
    }
    imu = xiao_car_manifest_find("imu");
    MCHECK(imu != NULL);
    if (imu) {
        MCHECK(imu->available == true);
        MCHECK(imu->kind == XIAO_CAR_SENSOR);
    }
    MCHECK(xiao_car_manifest_find("nope") == NULL);
    MCHECK(xiao_car_manifest_find(NULL) == NULL);
}

static void test_row_invariants(void)
{
    size_t i;
    size_t j;
    for (i = 0; i < xiao_car_manifest_count; ++i) {
        const xiao_car_unit_t *u = &xiao_car_manifest[i];
        MCHECK(u->id != NULL);
        MCHECK(u->name != NULL);
        MCHECK(u->driver_key != NULL);
        if (u->kind == XIAO_CAR_MOTOR) {
            MCHECK(u->param_name != NULL);
            MCHECK(u->param_min < u->param_max);
        } else {
            MCHECK(u->param_name == NULL);
        }
        for (j = i + 1; j < xiao_car_manifest_count; ++j) {
            MCHECK(strcmp(u->id, xiao_car_manifest[j].id) != 0);
        }
    }
}

int xiao_car_host_test_manifest_run(void)
{
    test_count_and_find();
    test_row_invariants();
    if (s_failed) {
        printf("MANIFEST TESTS FAILED\n");
        return 1;
    }
    printf("manifest tests passed\n");
    return 0;
}

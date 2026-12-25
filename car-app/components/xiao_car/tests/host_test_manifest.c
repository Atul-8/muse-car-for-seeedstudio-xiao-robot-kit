/*
 * Copyright (c) 2026 Seeed Studio and the XIAO Robot Kit contributors.
 *
 * Licensed under the MIT License (SPDX: MIT); see LICENSE for the full text.
 * License split: MIT covers this project's own code (car-app/, tools-xiao/,
 * docs); the vendored SDK under esp32/, xplat/ and protocols/ stays under the
 * Apache License, Version 2.0 -- see NOTICE and LICENSES/Apache-2.0.txt.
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

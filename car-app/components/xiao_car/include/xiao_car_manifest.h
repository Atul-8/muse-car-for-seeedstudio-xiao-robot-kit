/*
 * Copyright (c) 2026 Seeed Studio and the XIAO Robot Kit contributors.
 *
 * Licensed under the MIT License (SPDX: MIT); see LICENSE for the full text.
 * License split: MIT covers this project's own code (car-app/, tools-xiao/,
 * docs); the vendored SDK under esp32/, xplat/ and protocols/ stays under the
 * Apache License, Version 2.0 -- see NOTICE and LICENSES/Apache-2.0.txt.
 */

#ifndef XIAO_CAR_MANIFEST_H
#define XIAO_CAR_MANIFEST_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { XIAO_CAR_MOTOR, XIAO_CAR_SENSOR } xiao_car_kind_t;

typedef struct {
    const char *id;
    xiao_car_kind_t kind;
    const char *name;
    const char *param_name;
    int param_min;
    int param_max;
    const char *unit;
    const char *driver_key;
    const char *safety_note;
    bool available;
} xiao_car_unit_t;

extern const xiao_car_unit_t xiao_car_manifest[];
extern const size_t xiao_car_manifest_count;

const xiao_car_unit_t *xiao_car_manifest_find(const char *id);

#ifdef __cplusplus
}
#endif

#endif

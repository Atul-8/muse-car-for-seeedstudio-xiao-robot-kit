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

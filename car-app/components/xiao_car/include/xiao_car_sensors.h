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

#ifndef XIAO_CAR_SENSORS_H
#define XIAO_CAR_SENSORS_H

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t xiao_car_sensors_init(void);
int xiao_car_sensors_read_json(char *buf, size_t cap);

#ifdef __cplusplus
}
#endif

#endif

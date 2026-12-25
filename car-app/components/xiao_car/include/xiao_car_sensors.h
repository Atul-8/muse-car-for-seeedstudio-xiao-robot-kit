/*
 * Copyright (c) 2026 Seeed Studio and the XIAO Robot Kit contributors.
 *
 * Licensed under the MIT License (SPDX: MIT); see LICENSE for the full text.
 * License split: MIT covers this project's own code (car-app/, tools-xiao/,
 * docs); the vendored SDK under esp32/, xplat/ and protocols/ stays under the
 * Apache License, Version 2.0 -- see NOTICE and LICENSES/Apache-2.0.txt.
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

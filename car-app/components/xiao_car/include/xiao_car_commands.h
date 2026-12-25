/*
 * Copyright (c) 2026 Seeed Studio and the XIAO Robot Kit contributors.
 *
 * Licensed under the MIT License (SPDX: MIT); see LICENSE for the full text.
 * License split: MIT covers this project's own code (car-app/, tools-xiao/,
 * docs); the vendored SDK under esp32/, xplat/ and protocols/ stays under the
 * Apache License, Version 2.0 -- see NOTICE and LICENSES/Apache-2.0.txt.
 */

#ifndef XIAO_CAR_COMMANDS_H
#define XIAO_CAR_COMMANDS_H

#include <cstdint>

struct cJSON;

static void xiao_car_register_commands(cJSON *commands);
static bool xiao_car_invoke(const char *command, cJSON *params,
                            uint64_t session_generation, const char *request_id);

#define PRODUCT_CONTROL_REGISTER_COMMANDS xiao_car_register_commands
#define PRODUCT_CONTROL_INVOKE(command, params, session_generation, request_id) \
    xiao_car_invoke((command), (params), (session_generation), (request_id))

#endif

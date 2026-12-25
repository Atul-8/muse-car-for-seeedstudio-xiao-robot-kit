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

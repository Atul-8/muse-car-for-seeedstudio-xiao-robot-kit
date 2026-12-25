# Copyright (c) 2026 Seeed Studio and the XIAO Robot Kit contributors.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

cmake_minimum_required(VERSION 3.16)

set(GADGET "${CMAKE_CURRENT_LIST_DIR}/..")

set(PRODUCT_CONTROL_COMPONENT xiao_car)
set(PRODUCT_CONTROL_EXTENSION_HEADER xiao_car_commands.h)
set(PRODUCT_CONTROL_EXTENSION_IMPL xiao_car_commands.cc)

set(SDKCONFIG_DEFAULTS
    "${GADGET}/esp32/sdkconfig.defaults"
    "${CMAKE_CURRENT_LIST_DIR}/sdkconfig.defaults"
)

include("${GADGET}/esp32/cmake/project.cmake")
project(xiao_muse_car)
include("${GADGET}/esp32/cmake/validate_config.cmake")

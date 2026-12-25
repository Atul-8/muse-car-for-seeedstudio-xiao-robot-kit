# Copyright (c) 2026 Seeed Studio and the XIAO Robot Kit contributors.
#
# Licensed under the MIT License (SPDX: MIT); see LICENSE for the full text.
# License split: MIT covers this project's own code (car-app/, tools-xiao/,
# docs); the vendored SDK under esp32/, xplat/ and protocols/ stays under the
# Apache License, Version 2.0 -- see NOTICE and LICENSES/Apache-2.0.txt.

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

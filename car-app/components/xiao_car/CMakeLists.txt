# Copyright (c) 2026 Seeed Studio and the XIAO Robot Kit contributors.
#
# Licensed under the MIT License (SPDX: MIT); see LICENSE for the full text.
# License split: MIT covers this project's own code (car-app/, tools-xiao/,
# docs); the vendored SDK under esp32/, xplat/ and protocols/ stays under the
# Apache License, Version 2.0 -- see NOTICE and LICENSES/Apache-2.0.txt.

idf_component_register(
    SRCS "xiao_car_manifest.c" "xiao_car_motors.c" "xiao_car_safety.c"
         "xiao_car_sensors.c" "xiao_car_sensor_math.c" "xiao_car_sequence.c"
    INCLUDE_DIRS "include" "."
    REQUIRES driver esp_timer esp_driver_gpio esp_driver_gptimer esp_driver_ledc
             esp_driver_i2c esp_driver_pcnt cjson
)

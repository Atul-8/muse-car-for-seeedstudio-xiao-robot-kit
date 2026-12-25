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

idf_component_register(
    SRCS "xiao_car_manifest.c" "xiao_car_motors.c" "xiao_car_safety.c"
         "xiao_car_sensors.c" "xiao_car_sensor_math.c" "xiao_car_sequence.c"
    INCLUDE_DIRS "include" "."
    REQUIRES driver esp_timer esp_driver_gpio esp_driver_gptimer esp_driver_ledc
             esp_driver_i2c esp_driver_pcnt cjson
)

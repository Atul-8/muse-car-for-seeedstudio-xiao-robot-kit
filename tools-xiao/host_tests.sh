#!/usr/bin/env bash
# Copyright (c) 2026 Seeed Studio and the XIAO Robot Kit contributors.
#
# Licensed under the MIT License (SPDX: MIT); see LICENSE for the full text.
# License split: MIT covers this project's own code (car-app/, tools-xiao/,
# docs); the vendored SDK under esp32/, xplat/ and protocols/ stays under the
# Apache License, Version 2.0 -- see NOTICE and LICENSES/Apache-2.0.txt.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
COMP_DIR="${SCRIPT_DIR}/../car-app/components/xiao_car"

cd "${COMP_DIR}"
gcc -std=c11 -Wall -Werror -I include xiao_car_safety.c xiao_car_manifest.c tests/host_test_safety.c tests/host_test_manifest.c -o /tmp/xiao_car_host_tests
/tmp/xiao_car_host_tests
gcc -std=c11 -Wall -Werror -I include xiao_car_sensor_math.c tests/host_test_sensor_math.c -o /tmp/xiao_car_host_tests_sensor_math
/tmp/xiao_car_host_tests_sensor_math
# T-042: sequence executor, tested against the vendored link_fakes cJSON
# (same cJSON API subset as the espressif/cjson the ESP build links).
gcc -std=c11 -Wall -Werror -I include -I "${SCRIPT_DIR}/../esp32/tests/link_fakes" \
    xiao_car_sequence.c xiao_car_safety.c tests/host_test_sequence.c \
    "${SCRIPT_DIR}/../esp32/tests/link_fakes/cJSON.c" \
    -o /tmp/xiao_car_host_tests_sequence
/tmp/xiao_car_host_tests_sequence
echo "HOST TESTS EXIT 0"

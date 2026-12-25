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

#ifndef XIAO_CAR_SEQUENCE_H
#define XIAO_CAR_SEQUENCE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * T-042/T-043: car.sequence - a whole action script in one round trip.
 *
 * steps is a JSON array of multi-channel snapshots: one element may
 * carry any subset of {"wheel":[L,R],"hand_left":0..180,
 * "hand_right":0..180,"ms":0..10000}, all written on the same tick
 * while omitted channels keep their current value (legacy
 * {"hand":"left"|"right","angle":0..180,"ms":..} and {"stop":true}
 * elements, plus a trailing {"repeat":N} marker (1..10), are still
 * accepted).
 *
 * Limits (rejected whole, nothing executes): <= 32 base steps,
 * <= 256 steps after repeat expansion, <= 10000 ms per step,
 * <= 30000 ms total. On completion or abort the wheels are zeroed
 * (fail-safe); servos keep their last target.
 */
#define XIAO_CAR_SEQ_MAX_STEPS 32
#define XIAO_CAR_SEQ_MAX_TICKS 256
#define XIAO_CAR_SEQ_MAX_STEP_MS 10000
#define XIAO_CAR_SEQ_MAX_TOTAL_MS 30000

/* Motor channel indices used by the executor. These mirror the
 * XIAO_CAR_WHEEL_M and XIAO_CAR_SERVO constants in xiao_car_motors.h
 * (which the module cannot include on the host because of esp_err.h);
 * motors.c carries a _Static_assert that pins the mirror. */
#define XIAO_CAR_SEQ_WHEEL_L 1 /* XIAO_CAR_WHEEL_M2, driver "m2" */
#define XIAO_CAR_SEQ_WHEEL_R 0 /* XIAO_CAR_WHEEL_M1, driver "m1" */
#define XIAO_CAR_SEQ_HAND_LEFT 1  /* XIAO_CAR_SERVO1, driver "servo1" */
#define XIAO_CAR_SEQ_HAND_RIGHT 0 /* XIAO_CAR_SERVO0, driver "servo0" */

/* Parse json[0..len), validate against the limits above, then replace
 * any running sequence (wheels zeroed first). On success returns 0 and
 * reports the expanded step count and total duration (either may be
 * NULL); out_steps/out_total_ms are zeroed on entry. On failure returns
 * -1, writes "sequence <reason>" into err (if given) and leaves the
 * executor completely untouched. */
int xiao_car_sequence_start(const char *json, size_t len, int *out_steps,
                            uint32_t *out_total_ms, char *err, size_t err_cap);

/* Clear the sequence, zero both wheels immediately, servos hold their
 * current targets. Safe to call when idle. */
void xiao_car_sequence_abort(void);

/* Advance the state machine; call once per XIAO_CAR_SERVO_TICK_MS from
 * the motors tick task (T-044: GPTimer alarm + CPU1 worker). Applies
 * step targets, waits their ms, feeds the wheel watchdog during wheel
 * steps, zeroes the wheels at the end. */
void xiao_car_sequence_tick(uint32_t now_ms);

bool xiao_car_sequence_busy(void);

#ifdef __cplusplus
}
#endif

#endif

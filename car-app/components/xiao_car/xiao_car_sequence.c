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

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "cJSON.h"

#include "xiao_car_safety.h"
#include "xiao_car_sequence.h"

/*
 * T-042/T-043 sequence executor. Steps are multi-channel snapshots: one
 * element may carry any subset of wheel / hand_left / hand_right, all
 * written on the same tick; omitted channels keep their current value.
 * Legacy {"hand":..,"angle":..} and {"stop":true} are still accepted.
 * The parser is a pure function (host-testable); the executor state
 * machine only ever calls the three motor entry points below and
 * xiao_car_safety_watchdog_feed(), so the host test can stub the
 * motors and drive tick() with fake timestamps.
 */

/* Prototypes from xiao_car_motors.h, declared locally because that header
 * pulls in esp_err.h; the host test supplies stubs with these signatures. */
void xiao_car_motors_hand_set(int idx, int angle_deg);
void xiao_car_motors_wheel_set(int idx, int speed_pct);
void xiao_car_motors_stop_wheels(void);

enum {
    SEQ_CH_WHEEL  = 1u << 0, /* write both wheels from wheel:[L,R] */
    SEQ_CH_HAND_L = 1u << 1, /* write the left servo */
    SEQ_CH_HAND_R = 1u << 2, /* write the right servo */
    SEQ_STOP      = 1u << 3  /* legacy {"stop":true}: stop_wheels() */
};

typedef struct {
    uint8_t ch;      /* bitmask of channels written this step; rest hold */
    int16_t wheel_l; /* valid when SEQ_CH_WHEEL, clamped to -100..100 */
    int16_t wheel_r; /* valid when SEQ_CH_WHEEL, clamped to -100..100 */
    int16_t hand_l;  /* valid when SEQ_CH_HAND_L, 0..180 */
    int16_t hand_r;  /* valid when SEQ_CH_HAND_R, 0..180 */
    uint16_t ms;     /* wait after applying this step */
} seq_step_t;

/* Parsed-and-validated storage. Static: 32 base + 256 expanded steps,
 * ~3.4 KB of .bss, so no allocation can fail mid-sequence. */
static seq_step_t s_base[XIAO_CAR_SEQ_MAX_STEPS];
static seq_step_t s_steps[XIAO_CAR_SEQ_MAX_TICKS];
static int s_count;
static int s_index;
static uint32_t s_step_start;
static bool s_running;
static bool s_entered;

static void seq_err(char *err, size_t cap, const char *fmt, ...)
{
    char msg[96];
    va_list ap;
    if (!err || cap == 0) {
        return;
    }
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    snprintf(err, cap, "sequence %s", msg);
}

static bool key_name_in(const char *name, const char *const *names, size_t n)
{
    size_t i;
    if (!name) {
        return false;
    }
    for (i = 0; i < n; ++i) {
        if (strcmp(name, names[i]) == 0) {
            return true;
        }
    }
    return false;
}

/* Reject any key not in the element's allowed set: one typo'd or extra
 * field fails the whole command instead of being silently ignored. */
static int check_keys(const cJSON *o, const char *const *allowed, size_t n,
                      int pos, char *err, size_t cap)
{
    const cJSON *c;
    for (c = o->child; c; c = c->next) {
        if (!key_name_in(c->string, allowed, n)) {
            seq_err(err, cap, "step %d has unknown key '%s'", pos,
                    c->string ? c->string : "?");
            return -1;
        }
    }
    return 0;
}

/* An integer in [lo, hi]; the JSON number is truncated to int first. */
static int get_int_in(const cJSON *v, int lo, int hi, int *out)
{
    if (!cJSON_IsNumber(v)) {
        return 0;
    }
    if (v->valueint < lo || v->valueint > hi) {
        return 0;
    }
    *out = v->valueint;
    return 1;
}

/* ms is required on legacy hand steps; 0..XIAO_CAR_SEQ_MAX_STEP_MS. */
static int parse_ms(const cJSON *o, int pos, char *err, size_t cap,
                    uint16_t *ms)
{
    int v = 0;
    const cJSON *jms = cJSON_GetObjectItem(o, "ms");
    if (!get_int_in(jms, 0, XIAO_CAR_SEQ_MAX_STEP_MS, &v)) {
        seq_err(err, cap, "step %d: ms must be a number 0..%d", pos,
                XIAO_CAR_SEQ_MAX_STEP_MS);
        return -1;
    }
    *ms = (uint16_t)v;
    return 0;
}

/* ms is optional on snapshot steps and defaults to 0. */
static int parse_ms_opt(const cJSON *o, int pos, char *err, size_t cap,
                        uint16_t *ms)
{
    const cJSON *jms = cJSON_GetObjectItem(o, "ms");
    int v = 0;
    if (!jms) {
        *ms = 0;
        return 0;
    }
    if (!get_int_in(jms, 0, XIAO_CAR_SEQ_MAX_STEP_MS, &v)) {
        seq_err(err, cap, "step %d: ms must be a number 0..%d", pos,
                XIAO_CAR_SEQ_MAX_STEP_MS);
        return -1;
    }
    *ms = (uint16_t)v;
    return 0;
}

/* [L,R] array of numbers, each clamped to +-100 like the single wheel
 * commands (out-of-range values snap to the boundary). */
static int parse_wheel_array(const cJSON *jwheel, int pos, char *err,
                             size_t cap, int *l, int *r)
{
    const cJSON *e0;
    const cJSON *e1;
    if (!cJSON_IsArray(jwheel)) {
        seq_err(err, cap, "step %d: wheel must be an array [L,R]", pos);
        return -1;
    }
    e0 = jwheel->child;
    e1 = e0 ? e0->next : NULL;
    if (!e0 || !e1 || e1->next || !cJSON_IsNumber(e0) ||
        !cJSON_IsNumber(e1)) {
        seq_err(err, cap, "step %d: wheel must be exactly [L,R]", pos);
        return -1;
    }
    *l = xiao_car_safety_clamp_int(e0->valueint, -100, 100);
    *r = xiao_car_safety_clamp_int(e1->valueint, -100, 100);
    return 0;
}

/* Hand angle / hand_left / hand_right: 0..180, hard reject not clamp
 * (the whole command is refused before anything moves, T-042 card). */
static int parse_angle(const cJSON *v, int pos, const char *name, char *err,
                       size_t cap, int *out)
{
    int a = 0;
    if (!get_int_in(v, 0, 180, &a)) {
        seq_err(err, cap, "step %d: %s must be a number 0..180", pos, name);
        return -1;
    }
    *out = a;
    return 0;
}

/* One array element into *out; returns 0 ok, -1 error (err written),
 * 1 for a {"repeat":N} marker (validated here, applied by the caller). */
static int parse_element(const cJSON *e, int pos, seq_step_t *out,
                         int *repeat, char *err, size_t cap)
{
    static const char *const hand_keys[] = {"hand", "angle", "ms"};
    static const char *const snap_keys[] = {"ms", "wheel", "hand_left",
                                            "hand_right"};
    static const char *const stop_keys[] = {"stop"};
    static const char *const repeat_keys[] = {"repeat"};
    const cJSON *jhand = cJSON_GetObjectItem(e, "hand");
    const cJSON *jwheel = cJSON_GetObjectItem(e, "wheel");
    const cJSON *jstop = cJSON_GetObjectItem(e, "stop");
    const cJSON *jrepeat = cJSON_GetObjectItem(e, "repeat");
    const cJSON *jl = cJSON_GetObjectItem(e, "hand_left");
    const cJSON *jr = cJSON_GetObjectItem(e, "hand_right");

    if (!cJSON_IsObject(e)) {
        seq_err(err, cap, "step %d is not an object", pos);
        return -1;
    }
    memset(out, 0, sizeof(*out));
    if (jrepeat) {
        int n = 0;
        if (check_keys(e, repeat_keys, 1, pos, err, cap) != 0 ||
            !get_int_in(jrepeat, 1, 10, &n)) {
            if (!err || !err[0]) {
                seq_err(err, cap, "step %d: repeat must be a number 1..10",
                        pos);
            }
            return -1;
        }
        *repeat = n;
        return 1;
    }
    /* Legacy {"stop":true} stays strict: sole key, must be true, maps to
     * both wheels zero via stop_wheels() (no watchdog feed, as before). */
    if (jstop) {
        if (check_keys(e, stop_keys, 1, pos, err, cap) != 0) {
            return -1;
        }
        if (!cJSON_IsTrue(jstop)) {
            seq_err(err, cap, "step %d: stop must be true", pos);
            return -1;
        }
        out->ch = SEQ_STOP;
        return 0;
    }
    /* Legacy {"hand":"left"|"right","angle":A,"ms":N}: ms required, one
     * hand channel. */
    if (jhand) {
        const cJSON *jangle = cJSON_GetObjectItem(e, "angle");
        int angle = 0;
        if (check_keys(e, hand_keys, 3, pos, err, cap) != 0) {
            return -1;
        }
        if (!cJSON_IsString(jhand) || !jhand->valuestring) {
            seq_err(err, cap, "step %d: hand must be \"left\" or \"right\"",
                    pos);
            return -1;
        }
        if (strcmp(jhand->valuestring, "left") == 0) {
            out->ch = SEQ_CH_HAND_L;
        } else if (strcmp(jhand->valuestring, "right") == 0) {
            out->ch = SEQ_CH_HAND_R;
        } else {
            seq_err(err, cap, "step %d: hand must be \"left\" or \"right\"",
                    pos);
            return -1;
        }
        if (parse_angle(jangle, pos, "angle", err, cap, &angle) != 0) {
            return -1;
        }
        if (out->ch == SEQ_CH_HAND_L) {
            out->hand_l = (int16_t)angle;
        } else {
            out->hand_r = (int16_t)angle;
        }
        if (parse_ms(e, pos, err, cap, &out->ms) != 0) {
            return -1;
        }
        return 0;
    }
    /* Snapshot step: any subset of wheel / hand_left / hand_right, all
     * written on the same tick; omitted channels hold their value. A
     * bare {"ms":N} is a legal wait-only step (writes nothing). */
    if (jwheel || jl || jr || cJSON_GetObjectItem(e, "ms") != NULL) {
        if (check_keys(e, snap_keys, 4, pos, err, cap) != 0) {
            return -1;
        }
        if (parse_ms_opt(e, pos, err, cap, &out->ms) != 0) {
            return -1;
        }
        if (jwheel) {
            int l = 0;
            int r = 0;
            if (parse_wheel_array(jwheel, pos, err, cap, &l, &r) != 0) {
                return -1;
            }
            out->ch |= SEQ_CH_WHEEL;
            out->wheel_l = (int16_t)l;
            out->wheel_r = (int16_t)r;
        }
        if (jl) {
            int a = 0;
            if (parse_angle(jl, pos, "hand_left", err, cap, &a) != 0) {
                return -1;
            }
            out->ch |= SEQ_CH_HAND_L;
            out->hand_l = (int16_t)a;
        }
        if (jr) {
            int a = 0;
            if (parse_angle(jr, pos, "hand_right", err, cap, &a) != 0) {
                return -1;
            }
            out->ch |= SEQ_CH_HAND_R;
            out->hand_r = (int16_t)a;
        }
        return 0;
    }
    seq_err(err, cap,
            "step %d must have one of wheel/hand_left/hand_right/"
            "hand/stop/repeat", pos);
    return -1;
}

/* Parse and validate the whole steps JSON; on success the expanded plan
 * is left in s_steps and *out_count / *out_total_ms are set. Nothing
 * outside s_steps/s_base changes on failure. */
static int seq_parse(const char *json, size_t len, int *out_count,
                     uint32_t *out_total_ms, char *err, size_t cap)
{
    cJSON *root;
    const cJSON *e;
    seq_step_t scratch;
    int n = 0;
    int pos = 0;
    int repeat = 1;
    int rc;
    uint32_t base_total = 0;
    uint32_t total;
    int r;

    if (err && cap > 0) {
        err[0] = '\0';
    }
    root = cJSON_ParseWithLength(json, len);
    if (!root) {
        seq_err(err, cap, "steps is not valid JSON");
        return -1;
    }
    if (!cJSON_IsArray(root)) {
        cJSON_Delete(root);
        seq_err(err, cap, "steps is not a JSON array");
        return -1;
    }
    for (e = root->child; e != NULL; e = e->next, ++pos) {
        if (cJSON_GetObjectItem(e, "repeat") != NULL) {
            if (e->next != NULL) {
                cJSON_Delete(root);
                seq_err(err, cap, "repeat must be the last element");
                return -1;
            }
            /* parse_element zeroes its output, so hand it scratch: the
             * marker must not touch an already-parsed base step. */
            rc = parse_element(e, pos, &scratch, &repeat, err, cap);
            if (rc != 1) {
                cJSON_Delete(root);
                return -1;
            }
            continue;
        }
        if (n >= XIAO_CAR_SEQ_MAX_STEPS) {
            cJSON_Delete(root);
            seq_err(err, cap, "more than %d steps", XIAO_CAR_SEQ_MAX_STEPS);
            return -1;
        }
        rc = parse_element(e, pos, &s_base[n], &repeat, err, cap);
        if (rc != 0) {
            cJSON_Delete(root);
            return -1;
        }
        base_total += s_base[n].ms;
        if (base_total > XIAO_CAR_SEQ_MAX_TOTAL_MS) {
            cJSON_Delete(root);
            seq_err(err, cap, "longer than %d ms", XIAO_CAR_SEQ_MAX_TOTAL_MS);
            return -1;
        }
        ++n;
    }
    cJSON_Delete(root);
    if (n == 0) {
        seq_err(err, cap, "steps is empty");
        return -1;
    }
    if (n * repeat > XIAO_CAR_SEQ_MAX_TICKS) {
        seq_err(err, cap, "expands to more than %d steps",
                XIAO_CAR_SEQ_MAX_TICKS);
        return -1;
    }
    total = base_total * (uint32_t)repeat;
    if (total > XIAO_CAR_SEQ_MAX_TOTAL_MS) {
        seq_err(err, cap, "longer than %d ms", XIAO_CAR_SEQ_MAX_TOTAL_MS);
        return -1;
    }
    for (r = 0; r < repeat; ++r) {
        memcpy(&s_steps[r * n], s_base, (size_t)n * sizeof(s_base[0]));
    }
    *out_count = n * repeat;
    *out_total_ms = total;
    return 0;
}

static void seq_apply(const seq_step_t *st)
{
    if (st->ch & SEQ_STOP) {
        xiao_car_motors_stop_wheels();
    }
    if (st->ch & SEQ_CH_WHEEL) {
        xiao_car_motors_wheel_set(XIAO_CAR_SEQ_WHEEL_L, (int)st->wheel_l);
        xiao_car_motors_wheel_set(XIAO_CAR_SEQ_WHEEL_R, (int)st->wheel_r);
    }
    if (st->ch & SEQ_CH_HAND_L) {
        xiao_car_motors_hand_set(XIAO_CAR_SEQ_HAND_LEFT, (int)st->hand_l);
    }
    if (st->ch & SEQ_CH_HAND_R) {
        xiao_car_motors_hand_set(XIAO_CAR_SEQ_HAND_RIGHT, (int)st->hand_r);
    }
}

int xiao_car_sequence_start(const char *json, size_t len, int *out_steps,
                            uint32_t *out_total_ms, char *err, size_t err_cap)
{
    int count = 0;
    uint32_t total = 0;
    if (out_steps) {
        *out_steps = 0;
    }
    if (out_total_ms) {
        *out_total_ms = 0;
    }
    if (!json || len == 0) {
        seq_err(err, err_cap, "steps is empty");
        return -1;
    }
    if (seq_parse(json, len, &count, &total, err, err_cap) != 0) {
        return -1;
    }
    /* Commit order matters against the timer task: stop the executor
     * first (a tick already past this check finishes its current step
     * with old-but-valid values, which is harmless), quiet the wheels
     * (replacement rule), load the new plan, then start on the next
     * tick. Every value was range-checked above, so a torn read can
     * only ever apply legal targets. */
    s_running = false;
    xiao_car_motors_stop_wheels();
    s_count = count;
    s_index = 0;
    s_entered = false;
    s_step_start = 0;
    s_running = true;
    if (out_steps) {
        *out_steps = count;
    }
    if (out_total_ms) {
        *out_total_ms = total;
    }
    return 0;
}

void xiao_car_sequence_abort(void)
{
    s_running = false;
    s_count = 0;
    s_index = 0;
    s_entered = false;
    xiao_car_motors_stop_wheels();
}

void xiao_car_sequence_tick(uint32_t now_ms)
{
    if (!s_running) {
        return;
    }
    for (;;) {
        const seq_step_t *st;
        if (!s_entered) {
            st = &s_steps[s_index];
            seq_apply(st);
            s_entered = true;
            s_step_start = now_ms;
        }
        st = &s_steps[s_index];
        if (st->ch & SEQ_CH_WHEEL) {
            /* Hold past the 5 s watchdog for as long as a step writes
             * the wheels; other steps deliberately do not feed it. */
            xiao_car_safety_watchdog_feed(now_ms);
        }
        if ((uint32_t)(now_ms - s_step_start) < (uint32_t)st->ms) {
            return;
        }
        ++s_index;
        s_entered = false;
        if (s_index >= s_count) {
            /* fail-safe: every sequence ends with the wheels at zero */
            xiao_car_motors_stop_wheels();
            s_running = false;
            return;
        }
        /* ms == 0 steps chain forward within the same tick */
    }
}

bool xiao_car_sequence_busy(void)
{
    return s_running;
}

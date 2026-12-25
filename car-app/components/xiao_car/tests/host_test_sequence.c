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

#include <stdio.h>
#include <string.h>

#include "xiao_car_safety.h"
#include "xiao_car_sequence.h"

/* ---- motor stubs: record every call with the fake timestamp ---- */

typedef struct {
    char kind; /* H hand, L wheel-left, R wheel-right, S stop_wheels */
    int a;     /* H: servo idx; L/R: speed_pct; S: 0 */
    int b;     /* H: angle */
    uint32_t now;
} call_rec_t;

static call_rec_t s_calls[512];
static int s_ncalls;
static uint32_t s_now; /* advanced by run_to() before each tick */

static void rec(char kind, int a, int b)
{
    if (s_ncalls < (int)(sizeof(s_calls) / sizeof(s_calls[0]))) {
        s_calls[s_ncalls].kind = kind;
        s_calls[s_ncalls].a = a;
        s_calls[s_ncalls].b = b;
        s_calls[s_ncalls].now = s_now;
    }
    ++s_ncalls;
}

void xiao_car_motors_hand_set(int idx, int angle_deg) { rec('H', idx, angle_deg); }
void xiao_car_motors_wheel_set(int idx, int speed_pct) { rec(idx == 1 ? 'L' : 'R', speed_pct, 0); }
void xiao_car_motors_stop_wheels(void) { rec('S', 0, 0); }

/* ---- helpers ---- */

static int s_failed;

#define CHECK(cond)                                                        \
    do {                                                                   \
        if (!(cond)) {                                                      \
            printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond);          \
            s_failed = 1;                                                   \
        }                                                                   \
    } while (0)

static int start_seq(const char *json, int *steps, uint32_t *total_ms, char *err, size_t err_cap)
{
    int rc;
    err[0] = '\0';
    s_ncalls = 0;
    rc = xiao_car_sequence_start(json, strlen(json), steps, total_ms, err, err_cap);
    return rc;
}

static void tick_at(uint32_t now_ms)
{
    s_now = now_ms;
    xiao_car_sequence_tick(now_ms);
}

/* The T-042 card example: wave then a spin, ending with a zero wheel step. */
static const char SEQ5[] =
    "[{\"hand\":\"right\",\"angle\":30,\"ms\":400},"
    "{\"hand\":\"right\",\"angle\":150,\"ms\":400},"
    "{\"hand\":\"right\",\"angle\":90,\"ms\":300},"
    "{\"wheel\":[100,-100],\"ms\":600},"
    "{\"wheel\":[0,0],\"ms\":0}]";

/* ---- 1. parse: valid ---- */

static void test_parse_valid(void)
{
    int steps = -1;
    uint32_t total = 999;
    char err[160];
    CHECK(start_seq(SEQ5, &steps, &total, err, sizeof(err)) == 0);
    CHECK(steps == 5);
    CHECK(total == 1700);
    CHECK(xiao_car_sequence_busy());
    /* start zeroes the wheels before loading (replacement rule) */
    CHECK(s_ncalls == 1 && s_calls[0].kind == 'S');
    xiao_car_sequence_abort();
    CHECK(!xiao_car_sequence_busy());
}

/* ---- 2. parse: invalid cases all reject the whole command ---- */

static void expect_reject(const char *json)
{
    int steps = -1;
    uint32_t total = 999;
    char err[160];
    CHECK(start_seq(json, &steps, &total, err, sizeof(err)) != 0);
    CHECK(steps == 0);
    CHECK(total == 0);
    CHECK(err[0] != '\0');
    CHECK(strncmp(err, "sequence ", 9) == 0);
    CHECK(!xiao_car_sequence_busy());
}

static void test_parse_invalid(void)
{
    char big[4096];
    size_t off;
    int i;
    expect_reject("[{\"hand\":\"right\",\"angle\":30}]");          /* missing ms */
    expect_reject("[{\"hand\":\"right\",\"angle\":999,\"ms\":10}]"); /* angle out of range: rejected at parse */
    expect_reject("{\"hand\":\"right\"}");                          /* not an array */
    expect_reject("[{\"hand\":\"up\",\"angle\":30,\"ms\":10}]");    /* bad hand name */
    expect_reject("[{\"hand\":\"right\",\"angle\":30,\"ms\":10001}]"); /* single step > 10 s */
    expect_reject("[{\"hand\":\"right\",\"angle\":30,\"ms\":10,\"wait\":5}]"); /* unknown key */
    expect_reject("[]");                                            /* empty */
    expect_reject("[{\"repeat\":2},{\"hand\":\"right\",\"angle\":30,\"ms\":10}]"); /* repeat not last */
    expect_reject("[{\"hand\":\"right\",\"angle\":30,\"ms\":10},{\"repeat\":11}]"); /* repeat > 10 */
    expect_reject("[{\"wheel\":[10,10],\"ms\":10000},{\"wheel\":[10,10],\"ms\":10000},"
                  "{\"wheel\":[10,10],\"ms\":10000},{\"wheel\":[10,10],\"ms\":2000}]"); /* > 30 s total */
    expect_reject("[{\"stop\":1}]");                                /* stop must be true */
    expect_reject("[{\"stop\":true,\"ms\":500}]");                  /* stop takes no ms */
    expect_reject("[{\"hand\":30,\"angle\":30,\"ms\":10}]");        /* hand not a string */
    expect_reject("[{\"wheel\":[10],\"ms\":10}]");                  /* wheel not [L,R] */
    expect_reject("[garbage");                                      /* not valid JSON */
    /* 33 steps exceeds the 32-step cap */
    off = 0;
    off += (size_t)snprintf(big + off, sizeof(big) - off, "[");
    for (i = 0; i < 33; ++i) {
        off += (size_t)snprintf(big + off, sizeof(big) - off,
                                "{\"hand\":\"left\",\"angle\":90,\"ms\":0}%s",
                                i == 32 ? "" : ",");
    }
    off += (size_t)snprintf(big + off, sizeof(big) - off, "]");
    expect_reject(big);
    /* 32 steps x repeat 10 = 320 expands past the 256-step cap */
    off = 0;
    off += (size_t)snprintf(big + off, sizeof(big) - off, "[");
    for (i = 0; i < 32; ++i) {
        off += (size_t)snprintf(big + off, sizeof(big) - off,
                                "{\"stop\":true},");
    }
    off += (size_t)snprintf(big + off, sizeof(big) - off, "{\"repeat\":10}]");
    expect_reject(big);
}

/* ---- 3. execution: fake 20 ms ticks, setters at the right times ---- */

static void test_exec(void)
{
    int steps = -1;
    uint32_t total = 0;
    char err[160];
    uint32_t t;
    CHECK(start_seq(SEQ5, &steps, &total, err, sizeof(err)) == 0);
    s_ncalls = 0; /* ignore the stop from start */
    for (t = 0; t <= 1720; t += 20) {
        tick_at(t);
    }
    /* expected: 8 recorded calls in order */
    CHECK(s_ncalls == 8);
    if (s_ncalls >= 8) {
        CHECK(s_calls[0].kind == 'H' && s_calls[0].a == 0 && s_calls[0].b == 30 && s_calls[0].now == 0);
        CHECK(s_calls[1].kind == 'H' && s_calls[1].a == 0 && s_calls[1].b == 150 && s_calls[1].now == 400);
        CHECK(s_calls[2].kind == 'H' && s_calls[2].a == 0 && s_calls[2].b == 90 && s_calls[2].now == 800);
        CHECK(s_calls[3].kind == 'L' && s_calls[3].a == 100 && s_calls[3].now == 1100);
        CHECK(s_calls[4].kind == 'R' && s_calls[4].a == -100 && s_calls[4].now == 1100);
        CHECK(s_calls[5].kind == 'L' && s_calls[5].a == 0 && s_calls[5].now == 1700);
        CHECK(s_calls[6].kind == 'R' && s_calls[6].a == 0 && s_calls[6].now == 1700);
        CHECK(s_calls[7].kind == 'S' && s_calls[7].now == 1700);
    }
    /* sequence over: idle, wheels last seen at zero */
    CHECK(!xiao_car_sequence_busy());
    tick_at(1740);
    CHECK(s_ncalls == 8); /* an idle tick changes nothing */
    /* watchdog: last fed at 1700 during the wheel steps -> expires 6700,
     * i.e. the sequence held it open across the whole wheel phase */
    CHECK(!xiao_car_safety_watchdog_expired(6699));
    CHECK(xiao_car_safety_watchdog_expired(6700));
}

/* A 6 s wheel step keeps the 5 s watchdog open the whole time. */
static void test_exec_watchdog(void)
{
    int steps = -1;
    uint32_t total = 0;
    char err[160];
    uint32_t t;
    CHECK(start_seq("[{\"wheel\":[80,-80],\"ms\":6000}]", &steps, &total, err,
                    sizeof(err)) == 0);
    for (t = 0; t <= 6020; t += 20) {
        tick_at(t);
    }
    CHECK(!xiao_car_sequence_busy());
    CHECK(!xiao_car_safety_watchdog_expired(6020));
    CHECK(xiao_car_safety_watchdog_expired(11020)); /* last feed 6000 */
}

/* ---- 4. repeat ---- */

static void test_repeat(void)
{
    int steps = -1;
    uint32_t total = 0;
    char err[160];
    uint32_t t;
    CHECK(start_seq("[{\"hand\":\"left\",\"angle\":30,\"ms\":100},"
                    "{\"wheel\":[50,50],\"ms\":100},{\"repeat\":2}]",
                    &steps, &total, err, sizeof(err)) == 0);
    CHECK(steps == 4);   /* 2 steps doubled */
    CHECK(total == 400); /* and the duration doubled too */
    CHECK(xiao_car_sequence_busy());
    s_ncalls = 0;
    for (t = 0; t <= 420; t += 20) {
        tick_at(t);
    }
    CHECK(!xiao_car_sequence_busy());
    /* per cycle: H, L, R; two cycles; then the fail-safe stop */
    CHECK(s_ncalls == 7);
    if (s_ncalls >= 7) {
        CHECK(s_calls[0].kind == 'H' && s_calls[0].now == 0);
        CHECK(s_calls[1].kind == 'L' && s_calls[1].now == 100);
        CHECK(s_calls[2].kind == 'R' && s_calls[2].now == 100);
        CHECK(s_calls[3].kind == 'H' && s_calls[3].now == 200);
        CHECK(s_calls[4].kind == 'L' && s_calls[4].now == 300);
        CHECK(s_calls[5].kind == 'R' && s_calls[5].now == 300);
        CHECK(s_calls[6].kind == 'S' && s_calls[6].now == 400);
    }
}

/* ---- 5. abort mid-run ---- */

static void test_abort(void)
{
    int steps = -1;
    uint32_t total = 0;
    char err[160];
    CHECK(start_seq(SEQ5, &steps, &total, err, sizeof(err)) == 0);
    tick_at(0);
    tick_at(20);
    CHECK(xiao_car_sequence_busy());
    s_ncalls = 0;
    xiao_car_sequence_abort();
    CHECK(!xiao_car_sequence_busy());
    /* wheels zeroed at once; nothing else moved */
    CHECK(s_ncalls == 1 && s_calls[0].kind == 'S');
    tick_at(40);
    tick_at(1000);
    CHECK(s_ncalls == 1); /* ticks after the abort do nothing */
}

/* ---- extra: a wheel step with an out-of-range speed is clamped, and a
 * hand step then a stop step zeroes the wheels mid-sequence (legacy
 * formats must keep parsing exactly as in T-042) ---- */

static void test_clamp_and_stop(void)
{
    int steps = -1;
    uint32_t total = 0;
    char err[160];
    uint32_t t;
    CHECK(start_seq("[{\"wheel\":[150,-250],\"ms\":100},{\"stop\":true},"
                    "{\"hand\":\"left\",\"angle\":0,\"ms\":0}]",
                    &steps, &total, err, sizeof(err)) == 0);
    CHECK(steps == 3);
    s_ncalls = 0;
    for (t = 0; t <= 100; t += 20) {
        tick_at(t);
    }
    CHECK(!xiao_car_sequence_busy());
    CHECK(s_ncalls == 5); /* L100, R-100, stop step, H, fail-safe S */
    if (s_ncalls >= 5) {
        CHECK(s_calls[0].kind == 'L' && s_calls[0].a == 100);  /* 150 clamped */
        CHECK(s_calls[1].kind == 'R' && s_calls[1].a == -100); /* -250 clamped */
        CHECK(s_calls[2].kind == 'S');
        CHECK(s_calls[3].kind == 'H' && s_calls[3].a == 1 && s_calls[3].b == 0);
        CHECK(s_calls[4].kind == 'S');
    }
}

/* ---- T-043: multi-channel snapshot steps ---- */

/* The card example: drive + wave in the same snapshot steps. Step 1
 * writes wheel and both hands in ONE tick; step 2 writes only a hand
 * (the wheels must keep 60/60, no wheel setter call that tick); step 3
 * re-writes wheel + hand_right; step 4 is a bare wait; step 5 zeroes. */
static const char SNAP[] =
    "[{\"ms\":400,\"wheel\":[60,60],\"hand_left\":90,\"hand_right\":30},"
    "{\"ms\":400,\"hand_right\":150},"
    "{\"ms\":400,\"hand_right\":90,\"wheel\":[100,-100]},"
    "{\"ms\":600},"
    "{\"wheel\":[0,0]}]";

static void test_snapshot_exec(void)
{
    int steps = -1;
    uint32_t total = 999;
    char err[160];
    uint32_t t;
    int i;
    CHECK(start_seq(SNAP, &steps, &total, err, sizeof(err)) == 0);
    CHECK(steps == 5);
    CHECK(total == 1800); /* 400+400+400+600+0 */
    s_ncalls = 0; /* ignore the stop from start */
    for (t = 0; t <= 1820; t += 20) {
        tick_at(t);
    }
    CHECK(!xiao_car_sequence_busy());
    /* t=0: wheel L, wheel R, hand_left, hand_right - four calls, same tick */
    CHECK(s_ncalls == 11); /* 4 + 1 + 3 + 0 (bare wait) + 3 */
    if (s_ncalls >= 11) {
        CHECK(s_calls[0].kind == 'L' && s_calls[0].a == 60 && s_calls[0].now == 0);
        CHECK(s_calls[1].kind == 'R' && s_calls[1].a == 60 && s_calls[1].now == 0);
        CHECK(s_calls[2].kind == 'H' && s_calls[2].a == 1 && s_calls[2].b == 90 && s_calls[2].now == 0);
        CHECK(s_calls[3].kind == 'H' && s_calls[3].a == 0 && s_calls[3].b == 30 && s_calls[3].now == 0);
        /* t=400: hand-only step */
        CHECK(s_calls[4].kind == 'H' && s_calls[4].a == 0 && s_calls[4].b == 150 && s_calls[4].now == 400);
        /* t=800: wheel + hand_right */
        CHECK(s_calls[5].kind == 'L' && s_calls[5].a == 100 && s_calls[5].now == 800);
        CHECK(s_calls[6].kind == 'R' && s_calls[6].a == -100 && s_calls[6].now == 800);
        CHECK(s_calls[7].kind == 'H' && s_calls[7].a == 0 && s_calls[7].b == 90 && s_calls[7].now == 800);
        /* t=1800: wheel [0,0] step then the fail-safe stop, same tick */
        CHECK(s_calls[8].kind == 'L' && s_calls[8].a == 0 && s_calls[8].now == 1800);
        CHECK(s_calls[9].kind == 'R' && s_calls[9].a == 0 && s_calls[9].now == 1800);
        CHECK(s_calls[10].kind == 'S' && s_calls[10].now == 1800);
    }
    /* a hand-only step must not touch the wheels: between t=0 and t=800
     * the only wheel calls are the two pairs at the tick edges */
    for (i = 0; i < s_ncalls; ++i) {
        if (s_calls[i].kind == 'L' || s_calls[i].kind == 'R') {
            CHECK(s_calls[i].now == 0 || s_calls[i].now == 800 ||
                  s_calls[i].now == 1800);
        }
    }
    /* the wheel channel feeds the watchdog across steps 1 and 3: last
     * feed at 1800 -> expires 6800 */
    CHECK(!xiao_car_safety_watchdog_expired(6799));
    CHECK(xiao_car_safety_watchdog_expired(6800));
}

static void test_snapshot_parse(void)
{
    int steps = -1;
    uint32_t total = 0;
    char err[160];
    /* a bare {"ms":N} wait-only step is legal in the snapshot format */
    CHECK(start_seq("[{\"ms\":500}]", &steps, &total, err, sizeof(err)) == 0);
    CHECK(steps == 1);
    CHECK(total == 500);
    xiao_car_sequence_abort();
    /* wheel without ms: ms defaults to 0 */
    CHECK(start_seq("[{\"wheel\":[10,20]}]", &steps, &total, err,
                    sizeof(err)) == 0);
    CHECK(total == 0);
    xiao_car_sequence_abort();
    /* snapshot + repeat + legacy formats all mix */
    CHECK(start_seq("[{\"wheel\":[60,60],\"hand_right\":30},{\"stop\":true},"
                    "{\"hand\":\"left\",\"angle\":120,\"ms\":100},{\"repeat\":2}]",
                    &steps, &total, err, sizeof(err)) == 0);
    CHECK(steps == 6);
    CHECK(total == 200);
    xiao_car_sequence_abort();
    /* out-of-range hand angle is still a hard reject */
    expect_reject("[{\"hand_left\":181,\"ms\":10}]");
    expect_reject("[{\"hand_right\":-1}]");
    expect_reject("[{\"hand_left\":\"90\"}]");
    /* unknown keys inside a snapshot step are still rejected */
    expect_reject("[{\"wheel\":[1,2],\"hand_front\":90}]");
    /* legacy hand and snapshot must not mix inside one step */
    expect_reject("[{\"hand\":\"left\",\"angle\":30,\"hand_right\":30,\"ms\":10}]");
    /* empty object and angle-without-hand are still no-ops */
    expect_reject("[{}]");
    expect_reject("[{\"angle\":30,\"ms\":10}]");
    /* snapshot wheel keeps the +-100 clamp, so out-of-range speeds stay legal */
    CHECK(start_seq("[{\"wheel\":[150,-250],\"hand_left\":0,\"ms\":10}]",
                    &steps, &total, err, sizeof(err)) == 0);
    CHECK(steps == 1);
    xiao_car_sequence_abort();
}

int main(void)
{
    test_parse_valid();
    test_parse_invalid();
    test_exec();
    test_exec_watchdog();
    test_repeat();
    test_abort();
    test_clamp_and_stop();
    test_snapshot_exec();
    test_snapshot_parse();
    if (s_failed) {
        printf("SEQUENCE HOST TESTS FAILED\n");
        return 1;
    }
    printf("sequence host tests passed\n");
    return 0;
}

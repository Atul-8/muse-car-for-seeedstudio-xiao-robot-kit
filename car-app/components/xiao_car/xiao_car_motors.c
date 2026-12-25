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

#include <stdint.h>
#include <string.h>

#include "xiao_car_motors.h"
#include "xiao_car_manifest.h"
#include "xiao_car_safety.h"
#include "xiao_car_sequence.h"

#include "driver/gpio.h"
#include "driver/gptimer.h"
#include "driver/ledc.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "xiao_car";

#define CAR_MOTOR_PWM_HZ 20000
#define CAR_MOTOR_PWM_BITS 10
#define CAR_MOTOR_SPEED_MAX 100
#define CAR_SERVO_PWM_HZ 50
#define CAR_SERVO_PWM_BITS 14
#define CAR_SERVO_PULSE_MIN_US 620
#define CAR_SERVO_PULSE_MAX_US 2500
#define CAR_SERVO_PULSE_CENTER_US 1500
#define CAR_SERVO_ANGLE_MIN 0
#define CAR_SERVO_ANGLE_MAX 180
#define CAR_SERVO_CENTER_ANGLE ((CAR_SERVO_ANGLE_MIN + CAR_SERVO_ANGLE_MAX) / 2)
#define CAR_MOTOR_TIMER LEDC_TIMER_2
#define CAR_SERVO_TIMER LEDC_TIMER_3
#define CAR_SERVO_HOME_DEG 90

typedef struct {
    gpio_num_t in1;
    gpio_num_t in2;
    ledc_channel_t ch1;
    ledc_channel_t ch2;
    bool invert;
    int speed;
} car_motor_t;

static car_motor_t s_motors[2] = {
    {GPIO_NUM_2, GPIO_NUM_3, LEDC_CHANNEL_0, LEDC_CHANNEL_1, true, 0},
    {GPIO_NUM_11, GPIO_NUM_12, LEDC_CHANNEL_2, LEDC_CHANNEL_3, false, 0},
};

static const gpio_num_t s_servo_pins[2] = {GPIO_NUM_8, GPIO_NUM_42};
static const ledc_channel_t s_servo_ch[2] = {LEDC_CHANNEL_4, LEDC_CHANNEL_5};

/* T-042: xiao_car_sequence.h mirrors these channel indices locally (it
 * must compile on the host without esp_err.h); pin the mirror here. */
_Static_assert(XIAO_CAR_SEQ_WHEEL_L == XIAO_CAR_WHEEL_M2 &&
                   XIAO_CAR_SEQ_WHEEL_R == XIAO_CAR_WHEEL_M1 &&
                   XIAO_CAR_SEQ_HAND_LEFT == XIAO_CAR_SERVO1 &&
                   XIAO_CAR_SEQ_HAND_RIGHT == XIAO_CAR_SERVO0,
               "sequence channel index mirror drifted from xiao_car_motors.h");

static int s_servo_current[2] = {CAR_SERVO_HOME_DEG, CAR_SERVO_HOME_DEG};
static int s_servo_target[2] = {CAR_SERVO_HOME_DEG, CAR_SERVO_HOME_DEG};
static bool s_ready;

/* T-044: the 20 ms control tick is now a GPTimer hardware alarm (1 MHz
 * resolution, auto-reload) instead of an esp_timer periodic callback.
 * The ISR only counts, timestamps and notifies; every ledc_* write and
 * the sequence/watchdog work run in a dedicated worker task pinned to
 * CPU1 (ledc_set_duty/ledc_update_duty are not ISR-safe, and pinning
 * keeps the tick off core 0 which carries WiFi/BT). Priority 10 sits
 * above the command handlers yet below the esp_timer service (22) and
 * system tasks, so a busy command loop cannot delay the tick. */
#define CAR_TICK_RES_HZ 1000000u
#define CAR_TICK_ALARM_COUNT \
    ((uint64_t)XIAO_CAR_SERVO_TICK_MS * (CAR_TICK_RES_HZ / 1000ull)) /* 20 ms -> 20000 */
#define CAR_TICK_REPORT_TICKS 500 /* ~10 s at 20 ms */
#define CAR_TICK_TASK_STACK 4096
#define CAR_TICK_TASK_PRIO 10
#define CAR_TICK_TASK_CORE 1

static gptimer_handle_t s_tick_gpt;
static TaskHandle_t s_worker_task;

/* Jitter statistics (T-044): the alarm ISR owns the interval_* set,
 * the worker task owns the delay_* set. 32-bit accesses are atomic on
 * the ESP32-S3, so the worst cross-context race is one sample leaking
 * into the next window - acceptable for diagnostics. s_tick_isr_count
 * is cumulative (monotonic tick proof in the serial log); the min/max/
 * sum/n fields are reset every report line. */
static volatile uint32_t s_tick_isr_count;
static volatile uint32_t s_last_isr_us;
static volatile uint32_t s_int_min_us;
static volatile uint32_t s_int_max_us;
static volatile uint32_t s_int_sum_us;
static volatile uint32_t s_int_n;
static volatile uint32_t s_dly_min_us;
static volatile uint32_t s_dly_max_us;
static volatile uint32_t s_dly_sum_us;
static volatile uint32_t s_dly_n;
static uint32_t s_report_ticks;

static uint32_t car_now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static bool car_unit_range(const char *driver_key, int *lo, int *hi)
{
    size_t i;
    for (i = 0; i < xiao_car_manifest_count; ++i) {
        const xiao_car_unit_t *u = &xiao_car_manifest[i];
        if (u->kind == XIAO_CAR_MOTOR && u->driver_key && strcmp(u->driver_key, driver_key) == 0) {
            *lo = u->param_min;
            *hi = u->param_max;
            return true;
        }
    }
    return false;
}

static void car_write_duty(ledc_channel_t ch, uint32_t duty)
{
    ledc_set_duty(LEDC_LOW_SPEED_MODE, ch, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, ch);
}

static uint32_t car_servo_angle_to_duty(int angle)
{
    uint32_t pulse_us;
    uint32_t period_us;
    uint32_t max_duty;
    if (angle < CAR_SERVO_ANGLE_MIN) {
        angle = CAR_SERVO_ANGLE_MIN;
    }
    if (angle > CAR_SERVO_ANGLE_MAX) {
        angle = CAR_SERVO_ANGLE_MAX;
    }
    if (angle <= CAR_SERVO_CENTER_ANGLE) {
        pulse_us = CAR_SERVO_PULSE_MIN_US +
                   ((CAR_SERVO_PULSE_CENTER_US - CAR_SERVO_PULSE_MIN_US) * (uint32_t)angle) /
                       (uint32_t)CAR_SERVO_CENTER_ANGLE;
    } else {
        pulse_us = CAR_SERVO_PULSE_CENTER_US +
                   ((CAR_SERVO_PULSE_MAX_US - CAR_SERVO_PULSE_CENTER_US) *
                    (uint32_t)(angle - CAR_SERVO_CENTER_ANGLE)) /
                       (uint32_t)(CAR_SERVO_ANGLE_MAX - CAR_SERVO_CENTER_ANGLE);
    }
    period_us = 1000000u / CAR_SERVO_PWM_HZ;
    max_duty = (1u << CAR_SERVO_PWM_BITS) - 1u;
    return (pulse_us * max_duty) / period_us;
}

static void car_servo_write(int idx, int angle)
{
    car_write_duty(s_servo_ch[idx], car_servo_angle_to_duty(angle));
}

static void car_motor_apply(int idx, int percent)
{
    car_motor_t *m = &s_motors[idx];
    int eff = m->invert ? -percent : percent;
    uint32_t duty =
        (uint32_t)((eff < 0 ? -eff : eff) * ((1u << CAR_MOTOR_PWM_BITS) - 1u)) / CAR_MOTOR_SPEED_MAX;
    car_write_duty(m->ch1, 0);
    car_write_duty(m->ch2, 0);
    if (eff > 0) {
        car_write_duty(m->ch1, duty);
    } else if (eff < 0) {
        car_write_duty(m->ch2, duty);
    }
    m->speed = percent;
}

static void car_motors_tick(void)
{
    uint32_t now = car_now_ms();
    int i;
    for (i = 0; i < 2; ++i) {
        int next =
            xiao_car_safety_slew_step(s_servo_current[i], s_servo_target[i], XIAO_CAR_SERVO_MAX_DEG_PER_TICK);
        if (next != s_servo_current[i]) {
            s_servo_current[i] = next;
            car_servo_write(i, next);
        }
    }
    /* T-042: advance the car.sequence state machine before the watchdog
     * check, so a wheel step's feed counts for this tick. */
    xiao_car_sequence_tick(now);
    if (xiao_car_safety_watchdog_expired(now)) {
        car_motor_apply(XIAO_CAR_WHEEL_M1, 0);
        car_motor_apply(XIAO_CAR_WHEEL_M2, 0);
        xiao_car_safety_watchdog_feed(now);
        ESP_LOGW(TAG, "car.watchdog: wheels stopped");
    }
}

static void car_tick_stats_reset(void)
{
    s_int_min_us = UINT32_MAX;
    s_int_max_us = 0;
    s_int_sum_us = 0;
    s_int_n = 0;
    s_dly_min_us = UINT32_MAX;
    s_dly_max_us = 0;
    s_dly_sum_us = 0;
    s_dly_n = 0;
    s_report_ticks = 0;
}

/* T-044: GPTimer alarm ISR. Count, timestamp (esp_timer_get_time is
 * IRAM-safe), update interval min/max, notify the worker - and nothing
 * else: no logging, no JSON, no blocking API, no ledc_* calls. */
static IRAM_ATTR bool car_tick_alarm_cb(gptimer_handle_t timer,
                                        const gptimer_alarm_event_data_t *edata,
                                        void *user_ctx)
{
    BaseType_t high_task_awoken = pdFALSE;
    uint32_t now_us = (uint32_t)esp_timer_get_time();
    uint32_t last_us = s_last_isr_us;

    (void)timer;
    (void)edata;
    (void)user_ctx;
    if (last_us != 0) {
        uint32_t d = now_us - last_us;
        if (d < s_int_min_us) {
            s_int_min_us = d;
        }
        if (d > s_int_max_us) {
            s_int_max_us = d;
        }
        s_int_sum_us += d;
        ++s_int_n;
    }
    s_last_isr_us = now_us;
    ++s_tick_isr_count;
    if (s_worker_task != NULL) {
        vTaskNotifyGiveFromISR(s_worker_task, &high_task_awoken);
    }
    portYIELD_FROM_ISR(high_task_awoken);
    return high_task_awoken == pdTRUE;
}

/* T-044: worker body. Woken by the alarm, measures the ISR -> task
 * latency, runs the tick logic (sequence, watchdog, servo slew and the
 * non-ISR-safe ledc writes), prints one statistics line every 500
 * ticks (~10 s) and resets the window. */
static void car_tick_task(void *arg)
{
    (void)arg;
    for (;;) {
        uint32_t now_us;
        uint32_t isr_us;
        uint32_t d;
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        now_us = (uint32_t)esp_timer_get_time();
        isr_us = s_last_isr_us;
        if (isr_us != 0 && (int32_t)(now_us - isr_us) >= 0) {
            d = now_us - isr_us;
            if (d < s_dly_min_us) {
                s_dly_min_us = d;
            }
            if (d > s_dly_max_us) {
                s_dly_max_us = d;
            }
            s_dly_sum_us += d;
            ++s_dly_n;
        }
        car_motors_tick();
        if (++s_report_ticks >= CAR_TICK_REPORT_TICKS) {
            uint32_t in = s_int_n;
            uint32_t dn = s_dly_n;
            ESP_LOGI(TAG,
                     "car.tick: n=%u interval_us min/avg/max=%u/%u/%u  isr->task_us min/avg/max=%u/%u/%u",
                     (unsigned)s_tick_isr_count, (unsigned)(in ? s_int_min_us : 0u),
                     (unsigned)(in ? s_int_sum_us / in : 0u), (unsigned)s_int_max_us,
                     (unsigned)(dn ? s_dly_min_us : 0u), (unsigned)(dn ? s_dly_sum_us / dn : 0u),
                     (unsigned)s_dly_max_us);
            car_tick_stats_reset();
        }
    }
}

esp_err_t xiao_car_motors_init(void)
{
    const ledc_timer_config_t motor_timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = (ledc_timer_bit_t)CAR_MOTOR_PWM_BITS,
        .timer_num = CAR_MOTOR_TIMER,
        .freq_hz = CAR_MOTOR_PWM_HZ,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    const ledc_timer_config_t servo_timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = (ledc_timer_bit_t)CAR_SERVO_PWM_BITS,
        .timer_num = CAR_SERVO_TIMER,
        .freq_hz = CAR_SERVO_PWM_HZ,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    esp_err_t err;
    int i;
    if (s_ready) {
        return ESP_OK;
    }
    err = ledc_timer_config(&motor_timer);
    if (err != ESP_OK) {
        return err;
    }
    for (i = 0; i < 2; ++i) {
        const ledc_channel_config_t c1 = {.gpio_num = s_motors[i].in1,
                                          .speed_mode = LEDC_LOW_SPEED_MODE,
                                          .channel = s_motors[i].ch1,
                                          .intr_type = LEDC_INTR_DISABLE,
                                          .timer_sel = CAR_MOTOR_TIMER,
                                          .duty = 0,
                                          .hpoint = 0};
        const ledc_channel_config_t c2 = {.gpio_num = s_motors[i].in2,
                                          .speed_mode = LEDC_LOW_SPEED_MODE,
                                          .channel = s_motors[i].ch2,
                                          .intr_type = LEDC_INTR_DISABLE,
                                          .timer_sel = CAR_MOTOR_TIMER,
                                          .duty = 0,
                                          .hpoint = 0};
        err = ledc_channel_config(&c1);
        if (err != ESP_OK) {
            return err;
        }
        err = ledc_channel_config(&c2);
        if (err != ESP_OK) {
            return err;
        }
    }
    err = ledc_timer_config(&servo_timer);
    if (err != ESP_OK) {
        return err;
    }
    for (i = 0; i < 2; ++i) {
        const ledc_channel_config_t cfg = {.gpio_num = s_servo_pins[i],
                                           .speed_mode = LEDC_LOW_SPEED_MODE,
                                           .channel = s_servo_ch[i],
                                           .intr_type = LEDC_INTR_DISABLE,
                                           .timer_sel = CAR_SERVO_TIMER,
                                           .duty = 0,
                                           .hpoint = 0};
        err = ledc_channel_config(&cfg);
        if (err != ESP_OK) {
            return err;
        }
    }
    s_ready = true;
    car_motor_apply(XIAO_CAR_WHEEL_M1, 0);
    car_motor_apply(XIAO_CAR_WHEEL_M2, 0);
    for (i = 0; i < 2; ++i) {
        car_servo_write(i, s_servo_current[i]);
    }
    /* T-044: hardware tick source. Order per card: new_timer ->
     * register_event_callbacks -> set_alarm_action (20000 counts at
     * 1 MHz, auto reload at 0) -> worker task -> enable -> start. */
    const gptimer_config_t tick_cfg = {
        .clk_src = GPTIMER_CLK_SRC_DEFAULT,
        .direction = GPTIMER_COUNT_UP,
        .resolution_hz = CAR_TICK_RES_HZ,
    };
    const gptimer_alarm_config_t alarm_cfg = {
        .alarm_count = CAR_TICK_ALARM_COUNT,
        .reload_count = 0,
        .flags.auto_reload_on_alarm = true,
    };
    const gptimer_event_callbacks_t tick_cbs = {
        .on_alarm = car_tick_alarm_cb,
    };
    car_tick_stats_reset();
    err = gptimer_new_timer(&tick_cfg, &s_tick_gpt);
    if (err != ESP_OK) {
        goto tick_fail;
    }
    err = gptimer_register_event_callbacks(s_tick_gpt, &tick_cbs, NULL);
    if (err != ESP_OK) {
        goto tick_fail;
    }
    err = gptimer_set_alarm_action(s_tick_gpt, &alarm_cfg);
    if (err != ESP_OK) {
        goto tick_fail;
    }
    if (xTaskCreatePinnedToCore(car_tick_task, "xiao_car_tick", CAR_TICK_TASK_STACK, NULL,
                                CAR_TICK_TASK_PRIO, &s_worker_task,
                                CAR_TICK_TASK_CORE) != pdPASS) {
        s_worker_task = NULL;
        err = ESP_ERR_NO_MEM;
        goto tick_fail;
    }
    err = gptimer_enable(s_tick_gpt);
    if (err != ESP_OK) {
        goto tick_fail;
    }
    err = gptimer_start(s_tick_gpt);
    if (err != ESP_OK) {
        goto tick_fail;
    }
    ESP_LOGI(TAG, "car drives ready wheels=0 hands=%d slew=%d deg/tick watchdog=%d ms tick=gptimer/%dms@cpu%d",
             CAR_SERVO_HOME_DEG, XIAO_CAR_SERVO_MAX_DEG_PER_TICK, XIAO_CAR_WHEEL_WATCHDOG_MS,
             XIAO_CAR_SERVO_TICK_MS, CAR_TICK_TASK_CORE);
    return ESP_OK;

tick_fail:
    if (s_worker_task != NULL) {
        vTaskDelete(s_worker_task);
        s_worker_task = NULL;
    }
    if (s_tick_gpt != NULL) {
        gptimer_stop(s_tick_gpt); /* ignore status: may not be running */
        gptimer_disable(s_tick_gpt);
        gptimer_del_timer(s_tick_gpt);
        s_tick_gpt = NULL;
    }
    s_ready = false;
    return err;
}

void xiao_car_motors_wheel_set(int idx, int speed_pct)
{
    int lo = 0;
    int hi = 0;
    const char *key;
    if (idx != XIAO_CAR_WHEEL_M1 && idx != XIAO_CAR_WHEEL_M2) {
        return;
    }
    if (!s_ready) {
        xiao_car_motors_init();
    }
    if (!s_ready) {
        return;
    }
    key = (idx == XIAO_CAR_WHEEL_M1) ? "m1" : "m2";
    if (!car_unit_range(key, &lo, &hi)) {
        return;
    }
    car_motor_apply(idx, xiao_car_safety_clamp_int(speed_pct, lo, hi));
    xiao_car_safety_watchdog_feed(car_now_ms());
}

void xiao_car_motors_hand_set(int idx, int angle_deg)
{
    int lo = 0;
    int hi = 0;
    const char *key;
    if (idx != XIAO_CAR_SERVO0 && idx != XIAO_CAR_SERVO1) {
        return;
    }
    if (!s_ready) {
        xiao_car_motors_init();
    }
    if (!s_ready) {
        return;
    }
    key = (idx == XIAO_CAR_SERVO0) ? "servo0" : "servo1";
    if (!car_unit_range(key, &lo, &hi)) {
        return;
    }
    s_servo_target[idx] = xiao_car_safety_clamp_int(angle_deg, lo, hi);
}

void xiao_car_motors_stop_wheels(void)
{
    if (!s_ready) {
        xiao_car_motors_init();
    }
    if (!s_ready) {
        return;
    }
    car_motor_apply(XIAO_CAR_WHEEL_M1, 0);
    car_motor_apply(XIAO_CAR_WHEEL_M2, 0);
    xiao_car_safety_watchdog_feed(car_now_ms());
}

bool xiao_car_motors_apply(const char *driver_key, int value)
{
    if (!driver_key) {
        return false;
    }
    if (strcmp(driver_key, "m1") == 0) {
        xiao_car_motors_wheel_set(XIAO_CAR_WHEEL_M1, value);
        return true;
    }
    if (strcmp(driver_key, "m2") == 0) {
        xiao_car_motors_wheel_set(XIAO_CAR_WHEEL_M2, value);
        return true;
    }
    if (strcmp(driver_key, "servo0") == 0) {
        xiao_car_motors_hand_set(XIAO_CAR_SERVO0, value);
        return true;
    }
    if (strcmp(driver_key, "servo1") == 0) {
        xiao_car_motors_hand_set(XIAO_CAR_SERVO1, value);
        return true;
    }
    return false;
}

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

#include "xiao_car_sensors.h"

#include <string.h>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/pulse_cnt.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "xiao_car_sensor_math.h"

static const char *TAG = "xiao_car";

#define CAR_I2C_PORT I2C_NUM_0
#define CAR_I2C_SDA GPIO_NUM_5
#define CAR_I2C_SCL GPIO_NUM_6
#define CAR_IMU_ADDR 0x6A
#define CAR_IMU_REG_WHO_AM_I 0x0F
#define CAR_IMU_REG_CTRL1_XL 0x10
#define CAR_IMU_REG_CTRL2_G 0x11
#define CAR_IMU_REG_CTRL3_C 0x12
#define CAR_IMU_REG_OUT_TEMP 0x20
#define CAR_IMU_ACCEL_LSB_G 0.061f
#define CAR_IMU_G_ACCEL 9.80665f
#define CAR_IMU_GYRO_LSB_MDPS 8.75f

#define CAR_ENC_LIMIT 30000
#define CAR_ENC_LEFT_A GPIO_NUM_13
#define CAR_ENC_LEFT_B GPIO_NUM_9
#define CAR_ENC_RIGHT_A GPIO_NUM_4
#define CAR_ENC_RIGHT_B GPIO_NUM_41
#define CAR_ENC_LEFT_INVERTED false
#define CAR_ENC_RIGHT_INVERTED true

#define CAR_SAMPLE_PERIOD_MS 50
#define CAR_CALIB_SAMPLES 400
#define CAR_CALIB_DELAY_MS 2

typedef struct {
    gpio_num_t a;
    gpio_num_t b;
    bool inverted;
    pcnt_unit_handle_t unit;
    int32_t prev_count;
    int32_t total;
} car_enc_t;

static car_enc_t s_enc[2] = {
    {CAR_ENC_LEFT_A, CAR_ENC_LEFT_B, CAR_ENC_LEFT_INVERTED, NULL, 0, 0},
    {CAR_ENC_RIGHT_A, CAR_ENC_RIGHT_B, CAR_ENC_RIGHT_INVERTED, NULL, 0, 0},
};

static i2c_master_bus_handle_t s_bus;
static i2c_master_dev_handle_t s_imu;
static bool s_imu_ready;
static float s_bias_x;
static float s_bias_y;
static float s_bias_z;
static float s_cal_gx[CAR_CALIB_SAMPLES];
static float s_cal_gy[CAR_CALIB_SAMPLES];
static float s_cal_gz[CAR_CALIB_SAMPLES];
static xiao_car_sensor_reading_t s_snap;
static SemaphoreHandle_t s_lock;
static bool s_started;

static esp_err_t car_imu_write_reg(uint8_t reg, uint8_t val)
{
    uint8_t buf[2] = {reg, val};
    return i2c_master_transmit(s_imu, buf, sizeof(buf), 100);
}

static bool car_imu_read_raw(float *ax, float *ay, float *az, float *gx, float *gy, float *gz)
{
    uint8_t raw[14];
    int16_t gxi;
    int16_t gyi;
    int16_t gzi;
    int16_t x;
    int16_t y;
    int16_t z;
    if (!s_imu_ready) {
        return false;
    }
    if (i2c_master_transmit_receive(s_imu, (uint8_t[]){CAR_IMU_REG_OUT_TEMP}, 1, raw,
                                    sizeof(raw), 20) != ESP_OK) {
        return false;
    }
    gxi = (int16_t)((raw[3] << 8) | raw[2]);
    gyi = (int16_t)((raw[5] << 8) | raw[4]);
    gzi = (int16_t)((raw[7] << 8) | raw[6]);
    x = (int16_t)((raw[9] << 8) | raw[8]);
    y = (int16_t)((raw[11] << 8) | raw[10]);
    z = (int16_t)((raw[13] << 8) | raw[12]);
    *ax = (float)x * CAR_IMU_ACCEL_LSB_G * CAR_IMU_G_ACCEL / 1000.0f;
    *ay = (float)y * CAR_IMU_ACCEL_LSB_G * CAR_IMU_G_ACCEL / 1000.0f;
    *az = (float)z * CAR_IMU_ACCEL_LSB_G * CAR_IMU_G_ACCEL / 1000.0f;
    *gx = (float)gxi * CAR_IMU_GYRO_LSB_MDPS / 1000.0f;
    *gy = (float)gyi * CAR_IMU_GYRO_LSB_MDPS / 1000.0f;
    *gz = (float)gzi * CAR_IMU_GYRO_LSB_MDPS / 1000.0f;
    return true;
}

static esp_err_t car_imu_bringup(void)
{
    const i2c_master_bus_config_t bus_cfg = {
        .i2c_port = CAR_I2C_PORT,
        .sda_io_num = CAR_I2C_SDA,
        .scl_io_num = CAR_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    const i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = CAR_IMU_ADDR,
        .scl_speed_hz = 400000,
    };
    uint8_t who = 0;
    esp_err_t err;
    int i;
    float ax;
    float ay;
    float az;
    float gx;
    float gy;
    float gz;
    int n = 0;
    err = i2c_new_master_bus(&bus_cfg, &s_bus);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "i2c bus init failed: %s", esp_err_to_name(err));
        return err;
    }
    err = i2c_master_bus_add_device(s_bus, &dev_cfg, &s_imu);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "imu add device failed: %s", esp_err_to_name(err));
        return err;
    }
    err = i2c_master_transmit_receive(s_imu, (uint8_t[]){CAR_IMU_REG_WHO_AM_I}, 1, &who, 1, 100);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "imu whoami read failed: %s", esp_err_to_name(err));
        return err;
    }
    if (who != CAR_IMU_ADDR) {
        ESP_LOGW(TAG, "imu whoami mismatch: 0x%02x", who);
        return ESP_ERR_NOT_FOUND;
    }
    car_imu_write_reg(CAR_IMU_REG_CTRL3_C, 0x44);
    car_imu_write_reg(CAR_IMU_REG_CTRL1_XL, 0x60);
    car_imu_write_reg(CAR_IMU_REG_CTRL2_G, 0x60);
    s_imu_ready = true;
    for (i = 0; i < CAR_CALIB_SAMPLES; ++i) {
        if (car_imu_read_raw(&ax, &ay, &az, &gx, &gy, &gz)) {
            s_cal_gx[n] = gx;
            s_cal_gy[n] = gy;
            s_cal_gz[n] = gz;
            n++;
        }
        vTaskDelay(pdMS_TO_TICKS(CAR_CALIB_DELAY_MS));
    }
    if (n == 0) {
        ESP_LOGW(TAG, "imu calibration failed: no samples");
        s_imu_ready = false;
        return ESP_ERR_TIMEOUT;
    }
    s_bias_x = xiao_car_sensor_gyro_bias(s_cal_gx, (size_t)n);
    s_bias_y = xiao_car_sensor_gyro_bias(s_cal_gy, (size_t)n);
    s_bias_z = xiao_car_sensor_gyro_bias(s_cal_gz, (size_t)n);
    ESP_LOGI(TAG, "LSM6DS3TR-C ready at 0x%02x bias=(%.3f,%.3f,%.3f) dps", CAR_IMU_ADDR,
             (double)s_bias_x, (double)s_bias_y, (double)s_bias_z);
    return ESP_OK;
}

static esp_err_t car_enc_setup_one(car_enc_t *e)
{
    const gpio_config_t io = {
        .pin_bit_mask = (1ULL << e->a) | (1ULL << e->b),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    pcnt_channel_handle_t ch_a;
    pcnt_channel_handle_t ch_b;
    const pcnt_unit_config_t unit_cfg = {
        .low_limit = -CAR_ENC_LIMIT,
        .high_limit = CAR_ENC_LIMIT,
        .flags.accum_count = true,
    };
    const pcnt_glitch_filter_config_t filter = {.max_glitch_ns = 1000};
    const pcnt_chan_config_t a_cfg = {.edge_gpio_num = e->a, .level_gpio_num = e->b};
    const pcnt_chan_config_t b_cfg = {.edge_gpio_num = e->b, .level_gpio_num = e->a};
    esp_err_t err = gpio_config(&io);
    if (err != ESP_OK) {
        return err;
    }
    err = pcnt_new_unit(&unit_cfg, &e->unit);
    if (err != ESP_OK) {
        return err;
    }
    pcnt_unit_set_glitch_filter(e->unit, &filter);
    err = pcnt_new_channel(e->unit, &a_cfg, &ch_a);
    if (err != ESP_OK) {
        return err;
    }
    err = pcnt_new_channel(e->unit, &b_cfg, &ch_b);
    if (err != ESP_OK) {
        return err;
    }
    pcnt_channel_set_edge_action(ch_a, PCNT_CHANNEL_EDGE_ACTION_INCREASE,
                                 PCNT_CHANNEL_EDGE_ACTION_DECREASE);
    pcnt_channel_set_level_action(ch_a, PCNT_CHANNEL_LEVEL_ACTION_KEEP,
                                  PCNT_CHANNEL_LEVEL_ACTION_INVERSE);
    pcnt_channel_set_edge_action(ch_b, PCNT_CHANNEL_EDGE_ACTION_DECREASE,
                                 PCNT_CHANNEL_EDGE_ACTION_INCREASE);
    pcnt_channel_set_level_action(ch_b, PCNT_CHANNEL_LEVEL_ACTION_KEEP,
                                  PCNT_CHANNEL_LEVEL_ACTION_INVERSE);
    pcnt_unit_add_watch_point(e->unit, -CAR_ENC_LIMIT);
    pcnt_unit_add_watch_point(e->unit, CAR_ENC_LIMIT);
    err = pcnt_unit_enable(e->unit);
    if (err != ESP_OK) {
        return err;
    }
    pcnt_unit_clear_count(e->unit);
    return pcnt_unit_start(e->unit);
}

static int32_t car_enc_delta(car_enc_t *e, int32_t count)
{
    int32_t delta = (int32_t)((uint32_t)count - (uint32_t)e->prev_count);
    e->prev_count = count;
    return xiao_car_sensor_apply_sign(delta, e->inverted);
}

static void car_sensor_sample(void)
{
    int64_t now_us = esp_timer_get_time();
    uint32_t window_ms;
    float ax = 0;
    float ay = 0;
    float az = 0;
    float gx = 0;
    float gy = 0;
    float gz = 0;
    int i;
    static int64_t prev_us;
    if (prev_us == 0) {
        for (i = 0; i < 2; ++i) {
            if (s_enc[i].unit) {
                int seed = 0;
                pcnt_unit_get_count(s_enc[i].unit, &seed);
                s_enc[i].prev_count = (int32_t)seed;
            }
        }
        prev_us = now_us;
        return;
    }
    window_ms = (uint32_t)((now_us - prev_us) / 1000);
    prev_us = now_us;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    for (i = 0; i < 2; ++i) {
        int32_t delta = 0;
        if (s_enc[i].unit) {
            int raw = 0;
            pcnt_unit_get_count(s_enc[i].unit, &raw);
            delta = car_enc_delta(&s_enc[i], (int32_t)raw);
        }
        s_enc[i].total += delta;
        if (i == 0) {
            s_snap.left_cps = xiao_car_sensor_cps(delta, window_ms);
            s_snap.left_count = s_enc[i].total;
        } else {
            s_snap.right_cps = xiao_car_sensor_cps(delta, window_ms);
            s_snap.right_count = s_enc[i].total;
        }
    }
    if (car_imu_read_raw(&ax, &ay, &az, &gx, &gy, &gz)) {
        s_snap.imu_available = true;
        s_snap.ax = ax;
        s_snap.ay = ay;
        s_snap.az = az;
        s_snap.gx = gx - s_bias_x;
        s_snap.gy = gy - s_bias_y;
        s_snap.gz = gz - s_bias_z;
    } else {
        s_snap.imu_available = false;
    }
    xSemaphoreGive(s_lock);
}

static void car_sensor_task(void *arg)
{
    (void)arg;
    if (car_imu_bringup() != ESP_OK) {
        ESP_LOGW(TAG, "imu unavailable; sensors keep encoder-only snapshots");
    }
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(CAR_SAMPLE_PERIOD_MS));
        car_sensor_sample();
    }
}

esp_err_t xiao_car_sensors_init(void)
{
    int i;
    if (s_started) {
        return ESP_OK;
    }
    s_lock = xSemaphoreCreateMutex();
    if (!s_lock) {
        return ESP_ERR_NO_MEM;
    }
    for (i = 0; i < 2; ++i) {
        esp_err_t err = car_enc_setup_one(&s_enc[i]);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "encoder %d init failed: %s", i, esp_err_to_name(err));
            s_enc[i].unit = NULL;
        }
    }
    if (xTaskCreate(car_sensor_task, "xiao_sens", 4096, NULL, 5, NULL) != pdPASS) {
        ESP_LOGE(TAG, "sensor task create failed");
        vSemaphoreDelete(s_lock);
        s_lock = NULL;
        return ESP_FAIL;
    }
    s_started = true;
    ESP_LOGI(TAG, "car sensors ready period=%d ms", CAR_SAMPLE_PERIOD_MS);
    return ESP_OK;
}

int xiao_car_sensors_read_json(char *buf, size_t cap)
{
    xiao_car_sensor_reading_t r;
    if (!s_started || !s_lock) {
        return -1;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    r = s_snap;
    xSemaphoreGive(s_lock);
    r.uptime_s = (uint32_t)(esp_timer_get_time() / 1000000);
    return xiao_car_sensor_json(&r, buf, cap);
}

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

#include "xiao_car_manifest.h"
#include "xiao_car_motors.h"
#include "xiao_car_safety.h"
#include "xiao_car_sensors.h"
#include "xiao_car_sequence.h"

/*
 * T-037/T-038: boot-time pre-registration of one Wi-Fi network + HTTP proxy.
 *
 * The serial wifi_proxy= command can only attach a proxy to an already-known
 * network, and a failed provisioning rolls the network back — so a network
 * that needs a proxy to reach the cloud can never acquire one. Writing the
 * network (plus its proxy) straight into the known list lets
 * wifi_known_join_proxy() hand the proxy to network_proxy_tls_connect() when
 * the device joins it, breaking that loop.
 *
 * T-038 moved the hook to a true boot-time path: the T-037 call site was
 * xiao_car_register_commands(), which only runs from build_register_json()
 * when a cloud session is established — never on an unconfigured boot. The
 * work now runs from an ESP_SYSTEM_INIT_FN that spawns a one-shot task.
 *
 * Real values live in xiao_car_netcfg.h (gitignored, local only); without it
 * xiao_car_netcfg.example.h supplies placeholders that register nothing.
 */
#if __has_include("xiao_car_netcfg.h")
#include "xiao_car_netcfg.h"
#elif __has_include("xiao_car_netcfg.example.h")
#include "xiao_car_netcfg.example.h"
#endif

#if defined(XIAO_NET_SSID)
extern "C" {
// main component header, unguarded by the vendored tree: this file is textually
// included into esp32/main/noise_control.cpp, so wifi_known.h resolves via
// main's INCLUDE_DIRS ".". wifi_known_* needs a task with an internal-RAM stack.
#include "wifi_known.h"
}

// One-shot behind a static flag (kept from T-037 verbatim; logic unchanged).
// The task self-deletes so one run is the norm, but a repeat must never
// duplicate the NVS write.
static void xiao_car_net_preregister(void) {
    static bool s_preregistered = false;
    if (s_preregistered) {
        return;
    }
    s_preregistered = true;
    // No local config (empty SSID, or the example header left unedited):
    // leave the known list alone.
    if (XIAO_NET_SSID[0] == '\0' || strcmp(XIAO_NET_SSID, "YOUR_SSID") == 0) {
        return;
    }
    // WIFI_KNOWN_AUTH_PSK: a password says WPA2-Personal or better
    // (esp32/main/wifi_known_auth.h).
    bool ok = wifi_known_remember(XIAO_NET_SSID, XIAO_NET_PASSWORD,
                                  WIFI_KNOWN_AUTH_PSK, XIAO_NET_HIDDEN);
    if (ok && XIAO_PROXY_HOST[0] != '\0') {
        network_proxy_config_t proxy = {};
        proxy.type = NETWORK_PROXY_HTTP;
        strlcpy(proxy.host, XIAO_PROXY_HOST, sizeof proxy.host);
        proxy.port = XIAO_PROXY_PORT;
        ok = wifi_known_set_proxy(XIAO_NET_SSID, &proxy);
    }
    // Never log the password.
    ESP_LOGW(TAG, "car.netcfg: preregistered ssid=%s proxy=%s:%u ok=%d",
             XIAO_NET_SSID, XIAO_PROXY_HOST, (unsigned)XIAO_PROXY_PORT,
             ok ? 1 : 0);
}

// ESP_SYSTEM_INIT_FN is declared in esp_private/startup_internal.h (IDF 6.1.1).
#include "esp_private/startup_internal.h"

// One-shot task: delay for the Wi-Fi stack, preregister, report, self-delete.
// Runs as a task (not ISR, not the init path), so the NVS write inside
// wifi_known_remember() is safe and vTaskDelay is available.
static void xiao_car_netcfg_task(void *arg) {
    (void)arg;
    // wifi_known_init() lives in app.c:7354; real-device logs show the Wi-Fi
    // stack ready ~0.8-1.5s after boot. 4s leaves ample margin.
    vTaskDelay(pdMS_TO_TICKS(4000));
    xiao_car_net_preregister();
    ESP_LOGW(TAG, "car.netcfg: task done");
    vTaskDelete(NULL);
}

// System init fn: SECONDARY stage, CPU0 only, priority 300 (well after
// esp_timer_init_os at 100, well before init_disable_rtc_wdt at 999; nothing
// else in the tree uses 300). The heap is up at this point, and the task is
// scheduled only once the kernel is running, so the 4s delay is relative to
// the full Wi-Fi bring-up path.
// Compile-time gate (card §1.5): the preprocessor cannot inspect string
// content, but C++17 `if constexpr` can — with an empty XIAO_NET_SSID no task
// or registration code is generated at all. The "YOUR_SSID" placeholder case
// stays a runtime early-return inside xiao_car_net_preregister() (unchanged).
ESP_SYSTEM_INIT_FN(car_netcfg_init, SECONDARY, BIT(0), 300)
{
    if constexpr (XIAO_NET_SSID[0] != '\0') {
        BaseType_t ok = xTaskCreate(xiao_car_netcfg_task, "car.netcfg", 4096,
                                    NULL, 5, NULL);
        if (ok != pdPASS) {
            ESP_LOGE(TAG, "car.netcfg: task create failed");
        }
    }
    return ESP_OK;
}
#endif

static cJSON *xiao_car_int_param(const char *description) {
    cJSON *param = cJSON_CreateObject();
    cJSON_AddStringToObject(param, "type", "integer");
    if (description) {
        cJSON_AddStringToObject(param, "description", description);
    }
    return param;
}

// Mirrors the SDK's string_param() (noise_control.cpp); the SDK one is
// static and gated, so keep a local copy for the manifest schema.
static cJSON *xiao_car_string_param(const char *description) {
    cJSON *param = cJSON_CreateObject();
    cJSON_AddStringToObject(param, "type", "string");
    if (description) {
        cJSON_AddStringToObject(param, "description", description);
    }
    return param;
}

static cJSON *xiao_car_error_result(const char *code, const char *message) {
    cJSON *result = cJSON_CreateObject();
    cJSON_AddBoolToObject(result, "ok", false);
    cJSON *error = cJSON_CreateObject();
    cJSON_AddStringToObject(error, "code", code);
    cJSON_AddStringToObject(error, "message", message);
    cJSON_AddItemToObject(result, "error", error);
    return result;
}

static bool xiao_car_get_int(cJSON *params, const char *key, int *out) {
    if (!params) return false;
    cJSON *item = cJSON_GetObjectItem(params, key);
    if (!cJSON_IsNumber(item)) return false;
    *out = item->valueint;
    return true;
}

static cJSON *xiao_car_manifest_units_json(void) {
    cJSON *units = cJSON_CreateArray();
    for (size_t i = 0; i < xiao_car_manifest_count; ++i) {
        const xiao_car_unit_t *u = &xiao_car_manifest[i];
        cJSON *unit = cJSON_CreateObject();
        cJSON_AddStringToObject(unit, "id", u->id);
        cJSON_AddStringToObject(unit, "kind",
                                (u->kind == XIAO_CAR_MOTOR) ? "motor" : "sensor");
        cJSON_AddStringToObject(unit, "name", u->name);
        if (u->param_name) {
            cJSON *param = cJSON_CreateObject();
            cJSON_AddStringToObject(param, "name", u->param_name);
            cJSON_AddNumberToObject(param, "min", u->param_min);
            cJSON_AddNumberToObject(param, "max", u->param_max);
            if (u->unit) {
                cJSON_AddStringToObject(param, "unit", u->unit);
            } else {
                cJSON_AddNullToObject(param, "unit");
            }
            cJSON_AddItemToObject(unit, "param", param);
        } else {
            cJSON_AddNullToObject(unit, "param");
        }
        cJSON_AddStringToObject(unit, "driver_key", u->driver_key);
        if (u->safety_note) {
            cJSON_AddStringToObject(unit, "safety_note", u->safety_note);
        } else {
            cJSON_AddNullToObject(unit, "safety_note");
        }
        cJSON_AddBoolToObject(unit, "available", u->available);
        cJSON_AddItemToArray(units, unit);
    }
    return units;
}

static void xiao_car_register_commands(cJSON *commands) {
    xiao_car_motors_init();
    xiao_car_sensors_init();
    for (size_t i = 0; i < xiao_car_manifest_count; ++i) {
        const xiao_car_unit_t *u = &xiao_car_manifest[i];
        char name[64];
        char desc[160];
        if (u->kind != XIAO_CAR_MOTOR || !u->available) {
            continue;
        }
        snprintf(name, sizeof(name), "car.%s", u->id);
        snprintf(desc, sizeof(desc), "%s: set %s (%d..%d %s)", u->name,
                 u->param_name, u->param_min, u->param_max, u->unit);
        cJSON *required = cJSON_CreateObject();
        cJSON_AddItemToObject(required, u->param_name, xiao_car_int_param(desc));
        add_command(commands, name, desc, required, nullptr);
    }
    add_command(commands, "car.stop",
                "Stop both wheels immediately, abort any running car.sequence, clear the watchdog.",
                nullptr, nullptr);
    {
        cJSON *seq_required = cJSON_CreateObject();
        cJSON_AddItemToObject(
            seq_required, "steps",
            xiao_car_string_param(
                "JSON array string, executed locally in order. Elements: "
                "{\"hand\":\"left\"|\"right\",\"angle\":0..180,\"ms\":0..10000}, "
                "{\"wheel\":[L,R],\"ms\":0..10000}, {\"stop\":true}; optional "
                "trailing {\"repeat\":N} (1..10). Max 32 steps, 30 s total."));
        add_command(commands, "car.sequence",
                    "Run a whole step list (servo moves, wheel drives, waits) in one round trip; ends with wheels at zero.",
                    seq_required, nullptr);
    }
    add_command(commands, "car.sensors",
                "Return a snapshot of IMU, wheel encoders and uptime.",
                nullptr, nullptr);
    add_command(commands, "car.manifest",
                "List every hardware unit: id, kind, param range, driver and safety notes.",
                nullptr, nullptr);
}

static bool xiao_car_invoke(const char *command, cJSON *params,
                            uint64_t session_generation, const char *request_id) {
    if (!command) return false;
    if (strncmp(command, "car.", 4) != 0) return false;
    const char *unit_id = command + 4;

    if (strcmp(unit_id, "stop") == 0) {
        xiao_car_sequence_abort();
        xiao_car_motors_stop_wheels();
        cJSON *result = cJSON_CreateObject();
        cJSON_AddBoolToObject(result, "ok", true);
        cJSON_AddStringToObject(result, "motors", "off");
        queue_result(session_generation, request_id, result);
        return true;
    }

    if (strcmp(unit_id, "sequence") == 0) {
        cJSON *steps = params ? cJSON_GetObjectItem(params, "steps") : nullptr;
        int nsteps = 0;
        uint32_t total_ms = 0;
        char err[160];
        if (!cJSON_IsString(steps) || !steps->valuestring) {
            queue_result(session_generation, request_id,
                         xiao_car_error_result(
                             "invalid_param",
                             "sequence needs a steps JSON string"));
            return true;
        }
        if (xiao_car_sequence_start(steps->valuestring,
                                    strlen(steps->valuestring), &nsteps,
                                    &total_ms, err, sizeof(err)) != 0) {
            queue_result(session_generation, request_id,
                         xiao_car_error_result("invalid_param", err));
            return true;
        }
        cJSON *result = cJSON_CreateObject();
        cJSON_AddBoolToObject(result, "ok", true);
        cJSON_AddNumberToObject(result, "steps", nsteps);
        cJSON_AddNumberToObject(result, "total_ms", (double)total_ms);
        queue_result(session_generation, request_id, result);
        return true;
    }

    if (strcmp(unit_id, "sensors") == 0) {
        char snapshot[320];
        cJSON *result = nullptr;
        if (xiao_car_sensors_read_json(snapshot, sizeof(snapshot)) > 0) {
            result = cJSON_Parse(snapshot);
        }
        if (!result) {
            result = xiao_car_error_result("sensor_unavailable", "no sensor snapshot yet");
        }
        queue_result(session_generation, request_id, result);
        return true;
    }

    if (strcmp(unit_id, "manifest") == 0) {
        cJSON *result = cJSON_CreateObject();
        cJSON_AddBoolToObject(result, "ok", true);
        cJSON_AddItemToObject(result, "units", xiao_car_manifest_units_json());
        queue_result(session_generation, request_id, result);
        return true;
    }

    const xiao_car_unit_t *u = xiao_car_manifest_find(unit_id);
    if (!u || u->kind != XIAO_CAR_MOTOR || !u->available) {
        return false;
    }

    int raw = 0;
    if (!xiao_car_get_int(params, u->param_name, &raw)) {
        char msg[96];
        snprintf(msg, sizeof(msg), "%s must be an integer", u->param_name);
        queue_result(session_generation, request_id,
                     xiao_car_error_result("invalid_param", msg));
        return true;
    }
    int value = xiao_car_safety_clamp_int(raw, u->param_min, u->param_max);
    bool clamped = (value != raw);
    if (!xiao_car_motors_apply(u->driver_key, value)) {
        queue_result(session_generation, request_id,
                     xiao_car_error_result("driver_unavailable", u->id));
        return true;
    }
    cJSON *result = cJSON_CreateObject();
    cJSON_AddBoolToObject(result, "ok", true);
    cJSON_AddStringToObject(result, "id", u->id);
    cJSON_AddNumberToObject(result, u->param_name, value);
    cJSON_AddBoolToObject(result, "clamped", clamped);
    queue_result(session_generation, request_id, result);
    return true;
}

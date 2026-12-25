# XIAO Muse Car Firmware

Open firmware that turns a **Seeed XIAO ESP32-S3 differential-drive car** (two gear
motors + two servo hands + IMU + wheel encoders) into a
[Muse Gadgets](https://github.com/meta/muse-gadget-sdk) gadget, so Muse — Meta's
personal assistant — can drive the car directly through the Muse Gadgets protocol.
The brain describes *what state* it wants; the body (firmware) solves *how* to hold
it: Muse issues atomic commands and the firmware enforces timing and safety locally.

Built on the official ESP32 Device SDK, vendored under `esp32/`, `xplat/` and
`protocols/` (Apache-2.0, upstream commit `4337328` — see `NOTICE`).

> 中文摘要：本仓库把 Seeed XIAO ESP32-S3 差速小车做成 Muse Gadget：Muse（个人智能助手）
> 通过原子命令直接控制两轮与两臂，固件本地强制执行参数钳位、5 秒轮子看门狗与序列停轮
> 等安全逻辑；基于官方 ESP32 Device SDK（vendored，Apache-2.0）。构建用 ESP-IDF v6.1.1，
> `tools-xiao/build.sh <firmware-root> <task>`；国区/受限网络配网见
> `car-app/docs/CN-PROXY-SETUP.md`。

## Hardware

| Subsystem | Driver | Pins | Notes |
| --- | --- | --- | --- |
| Right wheel (M1) | LEDC PWM | GPIO2 / GPIO3 | inverted polarity |
| Left wheel (M2) | LEDC PWM | GPIO11 / GPIO12 | |
| Right encoder | PCNT | GPIO4 / GPIO41 | counts/s + cumulative |
| Left encoder | PCNT | GPIO13 / GPIO9 | counts/s + cumulative |
| Hand right (SERVO0) | LEDC servo | GPIO8 | 0..180°, full speed |
| Hand left (SERVO1) | LEDC servo | GPIO42 | 0..180°, full speed |
| IMU LSM6DS3TR-C | I2C | SDA GPIO5 / SCL GPIO6 | addr `0x6A`, accel + gyro |
| Button | GPIO input | GPIO38 | BOOT / pairing |
| LED strip | RMT | GPIO48 | status |

Chassis: wheelbase **85 mm**, wheel diameter **34 mm** (100 % ≈ 0.35 m/s).
Board: XIAO ESP32-S3, 8/16 MB flash, 8 MB octal PSRAM.

## Commands (8 atomic)

`car.manifest()` is the authoritative hardware list (unit, param range, driver,
safety notes for every registered neuron). At the protocol level:

- `car.wheel_left(speed_pct)` / `car.wheel_right(speed_pct)` — integer −100..100,
  + forward / − reverse / 0 stop; wheels hold speed until the next command or the watchdog.
- `car.hand_left(angle_deg)` / `car.hand_right(angle_deg)` — integer 0..180, 90 = centred.
- `car.stop()` — both wheels to zero immediately; aborts a running sequence.
- `car.sensors()` — snapshot JSON: `imu {ax,ay,az; gx,gy,gz}` (bias removed),
  `encoder {left_cps, right_cps, left_count, right_count}`, `uptime_s`; IMU failure ⇒ `"imu": null`.
- `car.manifest()` — full hardware manifest JSON.
- `car.sequence(steps)` — run a whole action script locally in **one round trip**,
  timing immune to network jitter. Each element is a multi-channel snapshot applied
  on the same tick; omitted channels keep their current value (that is how actions
  overlap):

```json
[
  {"ms": 400, "wheel": [60, 60], "hand_left": 90},
  {"ms": 400, "hand_left": 150},
  {"ms": 400, "hand_left": 90, "wheel": [0, 0]}
]
```

Wheel values clamp to −100..100, hand angles to 0..180; `ms` is a 0..10000 ms hold
after applying. Optional trailing `{"repeat": N}` (1..10). Limits: ≤ 32 base steps,
≤ 256 after repeat expansion, ≤ 30 s total; a bad step rejects the whole command.

## Safety (firmware-enforced, cannot be disabled from the brain)

- Every parameter is physically clamped at the firmware boundary.
- **5 s wheel watchdog**: wheels auto-stop 5 s after the last wheel command —
  a disconnect fail-safe, not a speed limit. Sequence steps feed the watchdog.
- Wheels are set to zero when a sequence ends (naturally or via `car.stop()`).
- Servos run at full mechanical speed with **no ramp** (owner's design decision).

## Build

ESP-IDF **v6.1.1** (the SDK states v6.0.3; v6.1.1 is what this firmware is built and
flashed with in practice).

```sh
tools-xiao/build.sh <firmware-root> [task-name]   # rsync + idf.py build (WSL-friendly)
tools-xiao/host_tests.sh                          # host unit tests (safety, manifest,
                                                  # sensor math, sequence executor)
```

Pairing needs an SDK token kept **out of the repo**: point `MUSE_SDK_TOKEN_FRAGMENT`
at a one-line sdkconfig fragment, e.g.

```sh
# ~/muse-secrets/sdkconfig.sdk_token  (never commit this file)
CONFIG_GADGET_SDK_TOKEN="mgst_<YOUR_SDK_TOKEN>"
MUSE_SDK_TOKEN_FRAGMENT=~/muse-secrets/sdkconfig.sdk_token tools-xiao/build.sh .
```

Flash offsets (ESP32-S3 default layout): bootloader `0x0`, partition table `0x10000`,
otadata `0x1d000`, phy_init `0x1f000`, app `0x20000`.

## Pair with the Muse App

1. Muse App → **Settings → Devices → Developer mode → Allow community devices**.
2. Add the gadget advertised as **`MuseGadget-XXXXXX`** (suffix from the device).
3. **Short-press BOOT only after the prompt appears** on screen (a long 5 s press resets).
4. Pick your Wi-Fi, submit; wait for `wifi=up ws=up` on the serial console.

On mainland-China or otherwise restricted networks the gadget needs an HTTP proxy
saved per Wi-Fi network; the full, field-tested procedure is in
[`car-app/docs/CN-PROXY-SETUP.md`](car-app/docs/CN-PROXY-SETUP.md).

## Layout

```
esp32/        vendored Muse Gadgets ESP32 Device SDK (build root, Apache-2.0)
xplat/        vendored shared C code (audio/codecs/link setup)
protocols/    vendored protocol docs + consistency test vectors
car-app/      this gadget: component xiao_car (motors/sensors/safety/sequence/
              manifest), device guide.md, docs/
tools-xiao/   build.sh, host_tests.sh, secret_scan.sh (self-check)
```

## License

Apache-2.0 for this project's code — see [`LICENSE`](LICENSE) and
[`NOTICE`](NOTICE). The vendored SDK and its third-party components keep their
respective licenses, all listed in `NOTICE`. `esp32/dev_signing_key.pem` is an
upstream, dev-only signing key; never use it for production.

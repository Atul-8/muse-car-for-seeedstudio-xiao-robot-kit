English | [简体中文](README.zh-CN.md)

# muse-car-for-seeedstudio-xiao-robot-kit

**A robot body fully handed over to Muse: Muse programs and controls it itself.**

Built on the Seeed Studio XIAO ESP32-S3 robot kit, the car is a
[Muse Gadgets](https://github.com/meta/muse-gadget-sdk) gadget: Muse drives it
directly over the Muse Gadgets protocol. It builds on the official ESP32 Device
SDK, vendored under `esp32/`, `xplat/` and `protocols/` (Apache-2.0, upstream
commit `4337328` — see `NOTICE`).

## ✨ Two highlights

### Feature 1 — A body fully controlled by Muse

The wheels, the arms and the sensors are registered as atomic capabilities
(`car.manifest()`). Muse reads the manifest, writes its own control logic on top
of it and decides what the car does:

- **Atomic commands** — `car.wheel_left/right(speed_pct)`, `car.hand_left/right(angle_deg)`,
  `car.stop()`, `car.sensors()`, `car.manifest()`. Each one is a single physical
  capability with a unit and a range; nothing above it is baked in.
- **Multi-channel sequence** — `car.sequence(steps)` runs a whole action script
  locally in **one round trip**, so timing is immune to network jitter. Each
  element is a snapshot applied on the same tick; omitted channels keep their
  current value (that is how an arm move overlaps a turn):

```json
[
  {"ms": 400, "wheel": [60, 60], "hand_left": 90},
  {"ms": 400, "hand_left": 150},
  {"ms": 400, "hand_left": 90, "wheel": [0, 0]}
]
```

  `ms` is the 0..10000 ms hold after applying. Optional trailing `{"repeat": N}`
  (1..10). Limits: ≤ 32 base steps, ≤ 256 after repeat expansion, ≤ 30 s total;
  a bad step rejects the whole command.
- **Sensor readings** — `car.sensors()` returns IMU accel + gyro (bias removed),
  encoder counts/s and cumulative counts, and uptime, so the control loop can
  close on measurements instead of guesses.

The firmware keeps only the physical boundaries and a disconnect fail-safe, and
does no trajectory solving — **the body offers capabilities; the brain decides
everything else.** Sequence timing runs on a hardware time base (GPTimer tick with
an IRAM-safe alarm ISR feeding a worker task), not on software delays.

### Feature 2 — 🪜 Debugging where Muse needs a proxy

**The problem.** The gadget has to reach `api.muse.ai` / `hatch-api.meta.ai`
directly. On some networks that path simply does not work. A device has no notion
of a Windows "system proxy", and TUN mode is unreliable on plenty of machines
(fake-ip answers make `ping` and TCP look alive when nothing is reachable).

**What this project does — the highlight: no TUN, the device routes straight to
the HTTP proxy port you choose.** At boot the firmware pre-registers the Wi-Fi
network *together with* its proxy (`wifi_known_remember` + `wifi_known_set_proxy`),
so the moment the device joins that Wi-Fi, every connection it makes to Muse goes
out through that port.

```
phone/car ──Wi-Fi──▶ PC (mobile hotspot) ──▶ 127.0.0.1:7890 proxy ──▶ muse.ai
```

Steps (full field-tested write-up: [`car-app/docs/CN-PROXY-SETUP.md`](car-app/docs/CN-PROXY-SETUP.md)):

1. Proxy client (Clash/mihomo etc.): **TUN off, system proxy on, allow LAN
   connections on**; note the mixed port (default 7890).
2. Turn on the PC's 2.4 GHz mobile hotspot (example SSID `JAMTEST`); the gateway
   is usually `192.168.137.1` (Windows default).
3. Copy `car-app/components/xiao_car/include/xiao_car_netcfg.example.h` to
   `xiao_car_netcfg.h` and fill in SSID / password / proxy host / port (that file
   is gitignored).
4. Build and flash; the boot log should show `car.netcfg: preregistered ... ok=1`.
5. Pair in the Muse App as usual — the device joins the Muse cloud through the
   proxy.

Verified on hardware: with this path provisioning succeeds and the car is
controllable end to end (`wifi=up → ws=up`).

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

`car.manifest()` is the authoritative hardware list — unit, param range, driver and
safety notes for every registered neuron.

| Command | Range | Note |
| --- | --- | --- |
| `car.wheel_left` / `car.wheel_right` | −100..100 | + forward, − reverse, 0 stop |
| `car.hand_left` / `car.hand_right` | 0..180 | 90 = centred |
| `car.stop` | — | both wheels to zero, aborts a running sequence |
| `car.sensors` | — | IMU + encoder + uptime snapshot JSON; IMU failure ⇒ `"imu": null` |
| `car.manifest` | — | full hardware manifest JSON |
| `car.sequence` | see Feature 1 | one-round-trip action script |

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

Both scripts derive every path from their own location inside the repository, so
the tree builds from any checkout location — nothing outside the repo is required.

Wi-Fi credentials and the HTTP proxy are **not** in the repo. The firmware compiles
without them: `xiao_car_netcfg.example.h` is used as a fallback and registers no
network at boot. To pre-register a network + proxy (see Feature 2), copy that file
to `xiao_car_netcfg.h` next to it — gitignored, never commit it.

Pairing needs an SDK token kept **out of the repo**: point `MUSE_SDK_TOKEN_FRAGMENT`
at a one-line sdkconfig fragment, e.g.

```sh
# ~/muse-secrets/sdkconfig.sdk_token  (never commit this file)
CONFIG_GADGET_SDK_TOKEN="mgst_<YOUR_SDK_TOKEN>"
MUSE_SDK_TOKEN_FRAGMENT=~/muse-secrets/sdkconfig.sdk_token tools-xiao/build.sh .
```

Without that fragment the build still succeeds; only pairing fails.

## Flash

Flash offsets (ESP32-S3 default layout): bootloader `0x0`, partition table `0x10000`,
otadata `0x1d000`, phy_init `0x1f000`, app `0x20000`.

```sh
idf.py -p <PORT> flash            # from car-app/ after an ESP-IDF export.sh
```

## Pair with the Muse App

1. Muse App → **Settings → Devices → Developer mode → Allow community devices**.
2. Add the gadget advertised as **`MuseGadget-XXXXXX`** (suffix from the device).
3. **Short-press BOOT only after the prompt appears** on screen (a long 5 s press resets).
4. Pick your Wi-Fi, submit; wait for `wifi=up ws=up` on the serial console.

On networks where Muse is only reachable through a proxy, configure the boot-time
pre-registration first — see **Feature 2** above.

## Layout

```
esp32/        vendored Muse Gadgets ESP32 Device SDK (build root, Apache-2.0)
xplat/        vendored shared C code (audio/codecs/link setup, Apache-2.0)
protocols/    vendored protocol docs + consistency test vectors (Apache-2.0)
car-app/      this gadget: component xiao_car (motors/sensors/safety/sequence/
              manifest), device guide.md, docs/                (MIT)
tools-xiao/   build.sh, host_tests.sh, secret_scan.sh          (MIT)
LICENSES/     Apache-2.0.txt (vendored SDK), MIT.txt (this project)
```

## License

Split licensing — see [`NOTICE`](NOTICE) for the full breakdown:

- **MIT** for this project's own code (`car-app/`, `tools-xiao/`, docs) — full text
  in [`LICENSE`](LICENSE), copy in [`LICENSES/MIT.txt`](LICENSES/MIT.txt).
- **Apache License 2.0** for the vendored SDK (`esp32/`, `xplat/`, `protocols/`,
  from [meta/muse-gadget-sdk](https://github.com/meta/muse-gadget-sdk) at commit
  `4337328`), kept verbatim with its original file headers; these directories are
  **not** MIT. Full text in [`LICENSES/Apache-2.0.txt`](LICENSES/Apache-2.0.txt).
- **Third-party components** inside the vendored SDK (tinyh264 Apache-2.0,
  libvpx_vp8 BSD-3-Clause, minimp3 CC0-1.0, fonts OFL-1.1, LVGL test vectors MIT,
  …) keep their own licenses; the authoritative list is `esp32/README.md`
  ("License") plus `esp32/licenses/`.

`esp32/dev_signing_key.pem` is an upstream, dev-only signing key; never use it for
production.

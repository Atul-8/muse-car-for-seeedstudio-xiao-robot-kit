[English](README.md) | 简体中文

# muse-car-for-seeedstudio-xiao-robot-kit

**一个完全交给 Muse 自己编程控制的机器身体。**

本固件基于 Seeed Studio XIAO ESP32-S3 机器人套件，把轮子、手臂和传感器登记为原子能力
（`car.manifest`）；Muse 通过原子命令、多通道序列与传感器读数自行编写控制逻辑。固件只保留
物理边界与断线保险，不做轨迹解算——身体只提供能力，其余全部由大脑决定。

这辆小车是一个 [Muse Gadgets](https://github.com/meta/muse-gadget-sdk) gadget，Muse 可以
通过 Muse Gadgets 协议直接驱动它。固件构建在官方 ESP32 Device SDK 之上，SDK 以 vendored
形式放在 `esp32/`、`xplat/`、`protocols/`（Apache-2.0，上游提交 `4337328`，见 `NOTICE`）。

## 硬件

| 子系统 | 驱动 | 引脚 | 备注 |
| --- | --- | --- | --- |
| 右轮 (M1) | LEDC PWM | GPIO2 / GPIO3 | 极性反转 |
| 左轮 (M2) | LEDC PWM | GPIO11 / GPIO12 | |
| 右编码器 | PCNT | GPIO4 / GPIO41 | counts/s + 累计计数 |
| 左编码器 | PCNT | GPIO13 / GPIO9 | counts/s + 累计计数 |
| 右手 (SERVO0) | LEDC 舵机 | GPIO8 | 0..180°，全速 |
| 左手 (SERVO1) | LEDC 舵机 | GPIO42 | 0..180°，全速 |
| IMU LSM6DS3TR-C | I2C | SDA GPIO5 / SCL GPIO6 | 地址 `0x6A`，加速度 + 角速度 |
| 按键 | GPIO 输入 | GPIO38 | BOOT / 配对 |
| 灯带 | RMT | GPIO48 | 状态指示 |

底盘：轴距 **85 mm**，轮径 **34 mm**（100 % ≈ 0.35 m/s）。
板子：XIAO ESP32-S3，8/16 MB flash，8 MB octal PSRAM。

## 命令（8 个原子命令）

`car.manifest()` 是权威的硬件清单（每个已注册神经元的单位、参数范围、驱动与安全提示）。
协议层面的命令：

- `car.wheel_left(speed_pct)` / `car.wheel_right(speed_pct)` — 整数 −100..100，
  正为前进 / 负为后退 / 0 为停止；轮子保持该速度直到下一条命令或看门狗触发。
- `car.hand_left(angle_deg)` / `car.hand_right(angle_deg)` — 整数 0..180，90 为中位。
- `car.stop()` — 两轮立即归零；同时中止正在运行的序列。
- `car.sensors()` — 快照 JSON：`imu {ax,ay,az; gx,gy,gz}`（已去零偏）、
  `encoder {left_cps, right_cps, left_count, right_count}`、`uptime_s`；IMU 故障时 `"imu": null`。
- `car.manifest()` — 完整硬件清单 JSON。
- `car.sequence(steps)` — 在**一次往返**里本地跑完整段动作脚本，计时不受网络抖动影响。
  每个元素是同一 tick 上应用的多通道快照；省略的通道保持当前值（这正是动作叠加的方式）：

```json
[
  {"ms": 400, "wheel": [60, 60], "hand_left": 90},
  {"ms": 400, "hand_left": 150},
  {"ms": 400, "hand_left": 90, "wheel": [0, 0]}
]
```

轮速钳位到 −100..100，手掌角度钳位到 0..180；`ms` 是应用后的保持时间，0..10000 ms。
可选尾项 `{"repeat": N}`（1..10）。限制：基础步 ≤ 32，展开后 ≤ 256 步，总时长 ≤ 30 s；
任何一步不合法即整条命令被拒绝。

## 安全（固件强制执行，大脑无法关闭）

- 每个参数都在固件边界做物理钳位。
- **5 秒轮子看门狗**：最后一条轮子命令之后 5 秒自动停轮——这是断线保险，不是限速。
  序列步会持续喂狗。
- 序列结束（自然结束或 `car.stop()`）时轮子归零。
- 舵机以机械全速运行，**无渐变**（所有者设计裁定）。

## 构建

ESP-IDF **v6.1.1**（SDK 声明的是 v6.0.3；实际构建与烧录用的是 v6.1.1）。

```sh
tools-xiao/build.sh <firmware-root> [task-name]   # rsync + idf.py build（WSL 友好）
tools-xiao/host_tests.sh                          # 主机端单元测试（安全、manifest、
                                                  # 传感器数学、序列执行器）
```

两个脚本的路径全部由自身位置推导，仓库放在任何目录都能构建——不依赖仓库之外的任何路径。

Wi-Fi 凭据与 HTTP 代理**不入库**。没有它们固件一样能编译：
`car-app/components/xiao_car/include/xiao_car_netcfg.example.h` 作为兜底被引入，启动时不登记
任何网络。需要预登记网络时，把该文件复制为同目录的 `xiao_car_netcfg.h`（已 gitignore，
禁止提交），填入 SSID / 密码 / 代理。

配对需要 SDK token，且必须**留在仓库外**：把 `MUSE_SDK_TOKEN_FRAGMENT` 指向一个单行
sdkconfig 片段：

```sh
# ~/muse-secrets/sdkconfig.sdk_token（禁止提交该文件）
CONFIG_GADGET_SDK_TOKEN="mgst_<YOUR_SDK_TOKEN>"
MUSE_SDK_TOKEN_FRAGMENT=~/muse-secrets/sdkconfig.sdk_token tools-xiao/build.sh .
```

没有该片段时构建依然成功，只是配对会失败。

## 烧录

烧录偏移（ESP32-S3 默认分区布局）：bootloader `0x0`、分区表 `0x10000`、
otadata `0x1d000`、phy_init `0x1f000`、app `0x20000`。

```sh
idf.py -p <PORT> flash            # 在 car-app/ 目录、已 source ESP-IDF export.sh 后执行
```

## 与 Muse App 配对

1. Muse App → **Settings → Devices → Developer mode → Allow community devices**。
2. 添加名为 **`MuseGadget-XXXXXX`** 的设备（后缀取自设备本身）。
3. **只有在屏幕上出现提示后才短按 BOOT**（长按 5 秒是复位）。
4. 选择 Wi-Fi 并提交；等串口控制台打印 `wifi=up ws=up`。

在中国大陆或其他受限网络下，该 gadget 需要按 Wi-Fi 网络保存一个 HTTP 代理；完整且经过实地
验证的步骤见 [`car-app/docs/CN-PROXY-SETUP.md`](car-app/docs/CN-PROXY-SETUP.md)。

## 目录结构

```
esp32/        vendored Muse Gadgets ESP32 Device SDK（构建根，Apache-2.0）
xplat/        vendored 共享 C 代码（音频/编解码/链路建立，Apache-2.0）
protocols/    vendored 协议文档 + 一致性测试向量（Apache-2.0）
car-app/      本 gadget：组件 xiao_car（电机/传感器/安全/序列/manifest）、
              设备 guide.md、docs/                          （MIT）
tools-xiao/   build.sh、host_tests.sh、secret_scan.sh        （MIT）
LICENSES/     Apache-2.0.txt（vendored SDK）、MIT.txt（本项目）
```

## 许可

许可划分——完整说明见 [`NOTICE`](NOTICE)：

- **MIT**：本项目自有代码（`car-app/`、`tools-xiao/`、文档）——全文见
  [`LICENSE`](LICENSE)，副本在 [`LICENSES/MIT.txt`](LICENSES/MIT.txt)。
- **Apache License 2.0**：vendored SDK（`esp32/`、`xplat/`、`protocols/`，来自
  [meta/muse-gadget-sdk](https://github.com/meta/muse-gadget-sdk) @ `4337328`），原样保留
  其 LICENSE 与文件头；这些目录**不适用 MIT**。全文见
  [`LICENSES/Apache-2.0.txt`](LICENSES/Apache-2.0.txt)。
- **第三方组件**（vendored SDK 内的 tinyh264 Apache-2.0、libvpx_vp8 BSD-3-Clause、
  minimp3 CC0-1.0、字体 OFL-1.1、LVGL 测试向量 MIT 等）各自保留其上游许可；权威清单见
  `esp32/README.md`（"License"）与 `esp32/licenses/`。

`esp32/dev_signing_key.pem` 是上游公开的开发用签名密钥，绝不可用于签发生产固件。

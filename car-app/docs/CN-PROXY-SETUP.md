# 国区网络下让 Muse Gadget 经电脑代理连 Muse 云（实测可行，2026-12-25）

> 适用：Muse Gadgets SDK（vendored `firmware-muse/`）构建的固件，在中国大陆网络、电脑运行 Clash Verge/mihomo。
> 结论先行：小车不能使用"系统代理"，但 SDK 固件支持**按 Wi‑Fi 网络保存的 HTTP 代理**；把这个代理在**开机时预登记**，配网即可成功。本文件记录完整方法、证据与坑。

## 1. 问题（实测）

| 事实 | 证据 |
| --- | --- |
| 小车直连不到 Muse 云 | 从同一网络 `Invoke-WebRequest https://api.muse.ai` → "基础连接已关闭"；`hatch-api.meta.ai` 同样 |
| 固件要连的域名 | `esp32/main` 源码：`https://api.muse.ai`、`https://hatch-api.meta.ai` |
| TUN 模式在这台电脑上有 bug | 开启后所有流量（含百度）失败；ping/TCP "通"是 fake‑ip 本地应答，不代表可达 |
| 电脑的代理节点本身可用 | TUN 关、系统代理开：`curl -4 --ssl-no-revoke -x http://127.0.0.1:7890 https://api.muse.ai` → HTTP 404（0.68 s）；`hatch-api.meta.ai` → 403；节点延迟 203 ms |

## 2. 为什么小车不能"借用"系统代理，但能用 HTTP 代理

- 系统代理只是 Windows 给应用层的一个设置；手机热点/电脑热点转发出去的设备流量不经过它。设备只能在网络层（TUN/透明代理）或自身支持代理两种方式里选。
- SDK 固件原生支持代理：串口命令 `>wifi_proxy={"ssid":"<SSID>","proxy":{"type":"http","host":"<ip>","port":<port>}}`（解析器 `esp32/main/sdk_token_console.c`），保存到 `wifi_known` 的按 SSID 配置；Noise 控制会话（`muse_chat_session.cpp` 的 `network_proxy_tls_connect`）与账户 API（`network_proxy_http_transport`）都会带出该代理。Kconfig `CONFIG_GADGET_SDK_TOKEN_CONSOLE` 默认 `y`。

## 3. 死循环与解法

- 代理只能存到**已知网络**；而配网失败会回滚并**丢弃网络**（实测：三次配网失败后 `>wifi_proxy={"ssid":"<HOTSPOT_SSID>"}` 均返回 `error unknown_network`）；配网要成功又需要代理。
- 解法：在 car‑app 里加**开机预登记**钩子（提交 `4a53d6e` + `3d7744f`）：
  - `ESP_SYSTEM_INIT_FN(car_netcfg_init, SECONDARY, BIT(0), 300)` 建任务 → 延时 4 s（`wifi_known_init()` 在 `app.c` 的 `app_run()`，真机 ~1.5 s 就绪）→ `wifi_known_remember(ssid, psk, WPA2, hidden)` + `wifi_known_set_proxy(ssid, {http, host, port})`。
  - 真实 SSID/密码/代理放 `components/xiao_car/include/xiao_car_netcfg.h`（已 `.gitignore`），提交的是 `xiao_car_netcfg.example.h`。
  - 真机日志（开机 4.6 s）：`car.netcfg: preregistered ssid=<HOTSPOT_SSID> proxy=192.168.137.1:7890 ok=1`。
- 上一版把钩子挂在 `xiao_car_register_commands()` 首行**无效**：该函数只由 `build_register_json()` 在建立云端会话时调用，不在开机路径。

## 4. 操作步骤（复现）

1. Clash Verge：**TUN 关**；**系统代理开**；**局域网连接开**（mihomo 监听 `:::7890`，热点网段可达）。
2. Windows 移动热点：2.4 GHz、WPA2、纯英文 SSID；网关固定 `192.168.137.1`（Windows mobile hotspot default gateway，`Get-NetIPAddress` 可见）。
3. 固件：复制 `xiao_car_netcfg.example.h` → `xiao_car_netcfg.h`，填 SSID/密码/`192.168.137.1`/`7890`；`tools-xiao/build.sh` 构建；烧录。
4. 开机日志出现 `car.netcfg: preregistered ... ok=1` 后，在 Muse App 配对：选 `MuseGadget-<MAC尾>` → **等提示出现后短按 BOOT** → 选该热点 → 提交。
5. 成功标志：App 不再报"无法连接这台设备"；串口 `wifi=up` → `ws=up`；状态灯变绿。

## 5. 坑（全部踩过）

| 坑 | 现象 | 规则 |
| --- | --- | --- |
| 配对期间轮询串口 | 每秒开关串口会拉 DTR/RTS，可能触发 ESP32‑S3 原生 USB 复位；App 刚连上就被打断 | **BLE 配对期间不碰串口**；需要查状态只做一次性查询 |
| PowerShell 5.1 传 JSON 给原生命令 | 内层双引号被吃掉，设备回 `error invalid` | JSON 在 Python 里用 `json.dumps` 拼，不经 PowerShell 参数 |
| curl 的 schannel 吊销检查 | `CRYPT_E_REVOCATION_OFFLINE` / 握手失败等假阴性 | 加 `--ssl-no-revoke`，并 `-4` 强制 IPv4 |
| TUN 下 ping/TCP "通" | fake‑ip 本地应答，0 ms 握手成功 | 可达性只认完整 HTTPS 往返 |
| 按键时机 | 配对提示出现前按 BOOT 无效 | 提示出现后再短按；长按 5 s 是重置 |
| Windows 防火墙 | 可能拦热点网段访问 `192.168.137.1:7890` | 若代理连接被拒，放行 mihomo 入站（管理员） |

## 6. 验证结果（2026-12-25）

- 已验证：预登记后 Muse App 配网成功，设备 `setup=done wifi=up ws=up raw=up`，经代理与 Muse 云建立会话，Muse 可下发 `car.*` 命令控制轮/臂并读取 `car.sensors`。
- 已验证：Windows 防火墙未拦截热点网段 → `192.168.137.1:7890`，无需额外放行。
- 条件：电脑 Clash Verge 需保持 TUN 关、系统代理开、局域网连接开；热点保持 2.4 GHz。
- 未验证：其他网络环境（路由器级代理、手机热点共享 VPN）。

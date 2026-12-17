# SmartScreen Cockpit

车载座舱中控终端原型：**i.MX6ULL + LVGL 8.3**，接入小智（Xiaozhi）语音，通过 MCP 工具控制车灯。

> 个人学习项目。代码以"能跑通、能讲清"为目标，包含平台适配、语音链路和车控等实现，不是量产代码。

## 功能

- **中控 UI**：1024×600 LVGL 界面，包含主页面（时钟 / 天气 / 功能入口）、设置、闹钟、弹窗和小智语音页
- **语音交互**：小智协议接入
  - OTA 设备激活（HTTPS，Device-Id / Client-Id）
  - 手写 RFC 6455 WebSocket 客户端（TLS、掩码、Ping/Pong、Close、超时与断线区分）
  - Opus 16 kHz / 60 ms 音频上下行、ALSA 采集与播放
  - 能量 VAD（自适应噪声底、hangover、长语音重校准）
  - TTS 播放期间禁麦（防回声自触发）
  - 断线重连：复用 token、连续短会话后重新激活、退避 1→2→4→8 s
- **车控**：字符设备驱动 `/dev/100ask_led` 控制两路 GPIO 车灯（GPIO131 / GPIO132），通过 MCP `set_light` 工具供模型调用
- **平台**：i.MX6ULL（fbdev + evdev + ALSA/WM8960）、x86 SDL2 仿真
- **多线程**：LVGL 主线程、调度线程、WebSocket 收发、音频采集/播放、UDP 桥接，事件队列跨线程更新 UI

## 目录结构

```
app/                   主应用：LVGL 页面、资源（字体/图片/音乐）、配置读写
component/
  xiaozhi/             小智语音组件（按功能拆分，见下表）
  font/ net/ osal/ player/ wifi/ usb_hid/ hal/
platform/
  imx6ull/             i.MX6ULL 平台适配（fbdev/evdev/HAL、交叉库）
  x86linux/            PC 仿真平台（SDL2）
lvgl/                  LVGL 8.3.1（已移除官方 demos）
scripts/build_deps_imx6ull.sh   交叉编译第三方库（freetype/curl/cJSON/mbedTLS）
CMakeLists.txt
build.sh
```

## xiaozhi 模块

| 文件 | 职责 |
| --- | --- |
| `xz_voice.c` | 对外的语音生命周期：启动/停止、调度线程、事件队列、激活与重连策略 |
| `xz_protocol.c` | 协议层：hello / listen / stt / tts / mcp 消息处理，UDP 音频桥（5555/5556/5557） |
| `xz_ws.c` | WebSocket 传输层：TCP、TLS（OpenSSL）、RFC 6455 握手与帧收发、读超时区分 |
| `xz_ota.c` | OTA 激活：HTTPS POST、返回 websocket 地址与 token |
| `xz_mcp.c` | MCP JSON-RPC：initialize、tools/list、tools/call，工具 schema 与参数校验 |
| `xz_device.c` | 车灯控制：`/dev/100ask_led` 字符设备协议与 sysfs 兜底 |
| `xz_audio.c` | ALSA 采集/播放、Opus 编解码、UDP 音频收发与 VAD 调用 |
| `xz_vad.c` | 能量 VAD：自适应噪声底、固定门限、hangover、重校准 |
| `xz_json.c` | 轻量 JSON 字段读取 |
| `xz_util.c` | CA 路径查找、MAC→UUID 等工具函数 |
| `xz_config.h` | 端口、采样率、默认设备 MAC 等常量 |

公开接口在 `xz_voice.h`，由 `app/ui/page_voice.c` 调用。

## 构建

环境要求：`cmake >= 3.15`；Linux 仿真需要 `libsdl2-dev`。

1. 修改 `build.sh` 里的 `toolchain_path` 为你的交叉工具链路径。
2. 选择平台编译：

```bash
./build.sh -clean
./build.sh -imx6ull   # 板端
./build.sh -linux     # x86 仿真
```

i.MX6ULL 首次编译前如需重建第三方库，执行一次 `scripts/build_deps_imx6ull.sh`（`platform/imx6ull/lib` 中已带静态库，可直接编译）。

产物在 `build/app/demo4`，资源在 `build/app/res/`。

## 运行（i.MX6ULL）

```bash
scp -r build/app/res/* root@<板子IP>:/usr/res/
scp build/app/demo4     root@<板子IP>:/usr/bin/
```

在板端启动脚本（如 `/etc/init.d/rc.final` 或 `S99` 脚本）中先停掉占用 framebuffer 的厂商 UI，再启动 `demo4`。

### 环境变量

| 变量 | 说明 |
| --- | --- |
| `XZ_MAC` | 设备 MAC（默认 `02:00:00:00:11:03`） |
| `XZ_CA` | CA 证书路径（默认自动查找） |
| `XZ_INSECURE=1` | 跳过 TLS 证书校验（仅调试） |
| `XZ_VERBOSE=1` | 打印连接/协议日志 |
| `XZ_MCP=0` | 关闭 MCP 能力声明（默认开启） |
| `SOUND_DEVICE` | ALSA 设备（默认 `default`） |
| `SOUND_VAD` | 固定 VAD 门限（不设则自适应） |
| `LED_ACTIVE_LOW` | 车灯电平极性（默认低电平点亮） |

## 说明

- 本仓库是学习项目，旧版 UI（含 BLE Mesh 氛围灯实验代码）和 `build_deps/` 未纳入；语音 MCP 当前注册的是车灯工具 `set_light`。
- 第三方组件遵循各自许可：LVGL（MIT）、libcurl、mbedTLS、FreeType、Opus、ALSA、cJSON、SDL2。

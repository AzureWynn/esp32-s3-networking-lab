# ESP32-S3 Networking Lab

这个仓库是围绕 ESP32-S3 做的一组实验记录。想验证的不是单个 Demo，而是一条完整链路：**外设采集 → 设备联网 → Web 交互 → MQTT 上报 → 服务端接收**。同时也想保留代码分层和调试过程，方便之后写博客或简历时展开讲。

把实现按四个能力层次来看，把构建、SDK 替换、踩坑和刷写过程留在 `doc/` 里。

## 1. 按四层看这个实验

| 层次 | 能力 | 主要实现 | 做了什么 |
| --- | --- | --- | --- |
| ① GPIO & Hardware Interaction | 呼吸灯 | `arduino/src/led/`、`arduino/src/touch/` | GPIO48 的 WS2812 呼吸/固定色/熄灭状态机；GPIO4 电容触摸触发 LED 状态切换 |
|  | 触摸交互 | `arduino/src/touch/CapTouchDriver.*` | 基线校准、阈值判断、去抖和边沿检测 |
|  | 温度传感器 | `arduino/src/sensor/Dht11Sensor.*` | GPIO15 的 DHT11 单总线读取，自己做时序和校验和，没有引入第三方 DHT 库 |
| ② Network Connectivity | Wi-Fi 扫描/配置 | `arduino/src/wifi/` | STA/AP 切换、`/wifi.json` 保存配置、扫描缓存、SmartConfig 入口、串口命令 |
|  | AP 模式 | `arduino/src/wifi/EspWifiDriver.*` | 没有配置时开启 `ESP32-W` 热点，提供 `http://192.168.4.1` 配网页面 |
|  | NAPT | `arduino/src/wifi/NaptBridge.*` | 在本地替换过支持 NAPT 的 SDK 后，上板验证了 AP+STA 转发 |
| ③ Embedded Web Service | Web 服务 | `arduino/src/web/WebServerController.*` | HTTP 端口 80；LED 控制页、Wi-Fi 状态/扫描/保存/重置、SmartConfig 触发 |
|  | Wi-Fi 配置入口 | 同上 | 未连接时进入配网页，已连接时主页是 LED 控制页并带 Wi-Fi 设置面板 |
| ④ IoT Messaging | MQTT 客户端 | `arduino/src/mqtt/MqttClient.*` | 自实现 MQTT 3.1.1，基于 `WiFiClient`，支持 QoS0/1、keepalive 和自动重连 |
|  | 温度/状态上报 | `arduino/src/mqtt/MqttController.cpp` | `esp32/device/status` 周期上报 Wi-Fi、LED、堆内存、温度、湿度；订阅 `esp32/device/cmd` 控制设备 |
|  | Go 接收端 | `server/` | 订阅状态、写 JSONL、通过 SSE/HTTP API 展示并下发命令 |

## 2. 重点跑通的数据链路

这条链路是在这个实验里最想展示的部分：

```text
Temperature Sensor ──▶ ESP32-S3 ──▶ MQTT Broker ──▶ Backend Service
   DHT11 读取温度       采集并组织 MQTT 消息   发布与接收       订阅并接收温度数据
```

- **Temperature Sensor**：GPIO15 上的 DHT11 周期读取温度和湿度。
- **ESP32-S3**：把传感器数据、Wi-Fi 状态、LED 状态和堆内存组织成 `esp32/device/status` JSON 消息。
- **MQTT Broker**：负责消息发布与接收；真实地址和凭据都不写进仓库。
- **Backend Service**：Go 服务订阅 `esp32/device/status`，把状态与温度数据落盘，并通过 Web/SSE 展示。

在板上跑通过 Web LED 控制页、Wi-Fi STA 连接、MQTT 状态/命令链路、DHT 温度字段上报和 NAPT。下面这张是留下的设备端 Web 页面截图，SSID 和设备 IP 已经裁剪掉：

![Web LED 控制页实测截图（脱敏）](doc/assets/web-led-control-sanitized.jpg)

## 3. 硬件与环境

### 硬件

| 项目 | 信息 |
| --- | --- |
| 开发板 | ESP32-S3-DevKitC-1 |
| 模组 | ESP32-S3-WROOM-1-N16R8 |
| 芯片 | ESP32-S3，Xtensa LX7 双核 |
| Flash / PSRAM | 16 MB Flash + 8 MB OPI PSRAM |
| USB 转串口 | WCH CH9102，UART0 为 GPIO43/44 |
| LED | WS2812（GRB），GPIO48 |
| 触摸引脚 | GPIO4（TOUCH4） |
| DHT11 数据脚 | GPIO15 |

### 开发环境

把当时用到的 SDK 和工具链版本单独列在这里，避免以后复现时混淆：

| 组件 | 版本/配置 | 说明 |
| --- | --- | --- |
| PlatformIO 平台包 | `espressif32` `3.20017.241212` | board = `esp32-s3-devkitc-1`；版本来自 `doc/03` |
| Arduino Core | 2.0.17 | 由上面的平台包提供 |
| Arduino 主固件 IDF | ESP-IDF `release/v4.4` / 4.4.7 | 与 Arduino Core 2.0.17 配套 |
| NAPT SDK 构建 | `esp32-arduino-lib-builder` `release/v4.4` | 在本地重编并替换了带 NAPT 支持的 SDK；自定义 SDK 产物未入库 |
| SDK 构建工具 | Python 3.11；`xtensa-esp32s3-elf-gcc` 8.4.0 | 来自 `doc/02`、`doc/03` 的构建记录 |
| 独立 IDF 工程 | PlatformIO `framework = espidf` | `idf/sdkconfig.esp32-s3-devkitc-1` 是 IDF 6.0.1 生成的配置快照 |
| Arduino 库 | Adafruit NeoPixel 1.15.5 | `platformio.ini` 未固定版本 |
| Go 服务 | Go 1.25.4 | `paho.mqtt.golang v1.5.1`、`yaml.v3 v3.0.1` |
| 配置文件 | `arduino/data/mqtt.json`、`arduino/src/core/app_config.h`、`server/config.yaml` | 真实凭据保持为空或占位符 |

`platformio.ini` 没有完整 pin 所有版本，复现时优先参考 `doc/02-构建流程与SDK替换.md` 和 `doc/03-SDK版本与下载地址.md`。

## 4. 怎么组织代码

### 三类入口

- `arduino/`：主组合固件。LED、触摸、DHT11、Wi-Fi、Web、MQTT 在同一个程序里运行。
- `idf/`：独立 ESP-IDF 实验工程，用 RMT 驱动 WS2812，配合 SPIFFS 和串口控制台；这是更底层的练习。
- `server/`：独立 Go 服务，通过 MQTT Broker 和设备通信，并提供 Web 控制台。

### Arduino 固件

把 Arduino 固件做成一个组合工程，入口只有 `setup()` / `loop()`，真正的组装在 `Device` 里完成。外设和协议都通过接口抽象，具体实现放在各自的目录里。

```text
main.cpp
  └── Device
        ├── led / touch / sensor
        ├── wifi / web
        ├── mqtt
        └── FreeRTOS tasks
```

在代码里用到了几类比较明确的结构：

| 结构 | 落点 | 作用 |
| --- | --- | --- |
| 接口注入 | `IConsole`、`IFileSystem`、`ILedDriver`、`IWifiDriver`、`IMqttClient` | 上层只依赖抽象，方便替换硬件实现 |
| Pimpl | `NeoPixelLedDriver`、`SpiffsFileSystem` | 把第三方库和平台头文件藏在 `.cpp` 里 |
| 状态机 | `LedState` / `LedController` | 呼吸、固定色、熄灭三种状态独立管理 |
| 事件总线 | `EventBus` | LED、Wi-Fi、MQTT、Web 之间通过队列解耦 |
| 工厂与单例 | `LedDriverFactory`、`Device` | 统一创建驱动，集中管理硬件资源 |
| 自实现协议 | `MqttClient.cpp` | 不依赖 PubSubClient，直接基于 `WiFiClient` 实现 MQTT 3.1.1 |

固件启动后会创建 6 个 FreeRTOS 任务：

| 任务 | 核心 | 周期 | 职责 |
| --- | --- | --- | --- |
| `wifiTask` | 0 | 10ms | Wi-Fi 驱动、配网轮询、状态事件 |
| `mqttTask` | 0 | 10ms | MQTT 收发、状态上报、命令处理 |
| `webTask` | 0 | 5ms | HTTP 请求处理 |
| `ledTask` | 1 | 20ms | LED 状态机、触摸采样 |
| `consoleTask` | 1 | 5ms | 串口命令 |
| `dhtTask` | 1 | 2s | DHT11 采样并缓存 |

这些任务之间通过事件总线和互斥锁协作，功能是组合运行的，不是四个独立 Demo。

### Go 服务端

`server/` 按分层方式拆开：`config` 读取 YAML，`infrastructure/mqttclient` 连接 Broker，`adapter` 负责消息转换，`application` 管理状态流，`interfaces/http` 提供 Web 页面和 API。Web 控制台入口在 `server/internal/interfaces/http/index.html`。

## 5. 编译、烧录与运行

串口默认由 PlatformIO 自动检测；需要指定时加 `--upload-port <PORT>` / `--monitor-port <PORT>`。如果 `pio` 不在 PATH，用 `~/.platformio/penv/bin/pio` 替代即可。

```bash
cd arduino

pio run
pio run -t upload
pio run -t uploadfs
pio device monitor
```

`uploadfs` 会把 `arduino/data/mqtt.json` 写进 SPIFFS。改 MQTT 配置后要重新执行这一步。串口波特率为 115200，常用命令有 `help`、`led ...`、`touch info`、`dht`、`wifi ...`、`mqtt ...`。

独立 IDF 实验工程：

```bash
cd idf
pio run
pio run -t upload
pio device monitor
```

Go 服务：

```bash
cd server
go test ./...
go run ./cmd/main.go
```

`go run ./cmd/main.go` 会启动后端服务，Web 控制台默认端口是 `18081`。

## 6. MQTT Broker 配置

设备端和服务端需要指向同一个 Broker。仓库里不放真实地址、用户名、密码或 Token。

1. 准备外部 MQTT Broker，例如 EMQX 或 Mosquitto，监听 TCP 1883。
2. 在 `arduino/data/mqtt.json` 填 `host`、`port`、`client_id` 和可选凭据，然后执行 `pio run -t uploadfs`。
3. 在 `server/config.yaml` 填相同的 `mqtt.broker_url`、`client_id` 和可选凭据。
4. Topic 约定：
   - `esp32/device/status`：设备 → Broker → Go 服务，QoS1，JSON 状态/温度上报。
   - `esp32/device/cmd`：Go 服务/工具 → Broker → 设备，QoS1，纯文本命令。
   - `esp32/device/log`：服务端预留的日志主题。

可以用 MQTT 工具直接验证：

```bash
mosquitto_sub -h <BROKER_HOST> -t 'esp32/device/status'
mosquitto_pub -h <BROKER_HOST> -t 'esp32/device/cmd' -m 'led:color:00ff00'
```

## 7. 开发过程记录

`doc/` 里是当时边做边记的内容，包括 SDK 构建与替换、版本矩阵、踩坑、刷写、配网和 FreeRTOS 多任务记录。尽量保留原始过程，因为这些记录本身也是实验的一部分。

- [doc/README.md](doc/README.md) —— 开发文档目录
- [doc/02-构建流程与SDK替换.md](doc/02-构建流程与SDK替换.md) —— NAPT SDK 构建过程
- [doc/04-踩坑记录.md](doc/04-踩坑记录.md) —— 工具链、网络和构建问题
- [doc/06-设备固件刷写流程.md](doc/06-设备固件刷写流程.md) —— 编译、烧录、SPIFFS 和串口验证

## 8. 隐私与许可证

仓库里的 Wi-Fi、MQTT 凭据和 Broker 地址都使用空值或占位符；硬编码的本机串口路径、个人目录和真实截图信息已移除。运行日志、构建产物和工具链压缩包通过 `.gitignore` 排除。

第三方组件许可证核对如下：

| 组件 | 许可证 |
| --- | --- |
| ESP-IDF | Apache-2.0 |
| Arduino-ESP32 core 2.0.17 | LGPL-2.1 |
| Adafruit NeoPixel 1.15.5 | LGPL-3.0 |
| paho.mqtt.golang v1.5.1 | EPL-2.0 / EDL-1.0 |
| yaml.v3 v3.0.1 | MIT / Apache |
| `idf/src/led_strip_encoder.*` | Apache-2.0 |

本仓库自身代码采用 MIT 许可证，详见 [LICENSE](LICENSE)；第三方依赖仍按各自许可证执行。硬件模组、DHT11、WS2812 和 CH9102 是外购器件，仓库不包含其硬件设计文件或芯片固件。

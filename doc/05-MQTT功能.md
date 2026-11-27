# 05 · MQTT 功能说明

设备（ESP32-S3）内置一个**自包含的 MQTT 3.1.1 客户端**（零外部依赖，不依赖 PubSubClient），通过 EMQX broker 实现**状态上报 + 命令下发**双向通信。

## 1. 总体结构

```
┌────────────┐   publish(10s)    ┌──────────────┐   subscribe   ┌─────────────┐
│  ESP32-S3  │ ── status 上报 ──▶ │ MQTT Broker  │ ◀── 订阅 status │  你的 Server  │
│  (设备端)   │ ◀── cmd 命令下发 ── │ <BROKER_HOST> │ ── publish ──▶ │  (Go / 其他) │
└────────────┘   subscribe cmd    │      :1883   │              └─────────────┘
                                 └──────────────┘
```

- broker 地址取自 `server/config.yaml` 里的 `mqtt.broker_url`（`tcp://<BROKER_IP>:1883`）。
- 设备端代码：`arduino/src/mqtt/`
- 服务端配置：`server/config.yaml`

## 2. 设备端文件清单

| 文件 | 作用 |
| --- | --- |
| `src/mqtt/IMqttClient.h` | MQTT 客户端抽象接口 + `MqttConfig` 结构体 |
| `src/mqtt/MqttClient.h/.cpp` | MQTT 3.1.1 协议实现（基于 `WiFiClient`，支持 QoS0/1、keepalive） |
| `src/mqtt/MqttController.h/.cpp` | 业务层：自动连接/重连、周期上报、命令处理、SPIFFS 配置加载 |
| `src/core/app_config.h` | MQTT 默认配置宏 |
| `data/mqtt.json` | SPIFFS 配置文件（可覆盖默认值，烧录用 `pio run -t uploadfs`） |

## 3. 配置

优先级：**SPIFFS `/mqtt.json`（若有） > `app_config.h` 默认值**。

`app_config.h` 默认值（与 server/config.yaml 保持一致）：

```c
#define APP_MQTT_ENABLED 1
#define APP_MQTT_HOST "<BROKER_IP>"
#define APP_MQTT_PORT 1883
#define APP_MQTT_CLIENT_ID "esp32-s3-device"
#define APP_MQTT_USERNAME ""
#define APP_MQTT_PASSWORD ""
#define APP_MQTT_KEEPALIVE_S 60
#define APP_MQTT_RECONNECT_MS 5000
#define APP_MQTT_STATUS_INTERVAL_MS 10000
#define APP_MQTT_TOPIC_STATUS "esp32/device/status"
#define APP_MQTT_TOPIC_CMD "esp32/device/cmd"
```

`data/mqtt.json`（key=value，改配置后重新 `pio run -t uploadfs`）：

```
host=<BROKER_IP>
port=1883
client_id=esp32-s3-device
username=
password=
keepalive=60
clean_session=1
status_topic=esp32/device/status
cmd_topic=esp32/device/cmd
```

## 4. Topic 约定

| Topic | 方向 | 内容 |
| --- | --- | --- |
| `esp32/device/status` | 设备 → 云端 | 设备周期状态（JSON，QoS1） |
| `esp32/device/cmd` | 云端 → 设备 | 控制命令（QoS1） |

**status 上报示例**（每 10s 一次；LED 变化时也会即时上报）：

```json
{"wifi":"connected","ssid":"<WIFI_SSID>","ip":"<DEVICE_IP>","rssi":-56,"uptime":110,"heap":281384,"led_mode":"solid","led_color":"ff0000","led_bright":100,"led_speed":1}
```

字段：`wifi`（connected/down）、`ssid`、`ip`、`rssi`（dBm）、`uptime`（秒）、`heap`（剩余堆字节）、`led_mode`（breath/solid/off）、`led_color`（RRGGBB）、`led_bright`（0-100）、`led_speed`（1-10）。

> LED 状态变化（MQTT 下发 / 网页 / 触摸 / 串口命令）都会触发一次即时上报，不只是周期心跳。

## 5. 命令格式（发布到 `esp32/device/cmd`）

| 命令 | 示例 | 效果 |
| --- | --- | --- |
| `led:on` | `led:on` | 打开 LED |
| `led:off` | `led:off` | 关闭 LED |
| `led:color:RRGGBB` | `led:color:00ff00` | 设置颜色（十六进制） |
| `led:bright:0-100` | `led:bright:50` | 设置亮度 |
| `led:breath:on/off` | `led:breath:on` | 呼吸灯开关 |
| `led:speed:1-10` | `led:speed:5` | 呼吸速度 |
| `wifi:status` | `wifi:status` | 立即触发一次状态上报 |
| `ping` | `ping` | 回 `{"pong":1}` 到 status topic |
| `restart` | `restart` | 重启设备 |

## 6. 控制台命令

设备串口控制台（115200）：

```
mqtt status                                  # 查看连接状态 / broker
mqtt connect | disconnect                    # 手动连接 / 断开
mqtt pub <topic> <payload>                   # 手动发布
mqtt sub <topic>                             # 手动订阅
```

## 7. Server 端如何发命令 / 收状态

**方法 A：mosquitto_pub/sub（命令行）**
```bash
# 订阅设备状态
mosquitto_sub -h <BROKER_IP> -p 1883 -t 'esp32/device/status'
# 下发命令
mosquitto_pub -h <BROKER_IP> -p 1883 -t 'esp32/device/cmd' -m 'led:color:00ff00'
```

**方法 B：Go（与 server/ 一致的 paho.mqtt.golang）**
```go
import mqtt "github.com/eclipse/paho.mqtt.golang"

opts := mqtt.NewClientOptions().AddBroker("tcp://<BROKER_IP>:1883").
    SetClientID("esp32-server-go-server")
c := mqtt.NewClient(opts)
c.Connect().Wait()

c.Subscribe("esp32/device/status", 1, func(_ mqtt.Client, m mqtt.Message) {
    log.Println("status:", string(m.Payload()))
})
c.Publish("esp32/device/cmd", 1, false, "led:color:00ff00")
```

**方法 C：EMQX Dashboard**（`http://<BROKER_IP>:18083`）→ 进入"消息发布"，填 topic `esp32/device/cmd` 和 payload。

## 8. 实测验证记录（本会话）

| 项目 | 结果 |
| --- | --- |
| SPIFFS 配置读取 | `MQTT config loaded from /mqtt.json` |
| WiFi 连接 | `WiFi connected: <WIFI_SSID> (IP <DEVICE_IP>)` |
| MQTT 连接 | `MQTT connected to <BROKER_IP>:1883` |
| 状态上报 | Mac 订阅收到 10s 一次的 JSON 遥测 |
| 命令下发 | Mac 发布 `led:on` / `led:color:00ff00` / `led:bright:80`，设备日志 `MQTT cmd [esp32/device/cmd] ...` |
| ping/pong | 设备回 `{"pong":1}` |
| NAPT | 启动日志 `[napt] enabled on AP` |

## 9. 常见问题

1. **改 broker 地址**：改 `data/mqtt.json` 后 `pio run -t uploadfs`；或改 `app_config.h` 后重新编译。
2. **设备没连上**：确认 WiFi 已连、`<BROKER_IP>:1883` 可达；串口 `mqtt status` 看状态。
3. **重启后配置丢失**：`data/mqtt.json` 必须 `pio run -t uploadfs` 烧进 SPIFFS，仅编译固件不会带配置。
4. **与旧固件对比**：本次固件新增 `MQTT cfg: ...` 启动日志，可用于判断跑的是否新固件。

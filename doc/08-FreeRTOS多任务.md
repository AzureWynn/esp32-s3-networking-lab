# 08 · FreeRTOS 多任务架构

设备端从单线程 `loop()` 升级为真正的 FreeRTOS 多任务：每个子系统独立成任务，事件通过线程安全的事件总线传递，共享资源全部加锁。

## 1. 任务划分

| 任务 | 核心 | 优先级 | 栈 | 职责 | 周期 |
|------|------|--------|-----|------|------|
| `ledTask` | 1 | 2 | 4KB | LED 状态机刷新、触摸采样、消费 LedEvent | 20ms |
| `wifiTask` | 0 | 1 | 4KB | WiFi 驱动 tick、配网轮询、发布 WifiEvent | 10ms |
| `mqttTask` | 0 | 1 | 8KB | MQTT 收发（含阻塞读）、消费 Led/Wifi 事件、心跳与 LED 即时上报 | 10ms |
| `webTask` | 0 | 1 | 8KB | `server_.handleClient()`（含阻塞扫描）、消费 WifiEvent | 5ms |
| `consoleTask` | 1 | 1 | 8KB | 串口读 + 命令分发 | 5ms |

启动代码在 `Device::begin()`（`src/app/Device.cpp`），用 `xTaskCreatePinnedToCore` 创建，`loop()` 只剩 `vTaskDelay`。

## 2. 事件总线（EventBus → FreeRTOS 队列）

- 每个订阅者拥有**独立队列**，`publish` 只做非阻塞入队（可跨任务调用，队列满丢弃）。
- 订阅者所在任务用 `receiveLed/receiveWifi` 轮询自己的队列并调用处理函数。
- 订阅者：`ledCtrl_`（ledTask）、`mqttCtrl_`（mqttTask）、`web_`（webTask）。`wifiCtrl_` 不再订阅，由 wifiTask 产生事件时直接调用。
- 好处：webTask 下发 LED 命令时只入队，MQTT 上报由 mqttTask 在自己的上下文完成，不再有跨任务 MQTT I/O。

## 3. 共享资源保护（锁）

| 资源 | 锁 | 说明 |
|------|-----|------|
| EventBus 订阅表/广播 | `xSemaphoreCreateMutex` | publish 非阻塞入队，锁仅保护迭代 |
| `SerialConsole` 输出 | `std::recursive_mutex` | 行级原子，避免多任务日志乱行 |
| `SpiffsFileSystem` | `std::recursive_mutex` | SPIFFS 非线程安全，全接口加锁 |
| `MqttController`（client 访问） | `std::recursive_mutex` | 只有 mqttTask 跑 tick，串口/网页的下发走同一把锁 |
| `WifiProvision` 状态 | `std::recursive_mutex` | webTask/consoleTask/wifiTask 都访问 |
| `LedController` 状态 | `std::recursive_mutex`（mutable） | ledTask 写、mqttTask 读 |
| `EspWifiDriver` 变更方法 | `std::recursive_mutex` | 遵守 ESP-IDF 单任务访问 WiFi API 的建议；扫描结果先缓存再解锁 |

> 锁顺序固定（provision → fs → wifi；无反向依赖），避免死锁。状态类只读 getter（wifi 的 state/ssid/ip）为无锁尽力读取。

## 4. 网络扫描收敛到驱动

`WiFi.scanNetworks()`（阻塞 1~3s）原本散落在网页与串口命令里。现在收敛到 `IWifiDriver`：
`scanBegin()`（加锁+扫描+缓存结果）→ `scanSsid/scanRssi/scanOpen`（读缓存）→ `scanEnd()`。
网页 `GET /api/wifi/scan` 与串口 `wifi scan` 都走这条路，阻塞只影响调用方自己的任务。

## 5. 关键文件改动

| 文件 | 改动 |
|------|------|
| `src/core/EventBus.h/.cpp` | 改为队列式线程安全总线 |
| `src/app/Device.h/.cpp` | 5 个任务入口 + 空 loop() |
| `src/wifi/IWifiDriver.h`、`EspWifiDriver.*` | 加锁 + 扫描接口 |
| `src/mqtt/MqttController.*` | 互斥锁 |
| `src/wifi/WifiProvision.*`、`src/led/LedController.*` | 互斥锁 |
| `src/console/Console.*`、`src/fs/SpiffsFileSystem.*` | 互斥锁 |

## 6. 注意事项

- **看门狗**：任务都定期 `vTaskDelay`；loopTask 也 sleep，不会触发 TWDT。
- **栈大小**：以 `uxTaskGetStackHighWaterMark` 为准微调；MQTT 大 JSON 给足 8KB。
- **priority**：核心 0 上都是低优先级，避免饿死 WiFi/网络栈；LED 在核心 1 高优先级保证呼吸流畅。
- **跨任务共享的裸变量**（如 wifi 驱动 state）为 4 字节对齐原子读写，未加锁，只用于状态展示，可容忍瞬时旧值。

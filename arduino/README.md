# ESP32-S3 Arduino 版固件文档

基于设计模式重构的 ESP32-S3 (N16R8) 固件，提供呼吸彩虹灯控制 + 串口命令终端。

---

## 1. 硬件环境

| 项目 | 说明 |
|------|------|
| 芯片 | ESP32-S3 N16R8（rev v0.2，双核 240MHz） |
| Flash | 16 MB |
| PSRAM | 8 MB（OPI，`qio_opi` 模式） |
| USB 桥 | WCH CH9102（UART0: GPIO43/44），设备节点 `/dev/cu.usbmodem5C930477811` |
| LED | WS2812 (NeoPixel, GRB 顺序)，接 GPIO48，常亮红灯为电源指示 |
| 控制台 | 必须走 UART0（GPIO43/44），不可用 USB-Serial-JTAG（GPIO19/20 未接线） |

---

## 2. 代码结构

```
arduino/
├── platformio.ini                 # 工程配置（16MB flash / qio_opi / PSRAM 宏）
└── src/
    ├── main.cpp                   # 入口：setup/loop 只驱动 Device 单例
    ├── app/
    │   └── Device.h / Device.cpp  # 单例 + 组合根（组装所有依赖）
    ├── core/                      # 抽象/领域层（纯接口，零硬件依赖）
    │   ├── IConsole.h             # 控制台抽象接口
    │   ├── IFileSystem.h          # 文件系统抽象接口
    │   ├── EventBus.h / .cpp      # 事件总线（单例 + 观察者）
    │   ├── ConsoleUtil.h          # consolePrintf 辅助
    │   └── app_config.h           # 全局配置常量
    ├── console/                   # 表现层
    │   ├── Console.h / .cpp       # SerialConsole：IConsole 的 Serial 实现
    │   ├── Command.h              # 命令结构 + AppContext（依赖上下文）
    │   ├── Commands.h / .cpp      # 命令表与各命令处理器
    │   └── CommandRegistry.h/.cpp # 命令分发（按名查表）
    ├── fs/
    │   └── SpiffsFileSystem.h/.cpp # Pimpl 实现的 SPIFFS 文件系统
    ├── led/
    │   ├── ILedDriver.h           # LED 驱动抽象接口
    │   ├── NeoPixelLedDriver.h/.cpp # Pimpl 实现的 NeoPixel 驱动
    │   ├── LedState.h / .cpp      # 状态机：Breath / Solid / Off 状态
    │   ├── LedController.h / .cpp # 状态机上下文 + 观察者订阅者
    │   └── LedDriverFactory.h/.cpp # 工厂：创建 LED 驱动
    ├── touch/
    │   ├── ITouchDriver.h         # 触摸驱动抽象接口
    │   └── CapTouchDriver.h/.cpp  # 电容触摸实现（校准/去抖/边沿检测）
    └── system/
        └── SystemInfo.h / .cpp    # 系统信息服务（芯片/内存/运行时间）
```

### 分层架构

```
┌─────────────────────────────────────────────────┐
│ 表现层 (console/)  命令解析、串口 IO、命令分发     │
│         │ 调用服务 / 发布事件                       │
│ ┌──────────────────────────────────────────────┐ │
│ │ 应用层 (app/ + led/LedController) 业务编排     │ │
│ │         │ 依赖抽象接口                          │ │
│ │ ┌──────────────────────────────────────────┐ │ │
│ │ │ 领域/抽象层 (core/) 纯接口 + 事件总线       │ │ │
│ │ │         │ 由基础设施实现                    │ │ │
│ │ │ ┌──────────────────────────────────────┐ │ │ │
│ │ │ │ 基础设施 (fs/, led/, system/) 具体实现 │ │ │ │
│ │ │ └──────────────────────────────────────┘ │ │ │
│ │ └──────────────────────────────────────────┘ │ │
│ └──────────────────────────────────────────────┘ │
└─────────────────────────────────────────────────┘
依赖方向自上而下，上层只依赖接口，不依赖具体实现，可替换、可测试。
```

---

## 3. 设计模式

### 3.1 接口注入（依赖抽象，运行时多态）

纯虚基类定义契约，具体实现可替换。

```cpp
// core/IConsole.h
class IConsole {
public:
    virtual void print(const char* s) = 0;
    virtual void println(const char* s) = 0;
    virtual bool available() = 0;
    virtual int read() = 0;
    ...
};
```

- 落点：`IConsole`（Serial 实现 `SerialConsole`）、`IFileSystem`（SPIFFS 实现 `SpiffsFileSystem`）、`ILedDriver`（NeoPixel 实现 `NeoPixelLedDriver`）
- 效果：换硬件（如换成 I2C 屏幕、SD 卡文件系统、其他 LED 芯片）只需新增一个实现类，上层零改动

### 3.2 构造函数注入（DI 的基础形式）

依赖通过构造函数传入，而不是在内部 `new`。

```cpp
// led/LedController.h
class LedController : public IEventObserver {
public:
    LedController(ILedDriver* driver, IConsole* console);  // 依赖注入
    ...
};

// app/Device.cpp —— 组合根统一组装
Device::Device()
    : ctx_(console_, fs_),
      cmds_(ctx_),
      led_(LedDriverFactory::create(LED_DRIVER_NEO_PIXEL, APP_LED_PIN)),
      ledCtrl_(led_.get(), &console_)
{
}
```

- 落点：`LedController(ILedDriver*, IConsole*)`、`CommandRegistry(AppContext&)`、`Device` 初始化列表
- 效果：职责清晰、易单测（可注入 mock 实现）

### 3.3 Pimpl 惯用法（隐藏实现细节）

头文件只留一个不透明指针，把真实实现（含第三方库）藏进 `.cpp`，降低模块耦合、加速编译。

```cpp
// led/NeoPixelLedDriver.h —— 不暴露 Adafruit_NeoPixel
class NeoPixelLedDriver : public ILedDriver {
    ...
private:
    struct Impl;      // 前置声明，具体定义在 .cpp
    Impl* p_;
};

// led/NeoPixelLedDriver.cpp —— 实现隐藏在这里
struct NeoPixelLedDriver::Impl {
    Adafruit_NeoPixel strip;
    Impl(uint16_t n, uint8_t pin) : strip(n, pin, NEO_GRB + NEO_KHZ800) {}
};
```

- 落点：`NeoPixelLedDriver`（隐藏 Adafruit_NeoPixel 库）、`SpiffsFileSystem`（隐藏 SPIFFS.h / File 类型）
- 效果：其他模块根本看不到 `Adafruit_NeoPixel`/`SPIFFS.h` 的 include，完全隔离

### 3.4 状态机模式（嵌入式核心）

LED 的三种行为各是一个状态类，`LedController` 作为状态机上下文按事件切换。

```
          ┌──────────┐  Color / BreathOff
          │  Solid   │◄──────────────┐
          └──────────┘               │
        BreathOn ▲    │               │
                 │    │ Off           │
                 │    ▼               │
          ┌──────────┐  On(恢复)      │
          │  Breath  │                │
          └──────────┘                │
                │  Off                │
                ▼                     │
          ┌──────────┐  BreathOn ◄────┘
          │   Off    │
          └──────────┘
```

```cpp
// led/LedState.h —— 状态抽象
class LedState {
public:
    virtual const char* name() const = 0;
    virtual void update(LedContext& ctx) = 0;   // 每 20ms 由控制器驱动
};

// 三个具体状态：BreathState（呼吸彩虹） / SolidState（固定色）/ OffState（熄灭）
```

- 落点：`LedState.h/.cpp` + `LedController`（`setState()` 负责状态迁移，`lastActive_` 记录关灯前的状态用于 `on` 恢复）
- 效果：新增 LED 特效（如跑马灯、闪烁）只需加一个状态类，不动控制器

### 3.5 观察者模式（事件驱动）

命令层与 LED 子系统完全解耦：命令只发布事件，订阅者负责处理。

```cpp
// core/EventBus.h —— 事件总线（也是单例）
class EventBus {
public:
    static EventBus& instance();
    void subscribe(IEventObserver* o);
    void publish(const LedEvent& e);
};

// console/Commands.cpp —— 命令只发事件，不碰 LED
cmdLed:  e.sub = LedEvent::Color; ctx.bus.publish(e);

// led/LedController.cpp —— 订阅者收到事件后动作
LedController::LedController(...) { EventBus::instance().subscribe(this); }
void LedController::onLedEvent(const LedEvent& e) { switch (e.sub) { ... } }
```

- 落点：`EventBus`（发布/订阅）+ `LedEvent`（事件类型与参数）+ `LedController`（订阅者）
- 效果：以后增加第二个订阅者（如把 LED 状态上报到 MQTT）不改命令层

### 3.6 单例模式（硬件资源管理）

全局唯一的资源管理器，通过静态局部变量保证线程安全构造。

```cpp
// app/Device.h —— 单例组合根
class Device {
public:
    static Device& instance();
    void begin();
    void loop();
private:
    Device();   // 私有构造，禁止外部创建
};

// app/Device.cpp
Device& Device::instance()
{
    static Device dev;   // 首次调用时构造一次
    return dev;
}
```

- 落点：`Device`（持有全部依赖）、`EventBus`（全局事件中枢）
- 效果：硬件资源只有一份，全局访问统一入口

### 3.7 工厂模式（硬件抽象）

通过工厂按类型创建驱动，上层不关心具体类。

```cpp
// led/LedDriverFactory.h/.cpp
enum LedDriverType { LED_DRIVER_NEO_PIXEL };

ILedDriver* LedDriverFactory::create(LedDriverType type, uint8_t pin)
{
    switch (type) {
    case LED_DRIVER_NEO_PIXEL:
        return new NeoPixelLedDriver(APP_LED_PIXELS, pin);
    }
    return NULL;
}
```

- 落点：`LedDriverFactory`，`Device` 只跟 `ILedDriver*` 打交道
- 效果：换 LED 硬件（如换成 AW9523 恒流驱动）只需给工厂加一个 case

---

## 4. 已实现功能

### 4.1 命令终端（UART0 @ 115200，回车执行）

| 命令 | 说明 |
|------|------|
| `help` | 显示所有命令 |
| `ls` | 列出 SPIFFS 文件 |
| `cat <file>` | 打印文件内容 |
| `write <f> <text>` | 写文件（路径可不带 `/`，自动补全） |
| `rm <file>` | 删除文件 |
| `df` | 显示 SPIFFS 使用率 |
| `info` | 芯片 / Flash / PSRAM / MAC / CPU 频率 |
| `uptime` | 开机运行时长 |
| `mem` | 堆内存详情（含 PSRAM） |
| `free` | 空闲堆内存 |
| `led` | 查询 LED 状态（on/mode/bright/speed） |
| `led on\|off` | 开 / 关灯（off 记住原模式，on 恢复） |
| `led breath on\|off` | 呼吸模式 开/关（默认呼吸彩虹） |
| `led color RRGGBB` | 固定颜色（如 `led color 00ff00`），自动切到固定模式 |
| `led bright 0-100` | 亮度 |
| `led speed 1-10` | 呼吸 / 颜色循环速度 |
| `gpio read <pin>` | 读 GPIO（内部上拉） |
| `gpio write <pin> <0\|1>` | 写 GPIO |
| `echo <text>` | 回显文本 |
| `cls` | 清屏（ANSI 转义） |
| `restart` | 软复位 |
| `touch` | 实时采样触摸值 1 秒（手指放上去看 `[TOUCHED]`） |
| `touch info` | 显示基线 / 阈值 / 当前值 / 状态 |
| `touch cal` | 重新校准基线 |

### 4.2 呼吸彩虹灯（GPIO48 WS2812）

- 默认开机呼吸彩虹：色相按 `speed` 缓慢循环，亮度正弦呼吸，周期约 0.8s（`APP_BREATH_FACTOR = 0.15f`）
- 更新节拍 20ms（`APP_LED_UPDATE_MS`）
- 状态机三态：呼吸 / 固定色 / 熄灭，通过事件总线切换

### 4.3 电容触摸唤醒（GPIO4 = TOUCH4，无需外部模块）

ESP32-S3 自带电容触摸控制器（Touch Sensor），手指直接碰 GPIO4 排针即可触发：

- 触摸 → 单色固定（7 色轮切：红/绿/蓝/青/紫/黄/白）
- 再触摸 → 恢复呼吸彩虹
- 再触摸 → 下一个单色固定，依次循环

实现要点：
- `touchSetCycles(0x1000, 0x1000)` 设置充放电周期（S3 默认周期会让 `touchRead` 返回 0）
- 开机自动校准基线（32 次采样取平均，实测约 6100）
- 阈值 = 基线 × 60%（`APP_TOUCH_THRESHOLD_PCT`），低于阈值判定为触摸
- 50ms 去抖 + 边沿检测：按住不放只触发一次，松手后再次触摸才触发下一次
- 触摸经 `EventBus::publish(LedEvent::Touch)` 通知 `LedController::cycle()` 切换状态机

换引脚（如 GPIO12 = TOUCH12）只需改 `core/app_config.h`：

```c
#define APP_TOUCH_PIN           4     // TOUCH4；GPIO12 也是触摸脚
#define APP_TOUCH_THRESHOLD_PCT 60    // 阈值 = 基线 x 60%
```

### 4.4 其它

- SPIFFS 文件系统（4MB 分区，开机自动格式化挂载）
- 8MB PSRAM 已启用（`mem` 可看到 PSRAM 堆 8386 KB）

---

## 5. 编译与烧录

工具链：PlatformIO（`~/.platformio/penv/bin/pio`），无需安装 ESP-IDF。

```bash
cd ~/work/web3/esp32-test/arduino

# 编译
~/.platformio/penv/bin/pio run

# 编译并烧录（自动通过 CH9102 串口下载）
~/.platformio/penv/bin/pio run -t upload

# 清空编译缓存（改了 board/flash 配置后需要）
~/.platformio/penv/bin/pio run -t clean
```

串口监视（无 TTY 环境建议用 pyserial，避免 `screen` 占用上传端口）：

```bash
# 方法一：platformio monitor（需 TTY）
~/.platformio/penv/bin/pio device monitor

# 方法二：pyserial 交互（推荐）
~/.platformio/penv/bin/python -c "
import serial, time
s = serial.Serial('/dev/cu.usbmodem5C930477811', 115200, timeout=0.3)
time.sleep(1.0)
s.reset_input_buffer()
s.write(b'help\r')
time.sleep(1)
print(s.read(s.in_waiting or 8192).decode('utf-8', errors='replace'))
s.close()
"
```

> 注意：Python 打开端口时默认断言 DTR/RTS，会触发 CH9102 自动复位导致板子进下载模式而无响应。遇到无输出时先重置（`setDTR(False); setRTS(True); time.sleep(0.1); setRTS(False)`）再读取启动横幅。

---

## 6. platformio.ini 关键配置

```ini
[env:esp32-s3-devkitc-1]
platform = espressif32
board = esp32-s3-devkitc-1
framework = arduino

# 16MB Flash（板子默认 8MB，必须覆盖）
board_build.flash_size = 16MB
board_upload.flash_size = 16MB
board_build.partitions = default_16MB.csv

# Flash/PSRAM 模式：外置 OPI PSRAM 必须 qio_opi
board_build.arduino.memory_type = qio_opi

# 关键！启用 PSRAM 需要该宏（board 定义默认是 No PSRAM 变体）
build_flags =
    -DBOARD_HAS_PSRAM
```

---

## 7. 注意事项

1. **PSRAM**：`qio_opi` 只设置模式，真正启用靠 `-DBOARD_HAS_PSRAM` 宏触发 Arduino 内核的 `psramInit()`，二者缺一不可。
2. **控制台**：必须 UART0（GPIO43/44），不要配置 USB-Serial-JTAG。
3. **端口占用**：`screen` 会话会占住 `/dev/cu.usbmodem5C930477811`，烧录前先 `lsof | grep cu.usbmodem` 并 kill。
4. **printf 格式**：Xtensa 工具链下 `uint32_t` 是 `long unsigned int`，`%u` 前必须 `(unsigned int)` 强转。
5. **串口无输出排查**：多为 DTR/RTS 触发复位，按第 5 节「注意」重置即可。
6. **LED 接线**：GPIO48 WS2812 是 GRB 顺序，常亮红灯是电源指示灯，不是 RGB。

#pragma once
#include <memory>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "../core/IConsole.h"
#include "../core/IFileSystem.h"
#include "../core/EventBus.h"
#include "../console/Console.h"
#include "../console/Command.h"
#include "../console/CommandRegistry.h"
#include "../fs/SpiffsFileSystem.h"
#include "../led/ILedDriver.h"
#include "../led/LedController.h"
#include "../touch/ITouchDriver.h"
#include "../wifi/IWifiDriver.h"
#include "../wifi/WifiController.h"
#include "../wifi/WifiProvision.h"
#include "../sensor/Dht11Sensor.h"
#include "../mqtt/IMqttClient.h"
#include "../mqtt/MqttClient.h"
#include "../mqtt/MqttController.h"
#include "../web/WebServerController.h"

class Device {
public:
    static Device& instance();
    void begin();
    void loop();
private:
    Device();
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;
    void processChar(char c);

    // FreeRTOS 任务入口（static 成员可访问私有成员）
    static void ledTaskFn(void* arg);
    static void wifiTaskFn(void* arg);
    static void mqttTaskFn(void* arg);
    static void webTaskFn(void* arg);
    static void consoleTaskFn(void* arg);
    static void dhtTaskFn(void* arg);

    SerialConsole console_;
    SpiffsFileSystem fs_;
    std::unique_ptr<ITouchDriver> touch_;
    std::unique_ptr<IWifiDriver> wifi_;
    WifiProvision provision_;
    std::unique_ptr<IMqttClient> mqtt_;
    MqttController mqttCtrl_;
    AppContext ctx_;
    CommandRegistry cmds_;
    std::unique_ptr<ILedDriver> led_;
    LedController ledCtrl_;
    WifiController wifiCtrl_;
    Dht11Sensor dht_;
    WebServerController web_;
    bool fsReady_;
    WifiState wifiPrevState_;
    char cmdBuf_[512];
    size_t cmdLen_;
    char lastNewline_;
};

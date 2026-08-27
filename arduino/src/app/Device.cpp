#include "Device.h"
#include <Arduino.h>
#include "../core/app_config.h"
#include "../core/ConsoleUtil.h"
#include "../led/LedDriverFactory.h"
#include "../touch/CapTouchDriver.h"
#include "../wifi/EspWifiDriver.h"

Device& Device::instance()
{
    static Device dev;
    return dev;
}

Device::Device()
    : touch_(new CapTouchDriver(APP_TOUCH_PIN, APP_TOUCH_THRESHOLD_PCT)),
      wifi_(new EspWifiDriver()),
      provision_(wifi_.get(), &fs_, &console_),
      mqtt_(new MqttClient()),
      mqttCtrl_(mqtt_.get(), wifi_.get(), &fs_, &console_),
      ctx_(console_, fs_, touch_.get(), wifi_.get(), mqtt_.get(), &mqttCtrl_, &provision_, &dht_),
      cmds_(ctx_),
      led_(LedDriverFactory::create(LED_DRIVER_NEO_PIXEL, APP_LED_PIN)),
      ledCtrl_(led_.get(), &console_),
      wifiCtrl_(wifi_.get(), &console_),
      dht_(APP_DHT_PIN),
      web_(&console_, wifi_.get(), &provision_),
      fsReady_(false),
      wifiPrevState_(WifiDisabled),
      cmdLen_(0),
      lastNewline_(0)
{
}

void Device::begin()
{
    console_.begin();

    fsReady_ = fs_.begin();
    if (fsReady_) {
        consolePrintf(console_, "SPIFFS mounted: %u bytes total\n", (unsigned int)fs_.totalBytes());
    } else {
        console_.println("SPIFFS mount failed");
    }

    ledCtrl_.init();
    mqttCtrl_.setLedState(&ledCtrl_);
    mqttCtrl_.setSensor(&dht_);
    dht_.begin();
    touch_->begin();
    wifi_->begin();

    // 配网：优先用已保存配置；无配置则回退到内置默认，都不存在时进入 AP 配网模式
    provision_.begin();
    if (provision_.hasConfig()) {
        delay(APP_WIFI_START_DELAY_MS);
        provision_.tryConnectStored();
    } else if (APP_WIFI_SSID[0] != '\0') {
        delay(APP_WIFI_START_DELAY_MS);
        provision_.saveAndConnect(APP_WIFI_SSID, APP_WIFI_PASS);
    } else {
        console_.println("No WiFi config, enter AP provisioning at http://192.168.4.1");
    }

    EventBus::instance().subscribe(&mqttCtrl_);
    mqttCtrl_.begin();

    web_.begin();

    // 启动 FreeRTOS 任务：LED/触摸(核心1,高优先级) + WiFi/配网/网络栈(核心0)
    xTaskCreatePinnedToCore(wifiTaskFn, "wifi", 4096, this, 1, NULL, 0);
    xTaskCreatePinnedToCore(mqttTaskFn, "mqtt", 8192, this, 1, NULL, 0);
    xTaskCreatePinnedToCore(webTaskFn, "web", 8192, this, 1, NULL, 0);
    xTaskCreatePinnedToCore(ledTaskFn, "led", 4096, this, 2, NULL, 1);
    xTaskCreatePinnedToCore(consoleTaskFn, "console", 8192, this, 1, NULL, 1);
    xTaskCreatePinnedToCore(dhtTaskFn, "dht", 4096, this, 1, NULL, 1);

    console_.println();
    console_.println("ESP32-S3 Arduino console ready (FreeRTOS). Type 'help'.");
    console_.println();
    console_.print(APP_PROMPT);
}

void Device::loop()
{
    vTaskDelay(pdMS_TO_TICKS(10));
}

void Device::ledTaskFn(void* arg)
{
    Device* d = (Device*)arg;
    EventBus& bus = EventBus::instance();
    for (;;) {
        LedEvent e;
        while (bus.receiveLed(&d->ledCtrl_, e, 0)) {
            d->ledCtrl_.onLedEvent(e);
        }
        if (d->touch_->tick()) {
            d->console_.print("\r");
            LedEvent te;
            te.sub = LedEvent::Touch;
            te.value = 0;
            bus.publish(te);
            d->console_.print(APP_PROMPT);
        }
        d->ledCtrl_.update();
        vTaskDelay(pdMS_TO_TICKS(APP_LED_UPDATE_MS));
    }
}

void Device::wifiTaskFn(void* arg)
{
    Device* d = (Device*)arg;
    EventBus& bus = EventBus::instance();
    WifiState prev = WifiDisabled;
    for (;;) {
        d->wifi_->tick();
        d->provision_.tick();
        WifiState ws = d->wifi_->state();
        if (ws != prev) {
            prev = ws;
            WifiEvent we;
            switch (ws) {
            case WifiConnecting: we.type = WifiEvent::Connecting; break;
            case WifiConnected:  we.type = WifiEvent::Connected; break;
            default:             we.type = WifiEvent::Disconnected; break;
            }
            bus.publish(we);
            d->wifiCtrl_.onWifiEvent(we);
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

void Device::mqttTaskFn(void* arg)
{
    Device* d = (Device*)arg;
    EventBus& bus = EventBus::instance();
    for (;;) {
        LedEvent le;
        if (bus.receiveLed(&d->mqttCtrl_, le, 0)) {
            d->mqttCtrl_.onLedEvent(le);
        }
        WifiEvent we;
        if (bus.receiveWifi(&d->mqttCtrl_, we, 0)) {
            d->mqttCtrl_.onWifiEvent(we);
        }
        d->mqttCtrl_.tick();
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

void Device::webTaskFn(void* arg)
{
    Device* d = (Device*)arg;
    EventBus& bus = EventBus::instance();
    for (;;) {
        WifiEvent we;
        if (bus.receiveWifi(&d->web_, we, 0)) {
            d->web_.onWifiEvent(we);
        }
        d->web_.tick();
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

void Device::consoleTaskFn(void* arg)
{
    Device* d = (Device*)arg;
    for (;;) {
        while (d->console_.available()) {
            d->processChar((char)d->console_.read());
        }
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

void Device::dhtTaskFn(void* arg)
{
    Device* d = (Device*)arg;
    vTaskDelay(pdMS_TO_TICKS(2000)); // DHT11 上电稳定
    for (;;) {
        DhtReading r;
        // 结果缓存进 Dht11Sensor，mqttTask 检测到变化后自动上报
        d->dht_.read(r);
        vTaskDelay(pdMS_TO_TICKS(APP_DHT_INTERVAL_MS));
    }
}
void Device::processChar(char c)
{
    if (c == '\n' || c == '\r') {
        if ((c == '\n' && lastNewline_ == '\r') || (c == '\r' && lastNewline_ == '\n')) {
            lastNewline_ = c;
            return;
        }
        lastNewline_ = c;
        if (cmdLen_ > 0) {
            cmdBuf_[cmdLen_] = '\0';
            console_.println();
            cmds_.run(cmdBuf_);
            cmdLen_ = 0;
        } else {
            console_.println();
        }
        console_.print(APP_PROMPT);
        return;
    }
    lastNewline_ = 0;

    if (c == '\b' || c == 0x7f) {
        if (cmdLen_ > 0) {
            cmdLen_--;
            console_.print("\b \b");
        }
    } else if (c >= ' ' && c <= '~' && cmdLen_ < sizeof(cmdBuf_) - 1) {
        cmdBuf_[cmdLen_++] = c;
        console_.printChar(c);
    }
}

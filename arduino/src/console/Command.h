#pragma once
#include "../core/IConsole.h"
#include "../core/IFileSystem.h"
#include "../core/EventBus.h"
#include "../touch/ITouchDriver.h"
#include "../wifi/IWifiDriver.h"
#include "../mqtt/IMqttClient.h"

class MqttController;
class WifiProvision;
class IDhtSensor;

struct AppContext {
    IConsole& console;
    IFileSystem& fs;
    EventBus& bus;
    ITouchDriver* touch;
    IWifiDriver* wifi;
    IMqttClient* mqtt;
    MqttController* mqttCtrl;
    WifiProvision* provision;
    IDhtSensor* dht;
    AppContext(IConsole& c, IFileSystem& f, ITouchDriver* t, IWifiDriver* w, IMqttClient* m, MqttController* mc, WifiProvision* p, IDhtSensor* d)
        : console(c), fs(f), bus(EventBus::instance()), touch(t), wifi(w), mqtt(m), mqttCtrl(mc), provision(p), dht(d) {}
};

typedef void (*CommandHandler)(AppContext& ctx, int argc, char** argv);

struct Command {
    const char* name;
    const char* help;
    CommandHandler handler;
};

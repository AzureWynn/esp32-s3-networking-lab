#pragma once
#include <mutex>
#include "IMqttClient.h"
#include "../core/EventBus.h"
#include "../core/IConsole.h"
#include "../core/IFileSystem.h"
#include "../wifi/IWifiDriver.h"
#include "../led/LedController.h"
#include "../sensor/IDhtSensor.h"

class MqttController : public IEventObserver {
public:
    MqttController(IMqttClient* client, IWifiDriver* wifi, IFileSystem* fs, IConsole* console);
    void begin();
    void tick();
    void onWifiEvent(const WifiEvent& e) override;
    void onLedEvent(const LedEvent& e) override;
    void setLedState(LedController* led);
    void setSensor(IDhtSensor* sensor);

    bool connectNow();
    void disconnectNow();
    bool publish(const char* topic, const char* payload);
    bool subscribe(const char* topic);
    const char* stateString() const;
    const char* host() const;
    void parseLine(char* line);

private:
    void loadConfig();
    void tryConnect();
    void publishStatus();
    void handleMessage(const char* topic, const char* payload);
    void publishLed(const LedEvent& e);
    static void mqttMessageCallback(const char* topic, const char* payload, void* user);

    IMqttClient* client_;
    IWifiDriver* wifi_;
    IFileSystem* fs_;
    IConsole* console_;

    char host_[64];
    uint16_t port_;
    char clientId_[64];
    char username_[32];
    char password_[32];
    uint16_t keepAliveS_;
    bool cleanSession_;
    char statusTopic_[96];
    char cmdTopic_[96];
    unsigned long statusIntervalMs_;

    unsigned long lastStatusMs_;
    unsigned long lastReconnectMs_;
    bool enabled_;
    LedController* led_;
    IDhtSensor* sensor_;
    float lastTempC_;
    float lastHumidity_;
    std::recursive_mutex mux_;
};

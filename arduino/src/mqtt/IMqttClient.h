#pragma once
#include <stdint.h>
#include <stddef.h>

struct MqttConfig {
    const char* host;
    uint16_t port;
    const char* clientId;
    const char* username;
    const char* password;
    uint16_t keepAliveS;
    bool cleanSession;
};

enum MqttState { MqttDisconnected, MqttConnecting, MqttConnected };

typedef void (*MqttMessageCallback)(const char* topic, const char* payload, void* user);

class IMqttClient {
public:
    virtual ~IMqttClient() {}
    virtual bool connect(const MqttConfig& cfg, uint32_t timeoutMs) = 0;
    virtual void disconnect() = 0;
    virtual void tick() = 0;
    virtual bool publish(const char* topic, const char* payload, uint8_t qos, bool retain) = 0;
    virtual bool subscribe(const char* topic, uint8_t qos) = 0;
    virtual void setCallback(MqttMessageCallback cb, void* user) = 0;
    virtual MqttState state() const = 0;
    virtual const char* lastError() const = 0;
};

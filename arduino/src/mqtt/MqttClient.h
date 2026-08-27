#pragma once
#include "IMqttClient.h"
#include <WiFiClient.h>

class MqttClient : public IMqttClient {
public:
    MqttClient();
    bool connect(const MqttConfig& cfg, uint32_t timeoutMs) override;
    void disconnect() override;
    void tick() override;
    bool publish(const char* topic, const char* payload, uint8_t qos, bool retain) override;
    bool subscribe(const char* topic, uint8_t qos) override;
    void setCallback(MqttMessageCallback cb, void* user) override;
    MqttState state() const override;
    const char* lastError() const override;

private:
    bool sendPacket(const uint8_t* buf, size_t len);
    bool readBytes(uint8_t* buf, size_t len);
    bool handleIncoming();
    bool encodeRemain(uint8_t* buf, size_t remain);
    void setError(const char* msg);

    WiFiClient client_;
    MqttConfig cfg_;
    MqttState state_;
    MqttMessageCallback callback_;
    void* callbackUser_;
    unsigned long lastSendMs_;
    unsigned long lastPingMs_;
    uint16_t nextPacketId_;
    char error_[48];
};

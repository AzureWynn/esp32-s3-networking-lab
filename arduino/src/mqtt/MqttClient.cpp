#include "MqttClient.h"
#include <Arduino.h>
#include <string.h>

#define MQTT_MAX_HEADER 5
#define MQTT_MAX_PACKET_ID 0xFFFF

enum MqttPacketType {
    MQTT_CONNECT    = 1,
    MQTT_CONNACK    = 2,
    MQTT_PUBLISH    = 3,
    MQTT_PUBACK     = 4,
    MQTT_SUBSCRIBE  = 8,
    MQTT_SUBACK     = 9,
    MQTT_PINGREQ    = 12,
    MQTT_PINGRESP   = 13,
    MQTT_DISCONNECT = 14,
};

MqttClient::MqttClient()
    : state_(MqttDisconnected), callback_(0), callbackUser_(0),
      lastSendMs_(0), lastPingMs_(0), nextPacketId_(1)
{
    memset(&cfg_, 0, sizeof(cfg_));
    error_[0] = '\0';
}

void MqttClient::setError(const char* msg)
{
    strncpy(error_, msg, sizeof(error_) - 1);
    error_[sizeof(error_) - 1] = '\0';
}

const char* MqttClient::lastError() const
{
    return error_;
}

MqttState MqttClient::state() const
{
    return state_;
}

void MqttClient::setCallback(MqttMessageCallback cb, void* user)
{
    callback_ = cb;
    callbackUser_ = user;
}

bool MqttClient::encodeRemain(uint8_t* buf, size_t remain)
{
    int pos = 0;
    do {
        if (pos >= MQTT_MAX_HEADER - 1) {
            return false;
        }
        uint8_t byte = remain % 128;
        remain /= 128;
        if (remain > 0) {
            byte |= 0x80;
        }
        buf[pos++] = byte;
    } while (remain > 0);
    return true;
}

bool MqttClient::sendPacket(const uint8_t* buf, size_t len)
{
    if (!client_.connected()) {
        return false;
    }
    size_t sent = client_.write(buf, len);
    if (sent != len) {
        return false;
    }
    lastSendMs_ = millis();
    return true;
}

bool MqttClient::readBytes(uint8_t* buf, size_t len)
{
    size_t read = 0;
    while (read < len) {
        if (client_.available() < 1) {
            client_.setTimeout(2000);
            int b = client_.read();
            if (b < 0) {
                return false;
            }
            buf[read++] = (uint8_t)b;
            continue;
        }
        int b = client_.read();
        if (b < 0) {
            return false;
        }
        buf[read++] = (uint8_t)b;
    }
    return true;
}

bool MqttClient::connect(const MqttConfig& cfg, uint32_t timeoutMs)
{
    cfg_ = cfg;
    state_ = MqttConnecting;
    setError("");

    uint32_t start = millis();
    while (!client_.connected()) {
        if (millis() - start > timeoutMs) {
            setError("tcp connect timeout");
            state_ = MqttDisconnected;
            return false;
        }
        if (client_.connect(cfg_.host, cfg_.port) == 0) {
            delay(200);
        }
    }
    client_.setTimeout(3000);

    uint8_t vh[10];
    size_t off = 0;
    uint8_t flags = (cfg_.cleanSession ? 0x02 : 0x00);
    if (cfg_.username && cfg_.username[0] != '\0') {
        flags |= 0x80;
    }
    if (cfg_.password && cfg_.password[0] != '\0') {
        flags |= 0x40;
    }

    uint16_t keepalive = (cfg_.keepAliveS > 0) ? cfg_.keepAliveS : 60;

    vh[off++] = 0x00;
    vh[off++] = 0x04;
    vh[off++] = 'M';
    vh[off++] = 'Q';
    vh[off++] = 'T';
    vh[off++] = 'T';
    vh[off++] = 0x04;
    vh[off++] = flags;
    vh[off++] = (uint8_t)(keepalive >> 8);
    vh[off++] = (uint8_t)(keepalive & 0xFF);

    size_t clientLen = strlen(cfg_.clientId);
    size_t userLen = (flags & 0x80) ? strlen(cfg_.username) : 0;
    size_t passLen = (flags & 0x40) ? strlen(cfg_.password) : 0;
    size_t remain = off + 2 + clientLen + ((flags & 0x80) ? 2 + userLen : 0) +
                    ((flags & 0x40) ? 2 + passLen : 0);

    uint8_t header[MQTT_MAX_HEADER];
    header[0] = MQTT_CONNECT << 4;
    if (!encodeRemain(header + 1, remain)) {
        setError("packet too large");
        client_.stop();
        state_ = MqttDisconnected;
        return false;
    }
    size_t headerLen = 1;
    while (header[headerLen] & 0x80) {
        headerLen++;
    }
    headerLen++;

    if (client_.write(header, headerLen) != headerLen ||
        client_.write(vh, off) != off) {
        setError("connect write failed");
        client_.stop();
        state_ = MqttDisconnected;
        return false;
    }

    uint8_t lenBuf[2];
    lenBuf[0] = (uint8_t)(clientLen >> 8);
    lenBuf[1] = (uint8_t)(clientLen & 0xFF);
    if (client_.write(lenBuf, 2) != 2 ||
        client_.write((const uint8_t*)cfg_.clientId, clientLen) != clientLen) {
        setError("connect client id failed");
        client_.stop();
        state_ = MqttDisconnected;
        return false;
    }
    if (flags & 0x80) {
        lenBuf[0] = (uint8_t)(userLen >> 8);
        lenBuf[1] = (uint8_t)(userLen & 0xFF);
        if (client_.write(lenBuf, 2) != 2 ||
            client_.write((const uint8_t*)cfg_.username, userLen) != userLen) {
            setError("connect username failed");
            client_.stop();
            state_ = MqttDisconnected;
            return false;
        }
    }
    if (flags & 0x40) {
        lenBuf[0] = (uint8_t)(passLen >> 8);
        lenBuf[1] = (uint8_t)(passLen & 0xFF);
        if (client_.write(lenBuf, 2) != 2 ||
            client_.write((const uint8_t*)cfg_.password, passLen) != passLen) {
            setError("connect password failed");
            client_.stop();
            state_ = MqttDisconnected;
            return false;
        }
    }
    lastSendMs_ = millis();
    lastPingMs_ = millis();

    start = millis();
    uint8_t connack[4];
    while (client_.available() < 4) {
        if (millis() - start > 10000) {
            setError("connack timeout");
            client_.stop();
            state_ = MqttDisconnected;
            return false;
        }
        delay(10);
    }
    if (!readBytes(connack, 4)) {
        setError("connack read failed");
        client_.stop();
        state_ = MqttDisconnected;
        return false;
    }
    if ((connack[0] & 0xF0) != (MQTT_CONNACK << 4) || connack[1] != 2) {
        setError("bad connack");
        client_.stop();
        state_ = MqttDisconnected;
        return false;
    }
    if (connack[3] != 0) {
        setError("connack refused");
        client_.stop();
        state_ = MqttDisconnected;
        return false;
    }
    state_ = MqttConnected;
    return true;
}

void MqttClient::disconnect()
{
    if (client_.connected()) {
        uint8_t pkt[2] = { MQTT_DISCONNECT << 4, 0x00 };
        client_.write(pkt, 2);
        delay(10);
    }
    client_.stop();
    state_ = MqttDisconnected;
}

bool MqttClient::publish(const char* topic, const char* payload, uint8_t qos, bool retain)
{
    if (state_ != MqttConnected) {
        return false;
    }
    size_t topicLen = strlen(topic);
    size_t payloadLen = strlen(payload);
    uint8_t qosFlag = qos & 0x03;
    size_t remain = 2 + topicLen + payloadLen;
    if (qosFlag > 0) {
        remain += 2;
    }
    uint8_t header[MQTT_MAX_HEADER + 2];
    header[0] = (uint8_t)((MQTT_PUBLISH << 4) | (qosFlag << 1) | (retain ? 0x01 : 0x00));
    if (!encodeRemain(header + 1, remain)) {
        return false;
    }
    size_t headerLen = 1;
    while (header[headerLen] & 0x80) {
        headerLen++;
    }
    headerLen++;

    if (client_.write(header, headerLen) != headerLen) {
        return false;
    }
    uint8_t lenBuf[2];
    lenBuf[0] = (uint8_t)(topicLen >> 8);
    lenBuf[1] = (uint8_t)(topicLen & 0xFF);
    if (client_.write(lenBuf, 2) != 2 ||
        client_.write((const uint8_t*)topic, topicLen) != topicLen) {
        return false;
    }
    if (qosFlag > 0) {
        uint8_t idBuf[2];
        idBuf[0] = (uint8_t)(nextPacketId_ >> 8);
        idBuf[1] = (uint8_t)(nextPacketId_ & 0xFF);
        nextPacketId_ = (nextPacketId_ == MQTT_MAX_PACKET_ID) ? 1 : nextPacketId_ + 1;
        if (client_.write(idBuf, 2) != 2) {
            return false;
        }
    }
    if (client_.write((const uint8_t*)payload, payloadLen) != payloadLen) {
        return false;
    }
    lastSendMs_ = millis();
    return true;
}

bool MqttClient::subscribe(const char* topic, uint8_t qos)
{
    if (state_ != MqttConnected) {
        return false;
    }
    size_t topicLen = strlen(topic);
    uint8_t idBuf[2];
    idBuf[0] = (uint8_t)(nextPacketId_ >> 8);
    idBuf[1] = (uint8_t)(nextPacketId_ & 0xFF);
    nextPacketId_ = (nextPacketId_ == MQTT_MAX_PACKET_ID) ? 1 : nextPacketId_ + 1;

    size_t remain = 2 + 2 + topicLen + 1;
    uint8_t header[MQTT_MAX_HEADER];
    header[0] = (MQTT_SUBSCRIBE << 4) | 0x02;
    if (!encodeRemain(header + 1, remain)) {
        return false;
    }
    size_t headerLen = 1;
    while (header[headerLen] & 0x80) {
        headerLen++;
    }
    headerLen++;

    if (client_.write(header, headerLen) != headerLen ||
        client_.write(idBuf, 2) != 2) {
        return false;
    }
    uint8_t lenBuf[2];
    lenBuf[0] = (uint8_t)(topicLen >> 8);
    lenBuf[1] = (uint8_t)(topicLen & 0xFF);
    if (client_.write(lenBuf, 2) != 2 ||
        client_.write((const uint8_t*)topic, topicLen) != topicLen) {
        return false;
    }
    uint8_t qosByte = qos & 0x03;
    if (client_.write(&qosByte, 1) != 1) {
        return false;
    }
    lastSendMs_ = millis();
    return true;
}

bool MqttClient::handleIncoming()
{
    uint8_t first = 0;
    if (!readBytes(&first, 1)) {
        return false;
    }
    uint8_t type = first >> 4;
    uint8_t flags = first & 0x0F;

    size_t remain = 0;
    int shift = 0;
    while (true) {
        uint8_t b;
        if (!readBytes(&b, 1)) {
            return false;
        }
        remain |= (size_t)(b & 0x7F) << shift;
        if (!(b & 0x80)) {
            break;
        }
        shift += 7;
        if (shift > 28) {
            return false;
        }
    }

    switch (type) {
    case MQTT_PUBLISH: {
        uint8_t topicLenBuf[2];
        if (!readBytes(topicLenBuf, 2)) {
            return false;
        }
        size_t topicLen = ((size_t)topicLenBuf[0] << 8) | topicLenBuf[1];
        char topic[128];
        if (topicLen >= sizeof(topic)) {
            topicLen = sizeof(topic) - 1;
        }
        if (!readBytes((uint8_t*)topic, topicLen)) {
            return false;
        }
        topic[topicLen] = '\0';

        uint8_t qos = (flags >> 1) & 0x03;
        size_t payloadLen = remain - 2 - topicLen;
        if (qos == 1) {
            payloadLen -= 2;
        }

        uint8_t idBuf[2] = { 0, 0 };
        if (qos == 1) {
            // QoS1 载荷前必须先消费 2 字节 packet id，否则会读进 payload
            if (!readBytes(idBuf, 2)) {
                return false;
            }
        }

        char payload[256];
        if (payloadLen >= sizeof(payload)) {
            payloadLen = sizeof(payload) - 1;
        }
        if (payloadLen > 0) {
            if (!readBytes((uint8_t*)payload, payloadLen)) {
                return false;
            }
        }
        payload[payloadLen] = '\0';

        if (qos == 1) {
            uint8_t puback[4] = { MQTT_PUBACK << 4, 0x02, idBuf[0], idBuf[1] };
            client_.write(puback, 4);
            lastSendMs_ = millis();
        }
        if (callback_) {
            callback_(topic, payload, callbackUser_);
        }
        return true;
    }
    case MQTT_PINGRESP:
    case MQTT_SUBACK:
    case MQTT_PUBACK:
        while (remain > 0) {
            uint8_t dummy;
            if (!readBytes(&dummy, 1)) {
                return false;
            }
            remain--;
        }
        return true;
    default:
        while (remain > 0) {
            uint8_t dummy;
            if (!readBytes(&dummy, 1)) {
                return false;
            }
            remain--;
        }
        return true;
    }
}

void MqttClient::tick()
{
    if (state_ != MqttConnected) {
        if (!client_.connected() && state_ == MqttConnecting) {
            state_ = MqttDisconnected;
        }
        return;
    }

    if (!client_.connected()) {
        state_ = MqttDisconnected;
        setError("link lost");
        return;
    }

    uint32_t now = millis();
    uint16_t keepalive = (cfg_.keepAliveS > 0) ? cfg_.keepAliveS : 60;
    if (now - lastSendMs_ >= (unsigned long)keepalive * 1000) {
        uint8_t pkt[2] = { MQTT_PINGREQ << 4, 0x00 };
        if (!sendPacket(pkt, 2)) {
            state_ = MqttDisconnected;
            setError("ping failed");
            return;
        }
    }

    while (client_.available() > 0) {
        if (!handleIncoming()) {
            state_ = MqttDisconnected;
            setError("read failed");
            return;
        }
    }
}

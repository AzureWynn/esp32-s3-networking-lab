#include "MqttController.h"
#include <Arduino.h>
#include <string.h>
#include <stdlib.h>
#include "../core/app_config.h"
#include "../core/ConsoleUtil.h"

MqttController::MqttController(IMqttClient* client, IWifiDriver* wifi, IFileSystem* fs, IConsole* console)
    : client_(client), wifi_(wifi), fs_(fs), console_(console),
      port_(APP_MQTT_PORT), keepAliveS_(APP_MQTT_KEEPALIVE_S),
      cleanSession_(true), statusIntervalMs_(APP_MQTT_STATUS_INTERVAL_MS),
      lastStatusMs_(0), lastReconnectMs_(0), enabled_(APP_MQTT_ENABLED),
      led_(NULL), sensor_(NULL), lastTempC_(-999.0f), lastHumidity_(-999.0f)
{
    strncpy(host_, APP_MQTT_HOST, sizeof(host_) - 1);
    host_[sizeof(host_) - 1] = '\0';
    strncpy(clientId_, APP_MQTT_CLIENT_ID, sizeof(clientId_) - 1);
    clientId_[sizeof(clientId_) - 1] = '\0';
    username_[0] = '\0';
    password_[0] = '\0';
    strncpy(statusTopic_, APP_MQTT_TOPIC_STATUS, sizeof(statusTopic_) - 1);
    statusTopic_[sizeof(statusTopic_) - 1] = '\0';
    strncpy(cmdTopic_, APP_MQTT_TOPIC_CMD, sizeof(cmdTopic_) - 1);
    cmdTopic_[sizeof(cmdTopic_) - 1] = '\0';
}

void MqttController::begin()
{
    loadConfig();
    if (enabled_) {
        client_->setCallback(mqttMessageCallback, this);
    }
    consolePrintf(*console_, "MQTT cfg: %s:%u client=%s\n", host_, port_, clientId_);
}

static const char* trimString(const char* s)
{
    while (*s == ' ' || *s == '\t' || *s == '\r') {
        s++;
    }
    return s;
}

struct ConfigParser {
    MqttController* ctrl;
    char line[128];
    size_t pos;
};

static void mqttConfigChar(char c, void* user)
{
    ConfigParser* p = (ConfigParser*)user;
    if (c == '\n' || c == '\r') {
        if (p->pos > 0) {
            p->line[p->pos] = '\0';
            p->ctrl->parseLine(p->line);
            p->pos = 0;
        }
        return;
    }
    if (p->pos < sizeof(p->line) - 1) {
        p->line[p->pos++] = c;
    }
}

void MqttController::loadConfig()
{
    if (!fs_) {
        return;
    }
    ConfigParser parser;
    parser.ctrl = this;
    parser.pos = 0;
    if (!fs_->readFile("/mqtt.json", mqttConfigChar, &parser)) {
        return;
    }
    if (parser.pos > 0) {
        parser.line[parser.pos] = '\0';
        parseLine(parser.line);
    }
    consolePrintf(*console_, "MQTT config loaded from /mqtt.json\n");
}

void MqttController::parseLine(char* line)
{
    char* eq = strchr(line, '=');
    if (!eq) {
        return;
    }
    *eq = '\0';
    const char* key = trimString(line);
    const char* val = trimString(eq + 1);
    if (strcmp(key, "host") == 0) {
        strncpy(host_, val, sizeof(host_) - 1);
        host_[sizeof(host_) - 1] = '\0';
    } else if (strcmp(key, "port") == 0) {
        port_ = (uint16_t)atoi(val);
    } else if (strcmp(key, "client_id") == 0) {
        strncpy(clientId_, val, sizeof(clientId_) - 1);
        clientId_[sizeof(clientId_) - 1] = '\0';
    } else if (strcmp(key, "username") == 0) {
        strncpy(username_, val, sizeof(username_) - 1);
        username_[sizeof(username_) - 1] = '\0';
    } else if (strcmp(key, "password") == 0) {
        strncpy(password_, val, sizeof(password_) - 1);
        password_[sizeof(password_) - 1] = '\0';
    } else if (strcmp(key, "keepalive") == 0) {
        keepAliveS_ = (uint16_t)atoi(val);
    } else if (strcmp(key, "clean_session") == 0) {
        cleanSession_ = (strcmp(val, "1") == 0 || strcmp(val, "true") == 0);
    } else if (strcmp(key, "status_topic") == 0) {
        strncpy(statusTopic_, val, sizeof(statusTopic_) - 1);
        statusTopic_[sizeof(statusTopic_) - 1] = '\0';
    } else if (strcmp(key, "cmd_topic") == 0) {
        strncpy(cmdTopic_, val, sizeof(cmdTopic_) - 1);
        cmdTopic_[sizeof(cmdTopic_) - 1] = '\0';
    }
}

void MqttController::onWifiEvent(const WifiEvent& e)
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    switch (e.type) {
    case WifiEvent::Connected:
        if (enabled_) {
            lastReconnectMs_ = 0;
            tryConnect();
        }
        break;
    case WifiEvent::Disconnected:
    case WifiEvent::Error:
        client_->disconnect();
        break;
    default:
        break;
    }
}

void MqttController::tryConnect()
{
    if (!enabled_ || client_->state() != MqttDisconnected) {
        return;
    }
    if (!wifi_ || wifi_->state() != WifiConnected) {
        return;
    }
    MqttConfig cfg;
    cfg.host = host_;
    cfg.port = port_;
    cfg.clientId = clientId_;
    cfg.username = (username_[0] != '\0') ? username_ : NULL;
    cfg.password = (password_[0] != '\0') ? password_ : NULL;
    cfg.keepAliveS = keepAliveS_;
    cfg.cleanSession = cleanSession_;
    if (client_->connect(cfg, APP_MQTT_CONNECT_TIMEOUT_MS)) {
        consolePrintf(*console_, "MQTT connected to %s:%u\n", host_, port_);
        client_->subscribe(cmdTopic_, 1);
        lastStatusMs_ = 0;
        publishStatus();
    } else {
        consolePrintf(*console_, "MQTT connect failed: %s\n", client_->lastError());
    }
}

void MqttController::tick()
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    if (!enabled_) {
        return;
    }
    client_->tick();

    if (client_->state() == MqttDisconnected) {
        if (wifi_ && wifi_->state() == WifiConnected) {
            unsigned long now = millis();
            if (lastReconnectMs_ == 0 || now - lastReconnectMs_ >= APP_MQTT_RECONNECT_MS) {
                lastReconnectMs_ = now;
                tryConnect();
            }
        }
        return;
    }

    // 温湿度变化时即时上报（dhtTask 每 2s 更新缓存，这里检测变化）
    if (sensor_) {
        DhtReading r = sensor_->last();
        if (r.valid && (r.temperatureC != lastTempC_ || r.humidity != lastHumidity_)) {
            lastTempC_ = r.temperatureC;
            lastHumidity_ = r.humidity;
            publishStatus();
        }
    }

    unsigned long now = millis();
    if (statusIntervalMs_ > 0 && now - lastStatusMs_ >= statusIntervalMs_) {
        lastStatusMs_ = now;
        publishStatus();
    }
}

bool MqttController::connectNow()
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    if (client_->state() != MqttDisconnected) {
        return false;
    }
    tryConnect();
    return client_->state() == MqttConnected;
}

void MqttController::disconnectNow()
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    client_->disconnect();
}

bool MqttController::publish(const char* topic, const char* payload)
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    return client_->publish(topic, payload, 0, false);
}

bool MqttController::subscribe(const char* topic)
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    return client_->subscribe(topic, 1);
}

const char* MqttController::stateString() const
{
    switch (client_->state()) {
    case MqttConnected: return "connected";
    case MqttConnecting: return "connecting";
    default: return "disconnected";
    }
}

const char* MqttController::host() const
{
    return host_;
}

void MqttController::setLedState(LedController* led)
{
    led_ = led;
}

void MqttController::setSensor(IDhtSensor* sensor)
{
    sensor_ = sensor;
}

void MqttController::onLedEvent(const LedEvent& e)
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    if (e.sub == LedEvent::Query) {
        return;
    }
    publishStatus();
}

void MqttController::publishStatus()
{
    char buf[384];
    const char* mode = led_ ? led_->mode() : "";
    uint32_t color = led_ ? led_->color() : 0;
    float tempC = 0.0f, humidity = 0.0f;
    if (sensor_) {
        DhtReading r = sensor_->last();
        if (r.valid) {
            tempC = r.temperatureC;
            humidity = r.humidity;
        }
    }
    int n = snprintf(buf, sizeof(buf),
        "{\"wifi\":\"%s\",\"ssid\":\"%s\",\"ip\":\"%s\",\"rssi\":%d,"
        "\"uptime\":%lu,\"heap\":%u,"
        "\"led_mode\":\"%s\",\"led_color\":\"%06lx\",\"led_bright\":%u,\"led_speed\":%u,"
        "\"temp_celsius\":%.1f,\"humidity\":%.0f}",
        (wifi_ && wifi_->state() == WifiConnected) ? "connected" : "down",
        wifi_ ? wifi_->ssid() : "",
        wifi_ ? wifi_->ipString() : "",
        wifi_ ? wifi_->rssi() : 0,
        (unsigned long)(millis() / 1000),
        (unsigned int)ESP.getFreeHeap(),
        mode, (unsigned long)color,
        led_ ? (unsigned int)led_->bright() : 0,
        led_ ? (unsigned int)led_->speed() : 0,
        tempC, humidity);
    (void)n;
    client_->publish(statusTopic_, buf, 1, false);
}

void MqttController::publishLed(const LedEvent& e)
{
    EventBus::instance().publish(e);
}

void MqttController::handleMessage(const char* topic, const char* payload)
{
    consolePrintf(*console_, "MQTT cmd [%s] %s\n", topic, payload);

    if (strcmp(payload, "ping") == 0) {
        client_->publish(statusTopic_, "{\"pong\":1}", 0, false);
        return;
    }
    if (strcmp(payload, "restart") == 0) {
        client_->publish(statusTopic_, "{\"restarting\":1}", 0, false);
        delay(100);
        ESP.restart();
        return;
    }
    if (strcmp(payload, "wifi:status") == 0) {
        publishStatus();
        return;
    }
    if (strncmp(payload, "led:", 4) == 0) {
        const char* arg = payload + 4;
        LedEvent e;
        e.value = 0;
        if (strcmp(arg, "on") == 0) {
            e.sub = LedEvent::On;
        } else if (strcmp(arg, "off") == 0) {
            e.sub = LedEvent::Off;
        } else if (strncmp(arg, "color:", 6) == 0) {
            e.sub = LedEvent::Color;
            e.value = (uint32_t)strtoul(arg + 6, NULL, 16);
        } else if (strncmp(arg, "bright:", 7) == 0) {
            e.sub = LedEvent::Bright;
            e.value = (uint32_t)strtoul(arg + 7, NULL, 10);
        } else if (strncmp(arg, "breath:", 7) == 0) {
            e.sub = (strcmp(arg + 7, "on") == 0) ? LedEvent::BreathOn : LedEvent::BreathOff;
        } else if (strncmp(arg, "speed:", 6) == 0) {
            e.sub = LedEvent::Speed;
            e.value = (uint32_t)strtoul(arg + 6, NULL, 10);
        } else {
            return;
        }
        publishLed(e);
        return;
    }
}

void MqttController::mqttMessageCallback(const char* topic, const char* payload, void* user)
{
    MqttController* self = (MqttController*)user;
    self->handleMessage(topic, payload);
}

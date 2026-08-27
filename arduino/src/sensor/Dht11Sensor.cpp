#include "Dht11Sensor.h"
#include <Arduino.h>

#define DHT_MIN_INTERVAL_MS 1000u
#define DHT_TIMEOUT_US 200u
#define DHT_ONE_THRESHOLD_US 40u

// 临界区用自旋锁（仅在核心所属任务内使用，避免重入）
static portMUX_TYPE dhtMux = portMUX_INITIALIZER_UNLOCKED;

static bool waitLevel(int pin, int level, uint32_t timeoutUs)
{
    uint32_t t0 = micros();
    while (digitalRead(pin) != level) {
        if (micros() - t0 > timeoutUs) {
            return false;
        }
    }
    return true;
}

Dht11Sensor::Dht11Sensor(uint8_t pin)
    : pin_(pin), lastReadMs_(0), failReason_("ok")
{
}

bool Dht11Sensor::begin()
{
    pinMode(pin_, INPUT_PULLUP);
    return true;
}

DhtReading Dht11Sensor::last() const
{
    std::lock_guard<std::mutex> lk(mux_);
    return last_;
}

const char* Dht11Sensor::lastFailReason() const
{
    std::lock_guard<std::mutex> lk(mux_);
    return failReason_;
}

bool Dht11Sensor::read(DhtReading& out)
{
    uint32_t now = millis();
    if (now - lastReadMs_ < DHT_MIN_INTERVAL_MS) {
        out = last();
        return out.valid;
    }
    lastReadMs_ = now;

    bool ok = false;
    uint8_t data[5] = { 0, 0, 0, 0, 0 };
    const char* reason = "no_response";

    // 主机起始信号（非临界区，允许被抢占）：拉低 >= 18ms，再拉高 20-40us
    pinMode(pin_, OUTPUT);
    digitalWrite(pin_, LOW);
    delay(20);
    digitalWrite(pin_, HIGH);
    delayMicroseconds(30);
    pinMode(pin_, INPUT_PULLUP);

    // 时序敏感部分：进入临界区（屏蔽本核心中断，防止位采样被抢占）
    portENTER_CRITICAL(&dhtMux);

    // 等待 DHT11 应答：先拉低 ~80us，再拉高 ~80us
    if (waitLevel(pin_, LOW, DHT_TIMEOUT_US) && waitLevel(pin_, HIGH, DHT_TIMEOUT_US)) {
        ok = true;
        for (int i = 0; i < 40 && ok; i++) {
            // 位起始 50us 低电平
            if (!waitLevel(pin_, LOW, DHT_TIMEOUT_US)) {
                ok = false;
                reason = "bit_timeout";
                break;
            }
            // 低电平结束，进入数据高电平
            if (!waitLevel(pin_, HIGH, DHT_TIMEOUT_US)) {
                ok = false;
                reason = "bit_timeout";
                break;
            }
            // 测量高电平持续时间：26-28us = 0，70us = 1
            // 最后一位结束后 DHT 释放总线（保持高），需设上限避免卡死
            uint32_t t0 = micros();
            uint32_t guard = micros();
            while (digitalRead(pin_) == HIGH && micros() - guard < 120u) {}
            uint32_t hi = micros() - t0;
            data[i / 8] <<= 1;
            if (hi >= DHT_ONE_THRESHOLD_US) {
                data[i / 8] |= 1;
            }
        }
    }

    portEXIT_CRITICAL(&dhtMux);

    if (ok) {
        uint8_t sum = (uint8_t)(data[0] + data[1] + data[2] + data[3]);
        if (sum == data[4] && data[0] != 0) {
            DhtReading r;
            // DHT11：data = [湿度整数, 湿度小数, 温度整数, 温度小数, 校验和]
            r.humidity = (float)data[0];
            r.temperatureC = (float)data[2];
            r.valid = true;
            std::lock_guard<std::mutex> lk(mux_);
            last_ = r;
            failReason_ = "ok";
            out = r;
            return true;
        }
        reason = "checksum";
    }

    out = last();
    std::lock_guard<std::mutex> lk(mux_);
    failReason_ = reason;
    return out.valid;
}

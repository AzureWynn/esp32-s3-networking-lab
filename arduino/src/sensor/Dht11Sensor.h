#pragma once
#include <mutex>
#include <stdint.h>
#include "IDhtSensor.h"

// DHT11 单总线位读取实现（零外部依赖）
// 时序敏感段在核心所属任务内关中断执行（portENTER_CRITICAL，约 5ms），
// 建议在核心 1 的独立任务中调用，避免影响核心 0 的 WiFi 中断。
class Dht11Sensor : public IDhtSensor {
public:
    explicit Dht11Sensor(uint8_t pin);
    bool begin() override;
    bool read(DhtReading& out) override;
    DhtReading last() const override;
    // 最近一次读取失败的阶段："ok" | "no_response" | "bit_timeout" | "checksum"
    const char* lastFailReason() const;

private:
    uint8_t pin_;
    mutable std::mutex mux_;
    DhtReading last_;
    const char* failReason_;
    unsigned long lastReadMs_;
};

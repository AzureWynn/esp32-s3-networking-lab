#pragma once
#include <stdint.h>

// 温湿度读取结果
struct DhtReading {
    float temperatureC; // 温度 (°C)
    float humidity;     // 相对湿度 (%)
    bool valid;         // 读取是否有效
    DhtReading() : temperatureC(0), humidity(0), valid(false) {}
};

// 温湿度传感器抽象接口
class IDhtSensor {
public:
    virtual ~IDhtSensor() {}
    virtual bool begin() = 0;
    // 同步读取一次（约 5ms 阻塞，含 1s 最小间隔保护），结果写入 out
    virtual bool read(DhtReading& out) = 0;
    // 最近一次成功结果（线程安全，可跨任务读取）
    virtual DhtReading last() const = 0;
    // 最近一次读取失败阶段："ok" | "no_response" | "bit_timeout" | "checksum"
    virtual const char* lastFailReason() const = 0;
};

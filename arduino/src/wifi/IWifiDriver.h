#pragma once
#include <stdint.h>
#include "../core/EventBus.h"

class IWifiDriver {
public:
    virtual ~IWifiDriver() {}
    virtual bool begin() = 0;
    virtual void tick() = 0;
    virtual bool connect(const char* ssid, const char* pass) = 0;
    virtual bool disconnect() = 0;
    virtual WifiState state() = 0;
    virtual int rawStatus() = 0;
    virtual const char* lastError() const = 0;
    virtual const char* ssid() const = 0;
    virtual const char* ipString() const = 0;
    virtual int8_t rssi() const = 0;
    // 启动 / 恢复 softAP（配网用），返回是否成功
    virtual bool startAp() = 0;
    // ESP-Touch SmartConfig：开始监听 / 停止 / 是否已收到配置
    virtual bool beginSmartConfig() = 0;
    virtual bool stopSmartConfig() = 0;
    virtual bool smartConfigDone() = 0;
    // 阻塞式扫描（内部加锁）。scanBegin 返回网络数并缓存结果，
    // 之后用 scanSsid/scanRssi/scanOpen 读取，读完调用 scanEnd。
    virtual int scanBegin() = 0;
    virtual const char* scanSsid(int index) = 0;
    virtual int scanRssi(int index) = 0;
    virtual bool scanOpen(int index) = 0;
    virtual void scanEnd() = 0;
};

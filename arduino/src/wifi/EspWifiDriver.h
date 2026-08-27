#pragma once
#include <mutex>
#include "IWifiDriver.h"

class EspWifiDriver : public IWifiDriver {
public:
    EspWifiDriver();
    bool begin() override;
    void tick() override;
    bool connect(const char* ssid, const char* pass) override;
    bool disconnect() override;
    WifiState state() override;
    int rawStatus() override;
    const char* lastError() const override;
    const char* ssid() const override;
    const char* ipString() const override;
    int8_t rssi() const override;
    bool startAp() override;
    bool beginSmartConfig() override;
    bool stopSmartConfig() override;
    bool smartConfigDone() override;
    int scanBegin() override;
    const char* scanSsid(int index) override;
    int scanRssi(int index) override;
    bool scanOpen(int index) override;
    void scanEnd() override;
private:
    char ssid_[33];
    char ip_[16];
    char error_[64];
    WifiState state_;
    int rawStatus_;
    unsigned long connectStartMs_;
    bool apStarted_;
    std::recursive_mutex mux_;
    // 扫描结果缓存（scanBegin 时填充，scanEnd 后失效）
    static const int SCAN_MAX = 32;
    char scanSsidBuf_[SCAN_MAX][33];
    int scanRssi_[SCAN_MAX];
    bool scanOpen_[SCAN_MAX];
    int scanCount_;
};

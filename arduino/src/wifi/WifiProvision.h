#pragma once
#include <mutex>
#include <stdint.h>
#include <stddef.h>
#include "../core/IConsole.h"
#include "../core/IFileSystem.h"
#include "../wifi/IWifiDriver.h"

// WifiProvision 配网控制器：
//   - 读取/保存 WiFi 配置（SPIFFS /wifi.json，key=value：ssid / pass）
//   - 开机按已存配置连接
//   - 支持 AP 网页配网（WebServerController 调用 saveAndConnect）与 ESP-Touch SmartConfig
class WifiProvision {
public:
    WifiProvision(IWifiDriver* wifi, IFileSystem* fs, IConsole* console);
    void begin();   // 加载已存配置
    void tick();    // 轮询 SmartConfig 结果
    bool hasConfig() const;
    const char* ssid() const;
    bool tryConnectStored();
    void saveAndConnect(const char* ssid, const char* pass);
    void clear();
    bool smartConfigStart();
    void smartConfigStop();
    bool smartConfigActive() const;
    bool smartConfigDone() const;
    void parseLine(char* line);

private:
    void loadConfig();
    void saveConfig(const char* ssid, const char* pass);
    void connect(const char* ssid, const char* pass);

    IWifiDriver* wifi_;
    IFileSystem* fs_;
    IConsole* console_;
    mutable std::recursive_mutex mux_;
    char ssid_[33];
    char pass_[65];
    bool hasConfig_;
    bool smartConfigActive_;
    bool smartConfigDone_;
    unsigned long smartConfigStartMs_;
    // 延迟连接：避免网页提交后响应未发出就被 WiFi.begin() 断开
    char pendingSsid_[33];
    char pendingPass_[65];
    unsigned long connectAtMs_;
    bool connectPending_;
};

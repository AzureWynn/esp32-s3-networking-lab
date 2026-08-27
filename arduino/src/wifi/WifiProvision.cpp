#include "WifiProvision.h"
#include <Arduino.h>
#include <WiFi.h>
#include <string.h>
#include <stdio.h>
#include "../core/ConsoleUtil.h"
#include "../core/app_config.h"

static const char* trimString(const char* s)
{
    while (*s == ' ' || *s == '\t' || *s == '\r') {
        s++;
    }
    return s;
}

struct ConfigParser {
    WifiProvision* prov;
    char line[128];
    size_t pos;
};

static void configChar(char c, void* user)
{
    ConfigParser* p = (ConfigParser*)user;
    if (c == '\n' || c == '\r') {
        if (p->pos > 0) {
            p->line[p->pos] = '\0';
            p->prov->parseLine(p->line);
            p->pos = 0;
        }
        return;
    }
    if (p->pos < sizeof(p->line) - 1) {
        p->line[p->pos++] = c;
    }
}

WifiProvision::WifiProvision(IWifiDriver* wifi, IFileSystem* fs, IConsole* console)
    : wifi_(wifi), fs_(fs), console_(console),
      hasConfig_(false), smartConfigActive_(false), smartConfigDone_(false),
      smartConfigStartMs_(0), connectAtMs_(0), connectPending_(false)
{
    ssid_[0] = '\0';
    pass_[0] = '\0';
    pendingSsid_[0] = '\0';
    pendingPass_[0] = '\0';
}

void WifiProvision::begin()
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    loadConfig();
}

void WifiProvision::parseLine(char* line)
{
    char* eq = strchr(line, '=');
    if (!eq) {
        return;
    }
    *eq = '\0';
    const char* key = trimString(line);
    const char* val = trimString(eq + 1);
    if (strcmp(key, "ssid") == 0) {
        strncpy(ssid_, val, sizeof(ssid_) - 1);
        ssid_[sizeof(ssid_) - 1] = '\0';
        hasConfig_ = ssid_[0] != '\0';
    } else if (strcmp(key, "pass") == 0) {
        strncpy(pass_, val, sizeof(pass_) - 1);
        pass_[sizeof(pass_) - 1] = '\0';
    }
}

void WifiProvision::loadConfig()
{
    hasConfig_ = false;
    ssid_[0] = '\0';
    pass_[0] = '\0';
    if (!fs_) {
        return;
    }
    ConfigParser parser;
    parser.prov = this;
    parser.pos = 0;
    if (!fs_->readFile(APP_WIFI_CONFIG_FILE, configChar, &parser)) {
        return;
    }
    if (parser.pos > 0) {
        parser.line[parser.pos] = '\0';
        parseLine(parser.line);
    }
    if (hasConfig_ && console_) {
        consolePrintf(*console_, "WiFi config loaded: %s\n", ssid_);
    }
}

bool WifiProvision::hasConfig() const
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    return hasConfig_;
}

const char* WifiProvision::ssid() const
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    return ssid_;
}

bool WifiProvision::tryConnectStored()
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    if (!hasConfig_) {
        return false;
    }
    connect(ssid_, pass_);
    return true;
}

void WifiProvision::connect(const char* ssid, const char* pass)
{
    if (wifi_) {
        wifi_->connect(ssid, pass);
    }
    if (console_) {
        consolePrintf(*console_, "WiFi connecting: %s\n", ssid);
    }
}

void WifiProvision::saveConfig(const char* ssid, const char* pass)
{
    strncpy(ssid_, ssid, sizeof(ssid_) - 1);
    ssid_[sizeof(ssid_) - 1] = '\0';
    strncpy(pass_, pass, sizeof(pass_) - 1);
    pass_[sizeof(pass_) - 1] = '\0';
    hasConfig_ = ssid_[0] != '\0';
    if (fs_ && hasConfig_) {
        char buf[160];
        int n = snprintf(buf, sizeof(buf), "ssid=%s\npass=%s\n", ssid_, pass_);
        if (n > 0) {
            fs_->writeFile(APP_WIFI_CONFIG_FILE, buf);
        }
    }
    if (console_) {
        consolePrintf(*console_, "WiFi config saved: %s\n", ssid_);
    }
}

void WifiProvision::saveAndConnect(const char* ssid, const char* pass)
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    saveConfig(ssid, pass);
    // 延迟 200ms 再真正 connect，先让 HTTP 响应正常发出，避免连接切换把响应掐断
    strncpy(pendingSsid_, ssid, sizeof(pendingSsid_) - 1);
    pendingSsid_[sizeof(pendingSsid_) - 1] = '\0';
    strncpy(pendingPass_, pass, sizeof(pendingPass_) - 1);
    pendingPass_[sizeof(pendingPass_) - 1] = '\0';
    connectPending_ = true;
    connectAtMs_ = millis() + 200;
}

void WifiProvision::clear()
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    hasConfig_ = false;
    ssid_[0] = '\0';
    pass_[0] = '\0';
    if (fs_) {
        fs_->removeFile(APP_WIFI_CONFIG_FILE);
    }
    if (wifi_) {
        wifi_->disconnect();
        wifi_->startAp();
    }
    if (console_) {
        console_->println("WiFi config cleared");
    }
}

bool WifiProvision::smartConfigStart()
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    if (!wifi_ || !wifi_->beginSmartConfig()) {
        return false;
    }
    smartConfigActive_ = true;
    smartConfigDone_ = false;
    smartConfigStartMs_ = millis();
    if (console_) {
        console_->println("SmartConfig listening...");
    }
    return true;
}

void WifiProvision::smartConfigStop()
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    if (wifi_) {
        wifi_->stopSmartConfig();
    }
    smartConfigActive_ = false;
}

bool WifiProvision::smartConfigActive() const
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    return smartConfigActive_;
}

bool WifiProvision::smartConfigDone() const
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    return smartConfigDone_;
}

void WifiProvision::tick()
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    if (connectPending_ && millis() >= connectAtMs_) {
        connectPending_ = false;
        connect(pendingSsid_, pendingPass_);
    }
    if (!smartConfigActive_) {
        return;
    }
    if (millis() - smartConfigStartMs_ > APP_SMARTCONFIG_TIMEOUT_MS) {
        smartConfigStop();
        if (console_) {
            console_->println("SmartConfig timeout");
        }
        return;
    }
    if (wifi_ && wifi_->smartConfigDone()) {
        String s = WiFi.SSID();
        String p = WiFi.psk();
        wifi_->stopSmartConfig();
        smartConfigActive_ = false;
        smartConfigDone_ = true;
        if (console_) {
            console_->println("SmartConfig done, saving config");
        }
        saveAndConnect(s.c_str(), p.c_str());
    }
}

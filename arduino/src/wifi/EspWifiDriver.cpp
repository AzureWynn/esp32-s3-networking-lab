#include "EspWifiDriver.h"
#include <Arduino.h>
#include <WiFi.h>
#include <string.h>
#include <stdio.h>
#include "../core/EventBus.h"
#include "../core/app_config.h"
#include "NaptBridge.h"

EspWifiDriver::EspWifiDriver()
    : ssid_(""), ip_(""), error_(""), state_(WifiDisabled),
      rawStatus_(0), connectStartMs_(0), apStarted_(false), scanCount_(0)
{
}

bool EspWifiDriver::begin()
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    WiFi.mode(APP_AP_ENABLED ? WIFI_AP_STA : WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.setSleep(false);
    state_ = WifiDisabled;
    if (APP_AP_ENABLED) {
        startAp();
    }
    return true;
}

bool EspWifiDriver::startAp()
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    WiFi.mode(APP_AP_ENABLED ? WIFI_AP_STA : WIFI_STA);
    IPAddress ip(APP_AP_IP_0, APP_AP_IP_1, APP_AP_IP_2, APP_AP_IP_3);
    WiFi.softAPConfig(ip, ip, IPAddress(255, 255, 255, 0));
    bool ok = WiFi.softAP(APP_AP_SSID, APP_AP_PASS);
    apStarted_ = ok;
    Serial.printf("[wifi] softAP(%s) started=%d ip=%s\n",
                  APP_AP_SSID, ok ? 1 : 0, ip.toString().c_str());
    return ok;
}

bool EspWifiDriver::connect(const char* ssid, const char* pass)
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    WiFi.disconnect();
    delay(100);
    WiFi.begin(ssid, pass);
    strncpy(ssid_, ssid, sizeof(ssid_) - 1);
    ssid_[sizeof(ssid_) - 1] = '\0';
    ip_[0] = '\0';
    error_[0] = '\0';
    state_ = WifiConnecting;
    rawStatus_ = (int)WiFi.status();
    connectStartMs_ = millis();
    return true;
}

bool EspWifiDriver::disconnect()
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    WiFi.disconnect();
    state_ = WifiDisabled;
    return true;
}

void EspWifiDriver::tick()
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    NaptBridge::tick();
    switch (state_) {
    case WifiConnecting: {
        wl_status_t st = WiFi.status();
        rawStatus_ = (int)st;
        unsigned long now = millis();
        if (st == WL_CONNECTED) {
            IPAddress ip = WiFi.localIP();
            snprintf(ip_, sizeof(ip_), "%u.%u.%u.%u",
                     (unsigned int)ip[0], (unsigned int)ip[1],
                     (unsigned int)ip[2], (unsigned int)ip[3]);
            state_ = WifiConnected;
        } else if (st == WL_CONNECT_FAILED || st == WL_NO_SSID_AVAIL) {
            snprintf(error_, sizeof(error_), "connect failed (status %d)", (int)st);
            state_ = WifiDisabled;
            WifiEvent ev;
            ev.type = WifiEvent::Error;
            EventBus::instance().publish(ev);
        } else if (now - connectStartMs_ > APP_WIFI_CONNECT_TIMEOUT_MS) {
            snprintf(error_, sizeof(error_), "connect timeout (status %d)", (int)st);
            state_ = WifiDisabled;
            WifiEvent ev;
            ev.type = WifiEvent::Error;
            EventBus::instance().publish(ev);
        }
        break;
    }
    case WifiConnected:
        rawStatus_ = (int)WiFi.status();
        if (WiFi.status() != WL_CONNECTED) {
            state_ = WifiConnecting;
            connectStartMs_ = millis();
        }
        break;
    default:
        rawStatus_ = (int)WiFi.status();
        break;
    }
}

WifiState EspWifiDriver::state()
{
    return state_;
}

int EspWifiDriver::rawStatus()
{
    return rawStatus_;
}

const char* EspWifiDriver::lastError() const
{
    return error_;
}

const char* EspWifiDriver::ssid() const
{
    return ssid_;
}

const char* EspWifiDriver::ipString() const
{
    return ip_;
}

int8_t EspWifiDriver::rssi() const
{
    return state_ == WifiConnected ? (int8_t)WiFi.RSSI() : 0;
}

bool EspWifiDriver::beginSmartConfig()
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    bool ok = WiFi.beginSmartConfig();
    if (ok) {
        Serial.println("[wifi] smartconfig started");
    }
    return ok;
}

bool EspWifiDriver::stopSmartConfig()
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    bool ok = WiFi.stopSmartConfig();
    if (APP_AP_ENABLED && !apStarted_) {
        startAp();
    }
    return ok;
}

bool EspWifiDriver::smartConfigDone()
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    return WiFi.smartConfigDone();
}

int EspWifiDriver::scanBegin()
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    int n = WiFi.scanNetworks();
    if (n > SCAN_MAX) {
        n = SCAN_MAX;
    }
    scanCount_ = n;
    for (int i = 0; i < n; i++) {
        String s = WiFi.SSID(i);
        strncpy(scanSsidBuf_[i], s.c_str(), sizeof(scanSsidBuf_[i]) - 1);
        scanSsidBuf_[i][sizeof(scanSsidBuf_[i]) - 1] = '\0';
        scanRssi_[i] = WiFi.RSSI(i);
        scanOpen_[i] = (WiFi.encryptionType(i) == WIFI_AUTH_OPEN);
    }
    WiFi.scanDelete();
    return scanCount_;
}

const char* EspWifiDriver::scanSsid(int index)
{
    if (index < 0 || index >= scanCount_) {
        return "";
    }
    return scanSsidBuf_[index];
}

int EspWifiDriver::scanRssi(int index)
{
    if (index < 0 || index >= scanCount_) {
        return 0;
    }
    return scanRssi_[index];
}

bool EspWifiDriver::scanOpen(int index)
{
    if (index < 0 || index >= scanCount_) {
        return false;
    }
    return scanOpen_[index];
}

void EspWifiDriver::scanEnd()
{
    scanCount_ = 0;
}

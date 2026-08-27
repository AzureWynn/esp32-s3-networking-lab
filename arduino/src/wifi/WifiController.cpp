#include "WifiController.h"
#include "../core/ConsoleUtil.h"

WifiController::WifiController(IWifiDriver* wifi, IConsole* console)
    : wifi_(wifi), console_(console)
{
    // 事件由 wifiTask 产生时直接调用 onWifiEvent，不订阅总线
}

void WifiController::onWifiEvent(const WifiEvent& e)
{
    if (!console_) return;
    switch (e.type) {
    case WifiEvent::Connecting:
        console_->println("WiFi: connecting...");
        break;
    case WifiEvent::Connected:
        if (wifi_) {
            consolePrintf(*console_, "WiFi connected: %s (IP %s)\n",
                          wifi_->ssid(), wifi_->ipString());
        }
        break;
    case WifiEvent::Disconnected:
        console_->println("WiFi: disconnected");
        break;
    case WifiEvent::Error:
        if (wifi_) {
            consolePrintf(*console_, "WiFi: connection error - %s\n", wifi_->lastError());
        } else {
            console_->println("WiFi: connection error");
        }
        break;
    }
}

#pragma once
#include <WebServer.h>
#include "../core/EventBus.h"
#include "../core/IConsole.h"
#include "../wifi/IWifiDriver.h"

class WifiProvision;

class WebServerController : public IEventObserver {
public:
    WebServerController(IConsole* console, IWifiDriver* wifi, WifiProvision* provision);
    void begin();
    void tick();
    void onWifiEvent(const WifiEvent& e) override;
private:
    WebServer server_;
    IConsole* console_;
    IWifiDriver* wifi_;
    WifiProvision* provision_;
    bool started_;
    String mode_;
    String color_;
    int monoIndex_;
    void start();
    void handleRoot();
    void handleLed();
    void handleStatus();
    void handleWifiGet();
    void handleWifiPost();
    void handleWifiScan();
    void handleWifiSmartConfig();
    void handleWifiReset();
    void handleNotFound();
};

#pragma once
#include "../core/EventBus.h"
#include "../core/IConsole.h"
#include "IWifiDriver.h"

class WifiController : public IEventObserver {
public:
    WifiController(IWifiDriver* wifi, IConsole* console);
    void onWifiEvent(const WifiEvent& e) override;
private:
    IWifiDriver* wifi_;
    IConsole* console_;
};

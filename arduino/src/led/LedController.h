#pragma once
#include <mutex>
#include <stdint.h>
#include "ILedDriver.h"
#include "LedState.h"
#include "../core/EventBus.h"
#include "../core/IConsole.h"

class LedController : public IEventObserver {
public:
    LedController(ILedDriver* driver, IConsole* console);
    void init();
    void update();
    void onLedEvent(const LedEvent& e) override;
    const char* stateName() const;
    bool enabled() const;
    const char* mode() const;
    uint32_t color() const;
    uint8_t bright() const;
    uint8_t speed() const;
private:
    void setState(LedState* s);
    void cycle();
    LedContext ctx_;
    IConsole* console_;
    LedState* state_;
    LedState* lastActive_;
    BreathState breath_;
    SolidState solid_;
    OffState off_;
    bool enabled_;
    bool cycling_;
    uint16_t paletteIndex_;
    unsigned long lastUpdate_;
    mutable std::recursive_mutex mux_;
};

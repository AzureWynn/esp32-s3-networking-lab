#pragma once
#include <stdint.h>
#include "ILedDriver.h"

struct LedContext {
    ILedDriver& driver;
    uint8_t bright;
    uint8_t speed;
    uint16_t hue;
    uint32_t step;
    uint8_t r, g, b;
    LedContext(ILedDriver& d);
};

void hsv2rgb(uint32_t h, uint32_t s, uint32_t v, uint8_t* r, uint8_t* g, uint8_t* b);

class LedState {
public:
    virtual ~LedState() {}
    virtual const char* name() const = 0;
    virtual void update(LedContext& ctx) = 0;
};

class BreathState : public LedState {
public:
    const char* name() const override;
    void update(LedContext& ctx) override;
};

class SolidState : public LedState {
public:
    const char* name() const override;
    void update(LedContext& ctx) override;
};

class OffState : public LedState {
public:
    const char* name() const override;
    void update(LedContext& ctx) override;
};

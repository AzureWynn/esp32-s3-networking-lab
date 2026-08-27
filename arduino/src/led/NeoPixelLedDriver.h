#pragma once
#include <stdint.h>
#include "ILedDriver.h"

class NeoPixelLedDriver : public ILedDriver {
public:
    NeoPixelLedDriver(uint16_t pixels, uint8_t pin);
    ~NeoPixelLedDriver();
    void init() override;
    void setColor(uint8_t r, uint8_t g, uint8_t b) override;
    void setBrightness(uint8_t pct) override;
    void clear() override;
    void show() override;
private:
    struct Impl;
    Impl* p_;
};

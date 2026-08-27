#pragma once
#include <stdint.h>

class ILedDriver {
public:
    virtual ~ILedDriver() {}
    virtual void init() = 0;
    virtual void setColor(uint8_t r, uint8_t g, uint8_t b) = 0;
    virtual void setBrightness(uint8_t pct) = 0;
    virtual void clear() = 0;
    virtual void show() = 0;
};

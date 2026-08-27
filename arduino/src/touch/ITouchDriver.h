#pragma once
#include <stdint.h>

class ITouchDriver {
public:
    virtual ~ITouchDriver() {}
    virtual bool begin() = 0;
    virtual bool calibrate() = 0;
    virtual bool tick() = 0;
    virtual void suppress(uint16_t ms) = 0;
    virtual void getStatus(uint16_t& raw, uint16_t& baseline, uint16_t& threshold, bool& touched) = 0;
};

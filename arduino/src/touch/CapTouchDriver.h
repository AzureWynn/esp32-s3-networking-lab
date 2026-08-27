#pragma once
#include <stdint.h>
#include "ITouchDriver.h"
#include "../core/app_config.h"

class CapTouchDriver : public ITouchDriver {
public:
    CapTouchDriver(uint8_t pin, uint16_t thresholdPct = 60);
    bool begin() override;
    bool calibrate() override;
    bool tick() override;
    void suppress(uint16_t ms) override;
    void getStatus(uint16_t& raw, uint16_t& baseline, uint16_t& threshold, bool& touched) override;
private:
    uint8_t pin_;
    uint16_t thresholdPct_;
    uint16_t baseline_;
    bool wasTouched_;
    bool inLow_;
    unsigned long startMs_;
    unsigned long suppressUntilMs_;
    unsigned long lowSinceMs_;
};

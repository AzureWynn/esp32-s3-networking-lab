#include "CapTouchDriver.h"
#include <Arduino.h>
#include "esp32-hal-touch.h"

CapTouchDriver::CapTouchDriver(uint8_t pin, uint16_t thresholdPct)
    : pin_(pin), thresholdPct_(thresholdPct), baseline_(0), wasTouched_(false),
      inLow_(false), startMs_(0), suppressUntilMs_(0), lowSinceMs_(0)
{
}

bool CapTouchDriver::begin()
{
    pinMode(pin_, INPUT);
    touchSetCycles(0x1000, 0x1000);
    bool ok = calibrate();
    startMs_ = millis();
    suppressUntilMs_ = 0;
    return ok;
}

bool CapTouchDriver::calibrate()
{
    const int N = 32;
    uint32_t sum = 0;
    for (int i = 0; i < N; i++) {
        sum += (uint16_t)touchRead(pin_);
        delay(5);
    }
    baseline_ = sum / N;
    wasTouched_ = false;
    inLow_ = false;
    lowSinceMs_ = 0;
    return true;
}

void CapTouchDriver::suppress(uint16_t ms)
{
    unsigned long until = millis() + ms;
    if (until > suppressUntilMs_) suppressUntilMs_ = until;
}

bool CapTouchDriver::tick()
{
    if (millis() - startMs_ < APP_TOUCH_SETTLE_MS) return false;
    if (millis() < suppressUntilMs_) {
        inLow_ = false;
        lowSinceMs_ = 0;
        return false;
    }

    uint16_t raw = (uint16_t)touchRead(pin_);
    uint16_t threshold = (uint16_t)(baseline_ * thresholdPct_ / 100u);
    bool nowLow = raw < threshold;

    if (!nowLow) {
        if (raw > 0) baseline_ = (uint16_t)(((uint32_t)baseline_ * 511u + raw) / 512u);
        wasTouched_ = false;
        inLow_ = false;
        lowSinceMs_ = 0;
        return false;
    }

    if (!inLow_) {
        inLow_ = true;
        lowSinceMs_ = millis();
        return false;
    }
    if (wasTouched_) return false;
    if (millis() - lowSinceMs_ < APP_TOUCH_HOLD_MS) return false;

    wasTouched_ = true;
    return true;
}

void CapTouchDriver::getStatus(uint16_t& raw, uint16_t& baseline, uint16_t& threshold, bool& touched)
{
    raw = (uint16_t)touchRead(pin_);
    baseline = baseline_;
    threshold = (uint16_t)(baseline_ * thresholdPct_ / 100u);
    touched = raw < threshold;
}

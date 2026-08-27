#pragma once
#include <stdint.h>
#include "ILedDriver.h"

enum LedDriverType { LED_DRIVER_NEO_PIXEL };

class LedDriverFactory {
public:
    static ILedDriver* create(LedDriverType type, uint8_t pin);
};

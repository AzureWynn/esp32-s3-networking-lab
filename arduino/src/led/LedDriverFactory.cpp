#include "LedDriverFactory.h"
#include "NeoPixelLedDriver.h"
#include <stdlib.h>
#include "../core/app_config.h"

ILedDriver* LedDriverFactory::create(LedDriverType type, uint8_t pin)
{
    switch (type) {
    case LED_DRIVER_NEO_PIXEL:
        return new NeoPixelLedDriver(APP_LED_PIXELS, pin);
    }
    return NULL;
}

#include <Arduino.h>
#include "app/Device.h"

void setup()
{
    Device::instance().begin();
}

void loop()
{
    Device::instance().loop();
}

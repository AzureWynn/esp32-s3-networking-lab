#pragma once
#include <Arduino.h>

class NaptBridge {
public:
    static bool begin();
    static void tick();
    static bool enabled();
private:
    static bool apEnabled_;
};

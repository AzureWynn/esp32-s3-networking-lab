#include "Console.h"
#include <Arduino.h>
#include "../core/app_config.h"

void SerialConsole::begin()
{
    Serial.begin(APP_SERIAL_BAUD);
    while (!Serial && millis() < 2000) {}
}

void SerialConsole::print(const char* s)
{
    std::lock_guard<std::recursive_mutex> lk(outMux_);
    for (const char* p = s; *p; p++) {
        if (*p == '\n') {
            Serial.write('\r');
            Serial.write('\n');
        } else {
            Serial.write(*p);
        }
    }
}

void SerialConsole::printChar(char c)
{
    std::lock_guard<std::recursive_mutex> lk(outMux_);
    if (c == '\n') {
        Serial.write('\r');
        Serial.write('\n');
    } else {
        Serial.write(c);
    }
}

void SerialConsole::println()
{
    std::lock_guard<std::recursive_mutex> lk(outMux_);
    Serial.write('\r');
    Serial.write('\n');
}

void SerialConsole::println(const char* s)
{
    print(s);
    println();
}

void SerialConsole::flush()
{
    std::lock_guard<std::recursive_mutex> lk(outMux_);
    Serial.flush();
}

bool SerialConsole::available()
{
    return Serial.available() > 0;
}

int SerialConsole::read()
{
    return Serial.read();
}

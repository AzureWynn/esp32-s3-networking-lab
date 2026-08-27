#pragma once
#include "../core/IConsole.h"

class SystemInfo {
public:
    static void print(IConsole& c);
    static void printMem(IConsole& c);
    static void printUptime(IConsole& c);
};

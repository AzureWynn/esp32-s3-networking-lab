#pragma once
#include <stdarg.h>
#include <stdio.h>
#include "IConsole.h"

static inline void consolePrintf(IConsole& c, const char* fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    c.print(buf);
}

#pragma once

class IConsole {
public:
    virtual ~IConsole() {}
    virtual void begin() = 0;
    virtual void print(const char* s) = 0;
    virtual void printChar(char c) = 0;
    virtual void println() = 0;
    virtual void println(const char* s) = 0;
    virtual void flush() = 0;
    virtual bool available() = 0;
    virtual int read() = 0;
};

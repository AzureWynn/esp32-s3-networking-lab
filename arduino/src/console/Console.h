#pragma once
#include <mutex>
#include "../core/IConsole.h"

class SerialConsole : public IConsole {
public:
    void begin() override;
    void print(const char* s) override;
    void printChar(char c) override;
    void println() override;
    void println(const char* s) override;
    void flush() override;
    bool available() override;
    int read() override;
private:
    std::recursive_mutex outMux_;
};

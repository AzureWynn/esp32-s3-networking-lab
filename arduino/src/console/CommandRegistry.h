#pragma once
#include "Command.h"

class CommandRegistry {
public:
    CommandRegistry(AppContext& ctx);
    void run(char* line);
private:
    const Command* find(const char* name) const;
    AppContext& ctx_;
};

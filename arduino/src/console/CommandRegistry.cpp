#include "CommandRegistry.h"
#include "Commands.h"
#include <string.h>
#include "../core/ConsoleUtil.h"

CommandRegistry::CommandRegistry(AppContext& ctx) : ctx_(ctx) {}

const Command* CommandRegistry::find(const char* name) const
{
    for (int i = 0; i < g_commandCount; i++) {
        if (strcmp(name, g_commands[i].name) == 0) {
            return &g_commands[i];
        }
    }
    return NULL;
}

void CommandRegistry::run(char* line)
{
    char* argv[16];
    int argc = 0;
    char* tok = strtok(line, " \t\r\n");
    while (tok && argc < 16) {
        argv[argc++] = tok;
        tok = strtok(NULL, " \t\r\n");
    }
    if (argc == 0) return;

    const Command* cmd = find(argv[0]);
    if (!cmd) {
        consolePrintf(ctx_.console, "Unknown command: %s (try 'help')\n", argv[0]);
        return;
    }
    cmd->handler(ctx_, argc, argv);
}

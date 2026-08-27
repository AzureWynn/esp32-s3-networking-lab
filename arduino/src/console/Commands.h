#pragma once
#include "Command.h"

extern const Command g_commands[];
extern const int g_commandCount;

void cmdHelp(AppContext& ctx, int argc, char** argv);
void cmdLs(AppContext& ctx, int argc, char** argv);
void cmdCat(AppContext& ctx, int argc, char** argv);
void cmdWrite(AppContext& ctx, int argc, char** argv);
void cmdRm(AppContext& ctx, int argc, char** argv);
void cmdDf(AppContext& ctx, int argc, char** argv);
void cmdInfo(AppContext& ctx, int argc, char** argv);
void cmdUptime(AppContext& ctx, int argc, char** argv);
void cmdMem(AppContext& ctx, int argc, char** argv);
void cmdFree(AppContext& ctx, int argc, char** argv);
void cmdLed(AppContext& ctx, int argc, char** argv);
void cmdGpio(AppContext& ctx, int argc, char** argv);
void cmdEcho(AppContext& ctx, int argc, char** argv);
void cmdCls(AppContext& ctx, int argc, char** argv);
void cmdRestart(AppContext& ctx, int argc, char** argv);
void cmdTouch(AppContext& ctx, int argc, char** argv);
void cmdWifi(AppContext& ctx, int argc, char** argv);
void cmdMqtt(AppContext& ctx, int argc, char** argv);
void cmdDht(AppContext& ctx, int argc, char** argv);

#pragma once
#include "types.h"
struct BoardInfo { u32 revision,serialLow,serialHigh;const char* model;bool supported; };
u32 PlatformNow();
u64 PlatformNow64();
BoardInfo PlatformBoard();
void ConsoleInit();
void ConsoleLine(const char*);
void PlatformInit();
void PlatformPrepareWifi(const BoardInfo&);
bool PlatformIndicatorBegin(const BoardInfo&);
[[noreturn]] void PlatformCompleteAndHalt();

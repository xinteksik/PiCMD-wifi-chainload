#pragma once
#include "types.h"
enum class LedBackend { None, Gpio, VirtualGpio };
struct LedProfile { LedBackend backend;u8 pin;bool activeLow; };
LedProfile IndicatorForBoard(u32 revision);
bool IndicatorLevel(const LedProfile&,bool illuminated);

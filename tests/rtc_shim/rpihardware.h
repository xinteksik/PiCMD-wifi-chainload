#pragma once
#include "types.h"
#define ARM_SYSTIMER_CLO 0x3004u
extern u32 rtcTestMicros;
static inline u32 read32(unsigned){return rtcTestMicros;}

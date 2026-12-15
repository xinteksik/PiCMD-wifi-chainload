#pragma once
#include "types.h"
#define ARM_SYSTIMER_CLO 0x3004u
u32 read32(unsigned);
void delay_us(u32);

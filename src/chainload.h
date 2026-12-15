#pragma once
#include "types.h"
// First profile: AArch32 raw image linked at 31 MiB, primary core only.
constexpr u32 ChainTarget=0x01f00000,ChainStage=0x04000000,ChainMax=0x01000000;
bool ChainImageValid(const u8* header,u32 size,u32 armBase,u32 armSize);
bool ChainPrepare(const char* rootPath,const char** error);
u32 ChainSize();
u32 ChainCrc();
bool ChainVerify();
[[noreturn]] void ChainEnter();

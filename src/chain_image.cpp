#include "chainload.h"
bool ChainImageValid(const u8* h,u32 size,u32 base,u32 ram) {
    if(!h||size<64||size>ChainMax||(size&3)||base!=0||ram<ChainStage+size)return false;
    // Match PiCMD's ARM vector table: ldr pc,[pc,#24] + absolute reset vector.
    // This is a profile guard, not a proof of compatibility or authenticity.
    u32 instruction=h[0]|((u32)h[1]<<8)|((u32)h[2]<<16)|((u32)h[3]<<24);
    u32 reset=h[32]|((u32)h[33]<<8)|((u32)h[34]<<16)|((u32)h[35]<<24);
    return instruction==0xe59ff018 && !(reset&3) && reset>=ChainTarget+64 && reset<ChainTarget+size;
}

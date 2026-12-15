#pragma once
#include "types.h"
struct RadioProfile {
    const char* firmwareBase;
    u16 chipId,revision;
    bool externalClm;
};
// At most two candidate images are preloaded while SD is still accessible.
// Board revision must use the new-style encoding (bit 23 set).
const RadioProfile* RadioCandidate(u32 boardRevision,unsigned index);
const RadioProfile* RadioMatch(u32 boardRevision,u16 chipId,u16 chipRevision);

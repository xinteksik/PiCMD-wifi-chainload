// SPDX-License-Identifier: GPL-3.0-or-later
#include "radio_profile.h"
#include "brcm_chip.h"
static const RadioProfile pi3b={"brcmfmac43430-sdio",BRCM_CHIP_ID_43430,1,true};
static const RadioProfile pi3plus={"brcmfmac43455-sdio",BRCM_CHIP_ID_4345,6,true};
// Zero 2 W radios both identify as 43430. Revision, plus the board model,
// distinguishes SYN43436S (rev 1) from SYN43436P (rev 2).
// 43436S firmware includes regulatory data and has no separate CLM file.
static const RadioProfile zero2s={"brcmfmac43436s-sdio",BRCM_CHIP_ID_43430,1,false};
static const RadioProfile zero2p={"brcmfmac43436-sdio",BRCM_CHIP_ID_43430,2,true};
const RadioProfile* RadioCandidate(u32 revision,unsigned index) {
    if(!(revision&(1u<<23)))return 0;
    switch((revision>>4)&255) {
    case 8:return index==0?&pi3b:0;
    case 13:case 14:return index==0?&pi3plus:0;
    case 18:return index==0?&zero2s:index==1?&zero2p:0;
    // Zero W is intentionally deferred. Its ARMv6 platform needs a separate build.
    default:return 0;
    }
}
const RadioProfile* RadioMatch(u32 revision,u16 chipId,u16 chipRevision) {
    for(unsigned i=0;i<2;++i) {
        const RadioProfile* candidate=RadioCandidate(revision,i);
        if(candidate&&candidate->chipId==chipId&&candidate->revision==chipRevision)return candidate;
    }
    return 0;
}

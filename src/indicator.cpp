// SPDX-License-Identifier: GPL-3.0-or-later
#include "indicator.h"
LedProfile IndicatorForBoard(u32 revision) {
    if(revision&(1u<<23))switch((revision>>4)&255) {
    case 8:return {LedBackend::VirtualGpio,0,false}; // Pi 3B ACT via firmware
    case 13:case 14:return {LedBackend::Gpio,29,false}; // Pi 3B+ / 3A+
    case 18:return {LedBackend::Gpio,29,true}; // Zero 2 W (opposite polarity)
    }
    return {LedBackend::None,0,false};
}
bool IndicatorLevel(const LedProfile& p,bool illuminated){return illuminated!=p.activeLow;}

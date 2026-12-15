// SPDX-License-Identifier: GPL-3.0-or-later
// NVRAM packing derived from radius75/PiCMD src/main.cpp.
#include "firmware.h"
#include <string.h>
u32 PackWifiNvram(u8* data,u32 length,u32 capacity) {
    if(!data||length>capacity)return 0;
    u32 out=0,start=0;
    for(u32 i=0;i<=length;++i)if(i==length||data[i]=='\n'||data[i]=='\r') {
        u32 first=start,last=i;
        while(first<last&&(data[first]==' '||data[first]=='\t'))++first;
        while(last>first&&(data[last-1]==' '||data[last-1]=='\t'))--last;
        if(first<last&&data[first]!='#') {
            u32 n=last-first;if(n>capacity-out||capacity-out-n<6)return 0;
            memmove(data+out,data+first,n);out+=n;data[out++]=0;
        }
        start=i+1;
    }
    if(capacity-out<6)return 0;
    data[out++]=0;while(out&3)data[out++]=0;
    u32 words=out/4,token=(words&65535)|((~words&65535)<<16);
    for(unsigned i=0;i<4;++i)data[out++]=(u8)(token>>(i*8));
    return out;
}
u32 Crc32(const u8* p,u32 n) {
    u32 crc=~0u;
    while(n--){crc^=*p++;for(unsigned i=0;i<8;++i)crc=(crc>>1)^(0xedb88320u&(0u-(crc&1)));}
    return ~crc;
}

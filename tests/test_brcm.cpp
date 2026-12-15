// Firmware bootstrap regression with a simulated SDIO backplane.
// Models core reset registers, window selection and clock CSR operations.
#include "brcm_chip.h"
#include "wifi_sdio.h"
#include <map>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned checks;
#define CHECK(x) do{++checks;if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static std::map<u32,u32> registers;
static u32 windowBase,ticks;
static bool failClear,failFunction2;
static unsigned releases;
static u32 bankSizes[4];
u32 read32(unsigned){return ticks+=10;}
void delay_us(u32 n){ticks+=n;}
const char* WifiSdio_LastError(){return "injected SDIO failure";}
bool WifiSdio_Cmd52(bool write,u8 function,u32 address,u8 value,u8* out) {
    CHECK(function==1);
    if(write&&address>=0x1000a&&address<=0x1000c) {
        unsigned shift=(address-0x1000a)*8+8;
        windowBase=(windowBase&~(255u<<shift))|((u32)value<<shift);
    }
    if(failClear&&write&&address==0x1000e&&value==0)return false;
    if(out)*out=address==0x1000e?0xc0:value;
    return true;
}
bool WifiSdio_Cmd53(bool write,u8 function,u32 address,bool increment,u8* data,u32 length) {
    CHECK(function==1&&increment&&length==4);
    u32 absolute=windowBase|(address&0x7fff);
    if(write) {
        u32 value=data[0]|((u32)data[1]<<8)|((u32)data[2]<<16)|((u32)data[3]<<24);
        registers[absolute]=value;
        if((absolute&0xfff)==0x800&&value==0)++releases;
    }else {
        u32 value=registers[absolute];
        if(absolute==0x18004040){u32 bank=registers[0x18004010];CHECK(bank<4);value=bankSizes[bank];}
        for(unsigned i=0;i<4;++i)data[i]=(u8)(value>>(i*8));
    }
    return true;
}
bool WifiSdio_EnableFunction(u8 function,u32){CHECK(function==2);return !failFunction2;}
static BrcmChipInfo Setup(u16 id,u16 rev) {
    registers.clear();windowBase=ticks=0;failClear=failFunction2=false;releases=0;
    registers[0x18000000]=id|((u32)rev<<16);
    registers[0x18004000]=4u<<4;
    for(unsigned i=0;i<4;++i)bankSizes[i]=15; // four 128 KiB banks
    BrcmChipInfo chip={};CHECK(BrcmChip_Identify(chip));CHECK(chip.chipId==id&&chip.revision==rev);return chip;
}
int main() {
    const u8 vector[]={0x12,0x34,0x56,0x78};
    for(unsigned variant=0;variant<3;++variant) {
        u16 id=variant==2?BRCM_CHIP_ID_4345:BRCM_CHIP_ID_43430;
        u16 rev=variant==2?6:(u16)(variant+1);
        BrcmChipInfo chip=Setup(id,rev);
        CHECK(BrcmChip_SetPassive(chip));CHECK(BrcmChip_StartFirmware(chip,vector));
        CHECK(!strcmp(BrcmChip_LastStage(),"firmware started"));CHECK(releases>0);
        CHECK(registers[chip.sdioCoreBase+0x48]==(4u<<16));
        CHECK(registers[id==BRCM_CHIP_ID_43430?chip.ramBase:0]==0x78563412u);
        chip=Setup(id,rev);failClear=true;
        CHECK(!BrcmChip_StartFirmware(chip,vector));CHECK(!strcmp(BrcmChip_LastStage(),"clear clock CSR"));
        CHECK(!strcmp(BrcmChip_LastError(),"injected SDIO failure"));
        chip=Setup(id,rev);failFunction2=true;
        CHECK(!BrcmChip_StartFirmware(chip,vector));CHECK(!strcmp(BrcmChip_LastStage(),"enable function 2"));
    }
    BrcmChipInfo chip=Setup(BRCM_CHIP_ID_43430,2);
    CHECK(BrcmChip_SetPassive(chip));CHECK(BrcmChip_ReadSocramSize(chip));CHECK(chip.ramSize==512*1024);
    CHECK(registers[0x18004010]==3);
    bankSizes[3]=7;CHECK(BrcmChip_ReadSocramSize(chip));CHECK(chip.ramSize==448*1024);
    registers[0x18004000]=0;CHECK(!BrcmChip_ReadSocramSize(chip));CHECK(!strcmp(BrcmChip_LastError(),"SOCRAM reports zero banks"));
    registers[0x18004000]=4u<<4;for(unsigned i=0;i<4;++i)bankSizes[i]=127;
    CHECK(!BrcmChip_ReadSocramSize(chip));CHECK(!strcmp(BrcmChip_LastError(),"unexpected SOCRAM size"));
    registers[0x18000000]=BRCM_CHIP_ID_43430|(3u<<16);CHECK(!BrcmChip_Identify(chip));CHECK(chip.revision==3&&chip.chipId==BRCM_CHIP_ID_43430);
    printf("PASS: %u firmware bootstrap checks (BCM43430 and BCM43455)\n",checks);
}

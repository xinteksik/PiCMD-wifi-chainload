#include "chainload.h"
#include "firmware.h"
#include "ff.h"
#include "rpihardware.h"
#include <stdio.h>
#include <string.h>
extern "C" const u8 chain_stub_start[],chain_stub_end[];
static u32 imageSize,imageCrc;
u32 ChainSize(){return imageSize;}
u32 ChainCrc(){return imageCrc;}
bool ChainVerify(){return imageSize&&Crc32((const u8*)ChainStage,imageSize)==imageCrc&&!memcmp((const void*)0x00800000,chain_stub_start,chain_stub_end-chain_stub_start);}
bool ChainPrepare(const char* rootPath,const char** error) {
    *error="invalid target image";imageSize=0;imageCrc=0;
    RPI_PropertyInit();RPI_PropertyAddTag(TAG_GET_ARM_MEMORY);RPI_PropertyProcess();
    rpi_mailbox_property_t* p=RPI_PropertyGet(TAG_GET_ARM_MEMORY);
    if(!p||p->byte_length<8){*error="ARM memory query failed";return false;}
    u32 base=p->data.buffer_32[0],ram=p->data.buffer_32[1];
    char path[80];snprintf(path,sizeof(path),"SD:%s",rootPath);
    FILINFO info;FIL file;
    if(f_stat(path,&info)!=FR_OK||(info.fattrib&AM_DIR)){*error="target missing or not a file";return false;}
    if(info.fsize<64||info.fsize>ChainMax||(info.fsize&3)||base||ram<ChainStage+info.fsize){*error="target size/alignment or ARM RAM invalid";return false;}
    if(f_open(&file,path,FA_READ)!=FR_OK){*error="target open failed";return false;}
    UINT count=0;bool ok=f_read(&file,(void*)ChainStage,info.fsize,&count)==FR_OK&&count==info.fsize;
    if(f_close(&file)!=FR_OK)ok=false;
    if(!ok){*error="target read/close failed";return false;}
    if(!ChainImageValid((const u8*)ChainStage,info.fsize,base,ram)){*error="not a supported PiCMD ARM32 vector image at 0x01F00000";return false;}
    u32 stubSize=(u32)(chain_stub_end-chain_stub_start);
    if(!stubSize||stubSize>4096){*error="invalid trampoline size";return false;}
    memcpy((void*)0x00800000,chain_stub_start,stubSize);
    // Publish relocated instructions to PoU before executing the trampoline.
    for(u32 a=0x00800000;a<0x00800000+stubSize;a+=64)asm volatile("mcr p15,0,%0,c7,c10,1"::"r"(a):"memory");
    asm volatile("dsb sy\n mov r0,#0\n mcr p15,0,r0,c7,c5,0\n dsb sy\n isb":::"r0","memory");
    imageSize=info.fsize;imageCrc=Crc32((const u8*)ChainStage,imageSize);return true;
}
[[noreturn]] void ChainEnter() {
    // Synchronous PIO SD driver has no outstanding transfer after close/unmount.
    asm volatile("cpsid if":::"memory");
    *(volatile u32*)0x3f00b21c=0xffffffff; // disable basic/GPU interrupts
    *(volatile u32*)0x3f00b220=0xffffffff;
    *(volatile u32*)0x3f00b224=0xffffffff;
    *(volatile u32*)0x3f300034=0; // EMMC interrupt mask
    *(volatile u32*)0x3f300038=0; // EMMC interrupt enable
    *(volatile u32*)0x40000040=0; // core 0 timer IRQ routing
    *(volatile u32*)0x40000050=0; // core 0 mailbox IRQ routing
    u32 zero=0;asm volatile("mcr p15,0,%0,c14,c2,1\n mcr p15,0,%0,c14,c3,1\n dsb sy"::"r"(zero):"memory");
    ((void(*)(u32,u32,u32))0x00800000)(ChainStage,imageSize,ChainTarget);
    for(;;)asm volatile("wfi");
}

// Separate second-stage kernel: no NTP, no association, fresh SD initialization.
#include "platform.h"
#include "rtc_fatfs.h"
#include "diskio.h"
#include "ff.h"
#include "build_info.h"
#include <stdio.h>
#include <string.h>
static CEMMCDevice sd;
static FATFS filesystem;
static void Stop(const char* message){ConsoleLine(message);printf("%s\r\n",message);for(;;)asm volatile("wfi");}
extern "C" void kernel_main(unsigned,unsigned,unsigned) {
    PlatformInit();ConsoleInit();BoardInfo board=PlatformBoard();PlatformIndicatorBegin(board);
    ConsoleLine("CHAIN PROBE: SECOND KERNEL STARTED");
    ConsoleLine(POC_BUILD_ID);
    if(!sd.Initialize())Stop("CHAIN FAIL: SD initialize");
    disk_setEMM(&sd);if(f_mount(&filesystem,"SD:",1)!=FR_OK)Stop("CHAIN FAIL: mount");
    char time[24]={};u32 length=0;
    if(FatfsRtcOps().read("/PICMD-RTC.TXT",time,23,&length)!=RtcRead::Ok||!ParseRtcLine(time,length))Stop("CHAIN FAIL: RTC file missing or invalid");
    time[23]=0;ConsoleLine(time);
    char output[512];int size=snprintf(output,sizeof(output),
        "CHAIN_PROBE_PASS\r\nbuild=%s\r\nmodel=%s\r\nrevision=%08lx\r\nSD_REINITIALIZED=YES\r\nRTC_VALID=YES\r\ntime=%s",
        POC_BUILD_ID,board.model,(unsigned long)board.revision,time);
    FIL file;if(f_open(&file,"SD:/CHAIN-OK.TXT",FA_WRITE|FA_CREATE_ALWAYS)!=FR_OK)Stop("CHAIN FAIL: marker open");
    UINT written=0;bool ok=f_write(&file,output,size,&written)==FR_OK&&written==(UINT)size;
    if(f_sync(&file)!=FR_OK)ok=false;
    if(f_close(&file)!=FR_OK)ok=false;
    if(!ok)Stop("CHAIN FAIL: marker save");
    // Read back the evidence before emitting the completion signal.
    if(f_open(&file,"SD:/CHAIN-OK.TXT",FA_READ)!=FR_OK)Stop("CHAIN FAIL: marker readback");
    char check[512];UINT got=0;ok=f_read(&file,check,sizeof(check),&got)==FR_OK&&got==(UINT)size&&!memcmp(output,check,size);
    if(f_close(&file)!=FR_OK)ok=false;
    if(!ok)Stop("CHAIN FAIL: marker mismatch");
    if(f_mount(0,"SD:",0)!=FR_OK)Stop("CHAIN FAIL: unmount");
    ConsoleLine("CHAIN PASS: marker saved, safe to remove power");
    PlatformCompleteAndHalt();
}

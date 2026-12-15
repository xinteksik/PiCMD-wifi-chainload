// Real FatFs integration on an in-memory FAT16 volume. No host files are touched.
#include "rtc_fatfs.h"
#include "boot_config.h"
#include "result_files.h"
#include "ff.h"
#include "diskio.h"
#include "reference/picmd-rtc/rtc72421.h"
#include <vector>
#include <cstring>
#include <cstdio>
#include <cstdlib>
static unsigned checks;
static unsigned reads,writes;
u32 rtcTestMicros;
struct PiCMDTestDrive {RTC72421 rtc;};
static PiCMDTestDrive piCMDHD;
#include "reference/picmd-rtc/load_rtc.inc"
#define CHECK(x) do{++checks;if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static std::vector<BYTE> card(32768*512);
static void Put16(unsigned p,unsigned n){card[p]=(BYTE)n;card[p+1]=(BYTE)(n>>8);}
static void Put32(unsigned p,u32 n){for(unsigned i=0;i<4;++i)card[p+i]=(BYTE)(n>>(8*i));}
extern "C" DSTATUS disk_initialize(BYTE drive){return drive?STA_NOINIT:0;}
extern "C" DSTATUS disk_status(BYTE drive){return disk_initialize(drive);}
extern "C" DRESULT disk_read(BYTE drive,BYTE* out,DWORD sector,UINT count) {
    ++reads;
    size_t off=(size_t)sector*512,n=(size_t)count*512;
    if(drive||off>card.size()||n>card.size()-off)return RES_ERROR;
    memcpy(out,card.data()+off,n);return RES_OK;
}
extern "C" DRESULT disk_write(BYTE drive,const BYTE* in,DWORD sector,UINT count) {
    ++writes;
    size_t off=(size_t)sector*512,n=(size_t)count*512;
    if(drive||off>card.size()||n>card.size()-off)return RES_ERROR;
    memcpy(card.data()+off,in,n);return RES_OK;
}
extern "C" DRESULT disk_ioctl(BYTE drive,BYTE cmd,void*){return !drive&&cmd==CTRL_SYNC?RES_OK:RES_PARERR;}
static void Format(bool fat32) {
    card.assign((fat32?131072:32768)*512,0);
    if(fat32) {
        card[0]=0xeb;card[1]=0x58;card[2]=0x90;memcpy(card.data()+3,"MSDOS5.0",8);
        Put16(11,512);card[13]=1;Put16(14,32);card[16]=2;card[21]=0xf8;Put16(24,63);Put16(26,255);
        Put32(32,131072);Put32(36,1024);Put32(44,2);Put16(48,1);Put16(50,6);
        card[64]=0x80;card[66]=0x29;memcpy(card.data()+71,"RTCTEST    ",11);memcpy(card.data()+82,"FAT32   ",8);card[510]=0x55;card[511]=0xaa;
        memcpy(card.data()+6*512,card.data(),512);
        Put32(512,0x41615252);Put32(512+484,0x61417272);Put32(512+488,128991);Put32(512+492,3);Put32(512+508,0xaa550000);
        memcpy(card.data()+7*512,card.data()+512,512);
        for(unsigned sector:{32u,1056u}){Put32(sector*512,0x0ffffff8);Put32(sector*512+4,0x0fffffff);Put32(sector*512+8,0x0fffffff);}
        return;
    }
    card[0]=0xeb;card[1]=0x3c;card[2]=0x90;memcpy(card.data()+3,"MSDOS5.0",8);
    Put16(11,512);card[13]=4;Put16(14,1);card[16]=2;Put16(17,512);Put16(19,32768);card[21]=0xf8;Put16(22,32);Put16(24,63);Put16(26,255);
    card[36]=0x80;card[38]=0x29;memcpy(card.data()+43,"RTCTEST    ",11);memcpy(card.data()+54,"FAT16   ",8);card[510]=0x55;card[511]=0xaa;
    for(unsigned sector:{1u,33u}){Put16(sector*512,0xfff8);Put16(sector*512+2,0xffff);}
}
static void Add(const char* path,const char* text) {
    FIL f;UINT n;CHECK(f_open(&f,path,FA_CREATE_ALWAYS|FA_WRITE)==FR_OK);CHECK(f_write(&f,text,(UINT)strlen(text),&n)==FR_OK&&n==strlen(text));CHECK(f_close(&f)==FR_OK);
}
static void TestVolume(bool fat32) {
    Format(fat32);FATFS fs={};CHECK(f_mount(&fs,"SD:",1)==FR_OK);
    const char* oldLine="2026-12-15 13:00:00 2\r\n";
    const char* newLine="2026-12-15 14:03:08 2\r\n";
    BootConfig config;char error[160];
    CHECK(ParseBootConfig("ConfigVersion=1\nWriteResults=0\nWiFiEnabled=0",config,error,sizeof(error)));
    ResultFiles results;
    unsigned beforeReads=reads,beforeWrites=writes;
    std::vector<BYTE> unchanged=card;
    CHECK(results.Begin(config.writeResults));
    CHECK(!results.Enabled()&&!results.Path()[0]);
    CHECK(results.SaveSummary("{\"status\":\"RUNNING\"}",20,true));
    CHECK(results.StorageCheck("before.txt","before"));
    CHECK(reads==beforeReads&&writes==beforeWrites&&card==unchanged);
    CHECK(ReplaceRtcFile(FatfsRtcOps(),"/PICMD-RTC.TXT",oldLine,23).ok);
    // RTC has its own writes: compare only diagnostic calls separately below.
    FILINFO info;CHECK(f_stat("SD:/results",&info)==FR_NO_FILE);
    beforeReads=reads;beforeWrites=writes;unchanged=card;
    CHECK(results.SaveSummary("{}",2,false));
    CHECK(results.StorageCheck("after.txt","after"));
    CHECK(reads==beforeReads&&writes==beforeWrites&&card==unchanged);
    CHECK(ParseBootConfig("ConfigVersion=1\nWiFiEnabled=0",config,error,sizeof(error)));
    CHECK(results.Begin(config.writeResults));CHECK(results.Enabled());
    CHECK(!strcmp(results.Path(),"SD:/results/00000001"));
    CHECK(results.SaveSummary("{}",2,true));CHECK(results.SaveSummary("{}",2,false));
    CHECK(results.StorageCheck("before.txt","readback before"));
    CHECK(results.StorageCheck("after.txt","readback after"));
    CHECK(f_stat("SD:/results/00000001/summary.json",&info)==FR_OK&&info.fsize==2);
    beforeReads=reads;beforeWrites=writes;unchanged=card;
    CHECK(results.Begin(false));CHECK(results.SaveSummary("changed",7,false));CHECK(results.StorageCheck("before.txt","changed"));
    CHECK(reads==beforeReads&&writes==beforeWrites&&card==unchanged);
    CHECK(f_stat("SD:/results/00000002",&info)==FR_NO_FILE);
    // Existing output is left untouched; no cleanup writes in disabled mode.
    CHECK(results.Begin(true));CHECK(!strcmp(results.Path(),"SD:/results/00000002"));
    CHECK(results.SaveSummary("{}",2,false));CHECK(!results.SaveSummary("{}",2,false));
    Add("SD:/Picmd-rtc.txt",oldLine); // LFN case alias must be found, not duplicated
    const RtcFileOps& ops=FatfsRtcOps();
    CHECK(RecoverRtcFile(ops,"/PICMD-RTC.TXT").previousValid);
    CHECK(ReplaceRtcFile(ops,"/PICMD-RTC.TXT",newLine,23).ok);
    char content[64];u32 n;
    CHECK(ops.read("/PICMD-RTC.TXT",content,sizeof(content),&n)==RtcRead::Ok&&n==23&&!memcmp(content,newLine,23));
    CHECK(ops.read("/PICMD-RTC.TXT.WBB",content,sizeof(content),&n)==RtcRead::Ok&&!memcmp(content,oldLine,23));
    CHECK(f_mount(0,"SD:",0)==FR_OK);CHECK(f_mount(&fs,"SD:",1)==FR_OK);
    CHECK(RecoverRtcFile(ops,"/PICMD-RTC.TXT").previousValid);
    // The actual PR #30 reader + RTC implementation consume our file unchanged.
    rtcTestMicros=0;piCMDHD.rtc.Reset();LoadRtcTime();
    u8 seconds,minutes,hours,day,month,year,weekday;
    piCMDHD.rtc.GetDateTime(seconds,minutes,hours,day,month,year,weekday);
    CHECK(seconds==8&&minutes==3&&hours==14&&day==15&&month==12&&year==26&&weekday==2);
    rtcTestMicros=2000000;piCMDHD.rtc.GetDateTime(seconds,minutes,hours,day,month,year,weekday);CHECK(seconds==10);
    // Exhaust the real FAT allocation table, then verify the old time survives.
    FIL fill;CHECK(f_open(&fill,"SD:/FULL.BIN",FA_CREATE_ALWAYS|FA_WRITE)==FR_OK);
    std::vector<BYTE> block(65536,0);UINT wrote=0;
    do{CHECK(f_write(&fill,block.data(),(UINT)block.size(),&wrote)==FR_OK);}while(wrote==block.size());
    CHECK(f_close(&fill)==FR_OK);
    beforeReads=reads;beforeWrites=writes;
    CHECK(results.Begin(false));CHECK(results.SaveSummary("{}",2,false));CHECK(results.StorageCheck("after.txt","after"));
    CHECK(reads==beforeReads&&writes==beforeWrites);
    RtcStoreResult result=ReplaceRtcFile(ops,"/PICMD-RTC.TXT",oldLine,23);
    CHECK(!result.ok);CHECK(!strcmp(result.error,"TIME_TEMP_WRITE_FAILED"));
    CHECK(ops.read("/PICMD-RTC.TXT",content,sizeof(content),&n)==RtcRead::Ok&&n==23&&!memcmp(content,newLine,23));
    CHECK(RecoverRtcFile(ops,"/PICMD-RTC.TXT").ok);
    CHECK(f_mount(0,"SD:",0)==FR_OK);
}
int main(){TestVolume(false);TestVolume(true);printf("PASS: %u real FAT16/FAT32 + PiCMD PR30 reader/RTC/full-volume checks\n",checks);}

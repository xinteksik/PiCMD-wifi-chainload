#include "boot_config.h"
#include "rtc_file.h"
#include "chainload.h"
#include <map>
#include <string>
#include <cstring>
#include <cstdio>
#include <cstdlib>
static unsigned checks;
#define CHECK(x) do{++checks;if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static const char* path="/PICMD-RTC.TXT";
static const char* temp="/PICMD-RTC.TXT.WBT";
static const char* backup="/PICMD-RTC.TXT.WBB";
static const char* oldLine="2026-12-15 13:00:00 2\r\n";
static const char* newLine="2026-12-15 14:03:08 2\r\n";
static std::map<std::string,std::string> files;
static unsigned io,failAt,mutation,cutAt;
static bool writesBlocked;
struct PowerLoss {};
static bool Failing(){return ++io==failAt;}
static void Changed(){if(++mutation==cutAt)throw PowerLoss();}
static RtcRead Read(const char* p,char* out,u32 cap,u32* n) {
    if(Failing())return RtcRead::Error;
    auto it=files.find(p);*n=0;if(it==files.end())return RtcRead::Missing;
    if(it->second.size()>cap)return RtcRead::TooLarge;
    *n=(u32)it->second.size();memcpy(out,it->second.data(),*n);return RtcRead::Ok;
}
static bool Write(const char* p,const char* text,u32 n) {
    if(files.count(p))return false;
    if(Failing()||writesBlocked){files[p]="partial";return false;}
    files[p]=std::string(text,n);Changed();return true;
}
static bool Remove(const char* p){if(Failing())return false;files.erase(p);Changed();return true;}
static bool Rename(const char* a,const char* b) {
    if(Failing()||!files.count(a)||files.count(b))return false;
    files[b]=files[a];files.erase(a);Changed();return true;
}
static RtcFileOps ops={Read,Write,Remove,Rename};
static void Reset(){files.clear();io=failAt=mutation=cutAt=0;writesBlocked=false;}
static bool ValidTarget(){auto it=files.find(path);return it!=files.end()&&ParseRtcLine(it->second.data(),(u32)it->second.size());}
static void ParserTests() {
    BootConfig b;char error[160];
    CHECK(ParseBootConfig("ConfigVersion=1\nBootMode=CHAINLOAD\nNextKernel=/kernel.img\nWiFiEnabled=0",b,error,sizeof(error)));
    CHECK(!strcmp(b.nextKernel,"/KERNEL.IMG"));
    u8 header[64]={0x18,0xf0,0x9f,0xe5};
    u32 reset=ChainTarget+64;memcpy(header+32,&reset,4);
    CHECK(ChainImageValid(header,1024,0,128*1024*1024));
    CHECK(!ChainImageValid(header,0,0,128*1024*1024));
    CHECK(!ChainImageValid(header,63,0,128*1024*1024));
    CHECK(!ChainImageValid(header,1025,0,128*1024*1024));
    CHECK(!ChainImageValid(header,ChainMax+4,0,128*1024*1024));
    CHECK(!ChainImageValid(header,1024,1,128*1024*1024));
    CHECK(!ChainImageValid(header,1024,0,ChainStage+1023));
    CHECK(ChainImageValid(header,1024,0,ChainStage+1024));
    CHECK(!ChainImageValid(0,1024,0,128*1024*1024));
    header[0]=0;CHECK(!ChainImageValid(header,1024,0,128*1024*1024));header[0]=0x18;
    reset=ChainTarget;memcpy(header+32,&reset,4);CHECK(!ChainImageValid(header,1024,0,128*1024*1024));
    reset=ChainTarget+1024;memcpy(header+32,&reset,4);CHECK(!ChainImageValid(header,1024,0,128*1024*1024));
    reset=ChainTarget+65;memcpy(header+32,&reset,4);CHECK(!ChainImageValid(header,1024,0,128*1024*1024));
    CHECK(ParseBootConfig("ConfigVersion=1\nWiFiEnabled=0",b,error,sizeof(error)));
    CHECK(b.writeResults);
    CHECK(ParseBootConfig("ConfigVersion=1\nWriteResults=0\nWiFiEnabled=0",b,error,sizeof(error)));
    CHECK(!b.writeResults);
    CHECK(ParseBootConfig("ConfigVersion=1\nWriteResults=1\nWiFiEnabled=0",b,error,sizeof(error)));
    CHECK(b.writeResults);
    CHECK(ParseBootConfig("ConfigVersion=1\nBootMode=CHAINLOAD\nNextKernel=/kernel.img\nWriteResults=0\nWiFiEnabled=0",b,error,sizeof(error)));
    CHECK(!b.writeResults&&b.mode==BootMode::Chainload);
    for(const char* value:{"2","-1","true","","0\nWriteResults=1"}) {
        std::string input=std::string("ConfigVersion=1\nWiFiEnabled=0\nWriteResults=")+value;
        CHECK(!ParseBootConfig(input.c_str(),b,error,sizeof(error)));
    }
    CHECK(ParseBootConfig("ConfigVersion=1\nWiFiEnabled=0",b,error,sizeof(error)));
    CHECK(b.mode==BootMode::Test&&!strcmp(b.timeFile,path)&&!strcmp(b.profile,"PICMD_ARM32"));
    CHECK(ParseBootConfig("ConfigVersion=1\nWiFiSSID=\"Home Network\"\nWiFiPassword=\"a b#c//d=e\\f\"\nWiFiCountry=CZ",b,error,sizeof(error)));
    CHECK(!strcmp(b.network.ssid,"Home Network")&&!strcmp(b.network.password,"a b#c//d=e\\f"));
    const char* invalid[]={"WiFiEnabled=0","ConfigVersion=2\nWiFiEnabled=0","ConfigVersion=1\nBootMode=OTHER","ConfigVersion=1\nBootMode=CHAINLOAD\nWiFiEnabled=0","ConfigVersion=1\nTimeOutputFile=/options.txt","ConfigVersion=1\nTimeOutputFile=/CONFIG.TXT","ConfigVersion=1\nTimeOutputFile=/wifiboot.txt","ConfigVersion=1\nTimeOutputFile=/wlan-firmware/brcmfmac43430-sdio.txt","ConfigVersion=1\nTimeOutputFile=/OPTIONS~1.TXT","ConfigVersion=1\nTimeOutputFile=/A/../options.txt","ConfigVersion=1\nTimeOutputFile=/a.txt.","ConfigVersion=1\nTimeOutputFile=/a.bin","ConfigVersion=1\nConfigVersion=1","ConfigVersion=1\nTimeOutputFormat=OTHER","ConfigVersion=1\nNextKernelProfile=LINUX","ConfigVersion=1\nOnSyncFailure=REBOOT"};
    for(const char* text:invalid)CHECK(!ParseBootConfig(text,b,error,sizeof(error)));
    CHECK(ParseBootConfig("ConfigVersion=1\nBootMode=CHAINLOAD\nNextKernel=/picmd.img\nOnSyncFailure=BOOT_NEXT\nWiFiEnabled=0",b,error,sizeof(error)));
    CHECK(b.mode==BootMode::Chainload&&b.bootOnSyncFailure&&!strcmp(b.nextKernel,"/PICMD.IMG"));
    CHECK(!ParseBootConfig("ConfigVersion=1\nBootMode=CHAINLOAD\nNextKernel=/wifiboot.img\nWiFiEnabled=0",b,error,sizeof(error)));
    CHECK(!ParseBootConfig("ConfigVersion=1\nNextKernel=/picmd-rtc.txt.wbt\nWiFiEnabled=0",b,error,sizeof(error)));
    CHECK(!ParseBootConfig("ConfigVersion=1\nNextKernel=/picmd-rtc.txt\nWiFiEnabled=0",b,error,sizeof(error)));
    CHECK(!ParseBootConfig("ConfigVersion=1\n\nBootMode=TEST\nWiFiCountry=xx\nWiFiEnabled=0",b,error,sizeof(error)));
    CHECK(strstr(error,"line 5")!=0); // post-parse validation reports final source line
    CHECK(!ParseBootConfig("ConfigVersion=1\nUnknown=supersecret",b,error,sizeof(error)));CHECK(!strstr(error,"supersecret"));
    char normalized[64];CHECK(NormalizeRootFile("picmd-rtc.txt",normalized,sizeof(normalized))&&!strcmp(normalized,path));
}
static void CalendarTests() {
    Config c;ConfigDefaults(c);char text[24];RtcStamp stamp={};
    CHECK(FormatRtcLine(1797339788ull,0,0,c,text,stamp));CHECK(!strcmp(text,newLine));CHECK(stamp.weekday==2);
    CHECK(ParseRtcLine(text,23));CHECK(!ParseRtcLine(text,22));
    for(const char* bad:{"2026-12-15 14:03:08 0\r\n","2080-01-01 00:00:00 1\r\n","2079-02-29 00:00:00 0\r\n","2026-12-15 24:03:08 2\r\n","2026-12-15 14:03:08 2\n"})CHECK(!ParseRtcLine(bad,(u32)strlen(bad)));
    CHECK(FormatRtcLine(1711846799ull,0xc0000000u,400000,c,text,stamp));CHECK(!strcmp(text,"2024-03-31 03:00:00 0\r\n"));
    CHECK(FormatRtcLine(1711846799ull,0,100000,c,text,stamp));CHECK(!strcmp(text,"2024-03-31 01:59:59 0\r\n"));
    CHECK(FormatRtcLine(1729990799ull,0,1000000,c,text,stamp));CHECK(!strcmp(text,"2024-10-27 02:00:00 0\r\n"));
    CHECK(!FormatRtcLine(1797339788ull,0,1800000001ull,c,text,stamp));
    c.utcOffset=0;c.dstOffset=0;strcpy(c.dstRule,"OFF");
    CHECK(FormatRtcLine(3471292799ull,0,0,c,text,stamp));CHECK(stamp.local.year==2079);
    CHECK(!FormatRtcLine(3471292799ull,0,1000000,c,text,stamp));
}
static void StoreTests() {
    Reset();CHECK(RecoverRtcFile(ops,path).ok);CHECK(ReplaceRtcFile(ops,path,newLine,23).ok);CHECK(files[path]==newLine);
    Reset();files[path]=oldLine;files[backup]=oldLine;CHECK(ReplaceRtcFile(ops,path,newLine,23).ok);CHECK(files[path]==newLine&&files[backup]==oldLine);
    unsigned operations=io;CHECK(operations>5);
    for(unsigned failure=1;failure<=operations;++failure) {
        Reset();files[path]=oldLine;files[backup]=oldLine;failAt=failure;
        RtcStoreResult r=ReplaceRtcFile(ops,path,newLine,23);CHECK(!r.ok);
        failAt=0;CHECK(RecoverRtcFile(ops,path).ok);CHECK(ValidTarget());CHECK(files[path]==oldLine||files[path]==newLine);
    }
    // Power cuts after every filesystem mutation, with/without an old backup.
    for(bool oldTarget:{false,true})for(bool oldBackup:{false,true}) {
        Reset();if(oldTarget)files[path]=oldLine;if(oldBackup)files[backup]=oldLine;
        // A pre-existing backup is repaired before starting a new transaction.
        CHECK(RecoverRtcFile(ops,path).ok);
        auto initial=files;mutation=0;CHECK(ReplaceRtcFile(ops,path,newLine,23).ok);unsigned mutations=mutation;
        for(unsigned cut=1;cut<=mutations;++cut) {
            Reset();files=initial;cutAt=cut;
            try{ReplaceRtcFile(ops,path,newLine,23);CHECK(false);}catch(const PowerLoss&){}
            cutAt=0;CHECK(RecoverRtcFile(ops,path).ok);CHECK(ValidTarget());
        }
    }
    Reset();files[path]=oldLine;files[temp]="broken";CHECK(RecoverRtcFile(ops,path).ok);CHECK(files[path]==oldLine&&!files.count(temp));
    Reset();files[backup]=oldLine;files[temp]=newLine;CHECK(RecoverRtcFile(ops,path).ok);CHECK(files[path]==oldLine&&files[backup]==oldLine);
    Reset();files[temp]=newLine;CHECK(RecoverRtcFile(ops,path).ok);CHECK(files[path]==newLine);
    Reset();files[path]="invalid";files[backup]=oldLine;CHECK(RecoverRtcFile(ops,path).ok);CHECK(files[path]==oldLine);
    Reset();files[backup]=oldLine;files[temp]=newLine;writesBlocked=true;
    CHECK(RecoverRtcFile(ops,path).ok);CHECK(files[path]==oldLine&&!files.count(backup));
    // Recovery itself must also survive interruption after each mutation.
    for(bool invalidTarget:{false,true}) {
        Reset();files[backup]=oldLine;files[temp]=newLine;if(invalidTarget)files[path]="broken";
        auto initial=files;CHECK(RecoverRtcFile(ops,path).ok);unsigned mutations=mutation;
        for(unsigned cut=1;cut<=mutations;++cut) {
            Reset();files=initial;cutAt=cut;
            try{RecoverRtcFile(ops,path);CHECK(false);}catch(const PowerLoss&){}
            cutAt=0;CHECK(RecoverRtcFile(ops,path).ok);CHECK(files[path]==oldLine);
        }
    }
    Reset();files[temp]="partial";CHECK(!RecoverRtcFile(ops,path).ok);
    Reset();files[path]=oldLine;CHECK(!ReplaceRtcFile(ops,path,"bad",3).ok);CHECK(files[path]==oldLine);
    Reset();files[path]=oldLine;files[temp]=newLine;CHECK(!ReplaceRtcFile(ops,path,newLine,23).ok);CHECK(files[path]==oldLine);
    Reset();CHECK(!ReplaceRtcFile(ops,"/OPTIONS.TXT",newLine,23).ok);CHECK(files.empty());
}
int main(){ParserTests();CalendarTests();StoreTests();printf("PASS: %u WiFiBoot configuration/calendar/recovery checks\n",checks);}

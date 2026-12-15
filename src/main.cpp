// SPDX-License-Identifier: GPL-3.0-or-later
#include "platform.h"
#include "config.h"
#include "firmware.h"
#include "radio_profile.h"
#include "completion.h"
#include "result_files.h"
#ifdef WIFIBOOT_LOADER
#include "boot_config.h"
#include "rtc_fatfs.h"
#include "chainload.h"
#endif
#include "json.h"
#include "build_info.h"
#include "diskio.h"
#include "ff.h"
#include "wifi_sdio.h"
#include "brcm_chip.h"
#include "sdpcm.h"
#include "bcdc.h"
#include "brcmevent.h"
#include "wpa2.h"
#include "wifi_data_link.h"
#include "rpihardware.h"
#include <stdio.h>
#include <string.h>

static CEMMCDevice sd;
static FATFS filesystem;
static Config config;
static BoardInfo board;
static BrcmChipInfo chip;
static NtpResult ntp;
struct FirmwareImage {
    const RadioProfile* profile;
    bool loaded;
    char loadError[160];
    u32 fwSize,nvSize,clmSize,fwCrc,nvCrc,clmCrc;
    u8 firmware[640*1024] __attribute__((aligned(4)));
    u8 nvram[8192] __attribute__((aligned(4)));
    u8 clm[16*1024] __attribute__((aligned(4)));
};
// Zero 2 W has two radio revisions. Preload both so identification requires
// no WLAN -> SD -> WLAN cycle. Other boards load only slot zero.
static FirmwareImage images[2];
static const RadioProfile* selectedProfile;
static u8* firmware;
static u8* nvram;
static u8* clm;
static u32 fwSize,nvSize,clmSize,fwCrc,nvCrc,clmCrc,startUs;
static u32 packedNvSize,packedNvCrc;
static char fwBase[64],fwVersion[128],failure[160],status[24]="RUNNING";
static ResultFiles resultFiles;
static u8 mac[6],bssid[6];static bool haveBssid,haveRssi,haveChannel;
static s32 rssi;static u32 channel;
static bool associated,sdRestored;
static bool indicatorReady;
#ifdef WIFIBOOT_LOADER
static BootConfig bootConfig;
static bool loaderFatal;
static const char* handoffState="NOT_REQUESTED";
static const char* timeState="NOT_CHECKED";
static RtcStamp rtcStamp;
static char rtcOutput[24];
static u64 sampleAbsoluteUs;
#endif
struct Event { u32 ms;char stage[32],detail[160]; };
static Event events[128];static unsigned eventCount,droppedEvents;
static char jsonBuffer[65536];

static void EventLog(const char* stage,const char* detail) {
    char line[240];u32 ms=(PlatformNow()-startUs)/1000;
    snprintf(line,sizeof(line),"%6lu ms  %-20s %s",(unsigned long)ms,stage,detail?detail:"");
    printf("%s\r\n",line);ConsoleLine(line);
    if(eventCount<128) {
        Event& e=events[eventCount++];e.ms=ms;
        snprintf(e.stage,sizeof(e.stage),"%s",stage);snprintf(e.detail,sizeof(e.detail),"%s",detail?detail:"");
    }else ++droppedEvents;
}
static bool Fail(const char* code,const char* detail) {
    snprintf(failure,sizeof(failure),"%s: %s",code,detail?detail:"");EventLog("FAIL",failure);strcpy(status,"FAIL");return false;
}
static bool Load(const char* path,u8* out,u32 capacity,u32& size) {
    FILINFO info;FIL f;size=0;
    if(f_stat(path,&info)!=FR_OK||!info.fsize||info.fsize>capacity)return false;
    if(f_open(&f,path,FA_READ)!=FR_OK)return false;
    UINT n=0;bool ok=f_read(&f,out,(UINT)info.fsize,&n)==FR_OK&&n==info.fsize;
    if(f_close(&f)!=FR_OK)ok=false;
    if(ok)size=n;
    return ok;
}
static bool RestoreSD() {
    EventLog("SD_RESTORE","restoring SD route");
    // Nothing may remain open across a WLAN switch.
    WifiSdio_SwitchBackToSd();
    bool ok=sd.Initialize();disk_setEMM(&sd);
    if(ok)ok=f_mount(&filesystem,"SD:",1)==FR_OK;
    sdRestored=ok;EventLog("SD_RESTORE",ok?"OK":"FAILED");return ok;
}
static void DateString(NtpDateTime d,char out[32]) {
    snprintf(out,32,"%04u-%02u-%02uT%02u:%02u:%02u",d.year,d.month,d.day,d.hours,d.minutes,d.seconds);
}
static void IPString(const u8* ip,char out[20]){snprintf(out,20,"%u.%u.%u.%u",ip[0],ip[1],ip[2],ip[3]);}
static void MacString(const u8* p,char out[24]){snprintf(out,24,"%02x:%02x:%02x:%02x:%02x:%02x",p[0],p[1],p[2],p[3],p[4],p[5]);}
static bool Summary(bool initial=false) {
    if(!resultFiles.Enabled())return true;
    if(WifiSdio_IsOnWlanRoute())return false;
    Json j(jsonBuffer,sizeof(jsonBuffer));
    auto str=[&](const char* key,const char* value){j.Raw(",\n  ");j.String(key);j.Raw(": ");j.String(value);};
    auto num=[&](const char* key,u64 value){j.Raw(",\n  ");j.String(key);j.Raw(": ");j.Number(value);};
    j.Raw("{\n  \"schema_version\": 1");
    str("status",status);str("failure",failure);str("build_id",POC_BUILD_ID);str("source_sha256",POC_SOURCE_SHA256);
#ifdef WIFIBOOT_LOADER
    str("application","WIFIBOOT");str("config_file","/WIFIBOOT.TXT");
    j.Raw(",\n  \"write_results\": true");
    str("boot_mode",bootConfig.mode==BootMode::Test?"TEST":"CHAINLOAD");
    str("time_output_file",bootConfig.timeFile);str("time_output_format","PICMD_RTC");str("time_state",timeState);
    str("next_kernel",bootConfig.nextKernel);str("next_kernel_profile",bootConfig.profile);
    str("handoff_state",handoffState);num("next_kernel_bytes",ChainSize());num("next_kernel_crc32",ChainCrc());
    str("on_sync_failure",bootConfig.bootOnSyncFailure?"BOOT_NEXT":"HALT");
    if(!strcmp(timeState,"NEW_TIME")) {
        num("time_utc_written",rtcStamp.utcSeconds);num("time_weekday_written",rtcStamp.weekday);str("time_line_written",rtcOutput);
    }
#endif
#ifdef WIFIBOOT_LOADER
    j.Raw(",\n  \"automatic_halt\": ");j.Raw(bootConfig.mode==BootMode::Chainload?"false":"true");
    j.Raw(",\n  \"completion_indicator_available\": ");j.Raw(indicatorReady?"true":"false");
    str("completion_indicator",bootConfig.mode==BootMode::Chainload?"no safe-to-power-off signal; target takes control":"green ACT: saved/unmounted = 3 flashes then off");
#else
    j.Raw(",\n  \"automatic_halt\": true,\n  \"completion_indicator_available\": ");j.Raw(indicatorReady?"true":"false");
    str("completion_indicator","green ACT: running=on; after summary save/unmount=3 flashes then off");
#endif
    str("upstream_commit","fbe362d");str("model",board.model);
    char temp[64];snprintf(temp,sizeof(temp),"%08lx",(unsigned long)board.revision);str("board_revision",temp);
    snprintf(temp,sizeof(temp),"%08lx%08lx",(unsigned long)board.serialHigh,(unsigned long)board.serialLow);str("board_serial",temp);
    str("ssid",config.ssid);str("country",config.country);str("ntp_server",config.server);str("dst_rule",config.dstRule);
    j.Raw(",\n  \"wifi_enabled\": ");j.Raw(config.enabled?"true":"false");
    j.Raw(",\n  \"wifi_diagnostics\": ");j.Raw(config.debug?"true":"false");
    j.Raw(",\n  \"utc_offset_minutes\": ");snprintf(temp,sizeof(temp),"%ld",(long)config.utcOffset);j.Raw(temp);num("dst_offset_minutes",config.dstOffset);
    num("chip_id",chip.chipId);num("chip_revision",chip.revision);str("firmware_base",fwBase);str("firmware_version",fwVersion);
    num("chip_ram_bytes",chip.ramSize);
    str("clm_source",selectedProfile?(selectedProfile->externalClm?"external":"embedded"):"unselected");
    num("firmware_bytes",fwSize);num("nvram_bytes",nvSize);num("clm_bytes",clmSize);
    num("nvram_packed_bytes",packedNvSize);
    snprintf(temp,sizeof(temp),"%08lx",(unsigned long)packedNvCrc);str("nvram_packed_crc32",temp);
    snprintf(temp,sizeof(temp),"%08lx",(unsigned long)fwCrc);str("firmware_crc32",temp);
    snprintf(temp,sizeof(temp),"%08lx",(unsigned long)nvCrc);str("nvram_crc32",temp);
    snprintf(temp,sizeof(temp),"%08lx",(unsigned long)clmCrc);str("clm_crc32",temp);
    char address[24];MacString(mac,address);str("mac",address);
    if(haveBssid){MacString(bssid,address);str("bssid",address);}
    if(haveRssi){j.Raw(",\n  \"rssi_dbm\": ");snprintf(temp,sizeof(temp),"%ld",(long)rssi);j.Raw(temp);}
    if(haveChannel){num("channel",channel);str("band",channel>14?"5GHz":"2.4GHz");}
    char ip[20];IPString(ntp.ip,ip);str("ip",ip);IPString(ntp.mask,ip);str("netmask",ip);
    IPString(ntp.gateway,ip);str("gateway",ip);IPString(ntp.dhcpServer,ip);str("dhcp_server",ip);
    if(ntp.unixSeconds) {
        num("utc_unix_seconds",ntp.unixSeconds);num("ntp_fraction",ntp.fraction);
        char date[32];DateString(NtpCalendar((s64)ntp.unixSeconds),date);strcat(date,"Z");str("utc",date);
        DateString(NtpLocalTime(ntp.unixSeconds,config.utcOffset,config.dstRule,config.dstOffset),date);str("local_time",date);
    }
    num("ntp_stratum",ntp.stratum);num("ntp_leap_indicator",ntp.leap);num("ntp_rtt_us",ntp.rttUs);
    num("tx_packets",ntp.txPackets);num("rx_packets",ntp.rxPackets);num("rejected_packets",ntp.rejectedPackets);
    num("elapsed_ms",(PlatformNow()-startUs)/1000);num("dropped_events",droppedEvents);
    j.Raw(",\n  \"sd_restored\": ");j.Raw(sdRestored?"true":"false");
    j.Raw(",\n  \"events\": [");
    for(unsigned i=0;i<eventCount;++i) {
        const Event& e=events[i];if(i)j.Raw(",");j.Raw("\n    {\"ms\": ");j.Number(e.ms);
        j.Raw(", \"stage\": ");j.String(e.stage);j.Raw(", \"detail\": ");j.String(e.detail);j.Raw("}");
    }
    j.Raw("\n  ]\n}\n");
    if(!j.Ok())return false;
    return resultFiles.SaveSummary(jsonBuffer,(u32)j.Size(),initial);
}
static bool StorageCheck(const char* name) {
    if(!resultFiles.Enabled())return true;
    if(WifiSdio_IsOnWlanRoute())return false;
    char expected[128];
    snprintf(expected,sizeof(expected),"PiCMD-wifi-poc %s %08lx%08lx\n",POC_BUILD_ID,(unsigned long)board.serialHigh,(unsigned long)board.serialLow);
    return resultFiles.StorageCheck(name,expected);
}
static bool LoadFirmwareImage(FirmwareImage& image,const RadioProfile* profile) {
    image.profile=profile;image.loaded=false;
    auto part=[&](const char* extension,u8* out,u32 capacity,u32& size) {
        char path[144];snprintf(path,sizeof(path),"SD:/wlan-firmware/%s.%s",profile->firmwareBase,extension);
        if(Load(path,out,capacity,size))return true;
        snprintf(image.loadError,sizeof(image.loadError),"missing/invalid %s",path);
        EventLog("CANDIDATE_MISSING",image.loadError);return false;
    };
    if(!part("bin",image.firmware,sizeof(image.firmware)-3,image.fwSize)||
       !part("txt",image.nvram,sizeof(image.nvram)-8,image.nvSize))return false;
    if(profile->externalClm&&!part("clm_blob",image.clm,sizeof(image.clm),image.clmSize))return false;
    image.fwCrc=Crc32(image.firmware,image.fwSize);image.nvCrc=Crc32(image.nvram,image.nvSize);
    image.clmCrc=profile->externalClm?Crc32(image.clm,image.clmSize):0;
    image.loaded=true;EventLog("FIRMWARE_PRELOADED",profile->firmwareBase);return true;
}
static void SelectFirmware(FirmwareImage& image) {
    selectedProfile=image.profile;
    firmware=image.firmware;nvram=image.nvram;clm=image.clm;
    fwSize=image.fwSize;nvSize=image.nvSize;clmSize=image.clmSize;
    fwCrc=image.fwCrc;nvCrc=image.nvCrc;clmCrc=image.clmCrc;
    snprintf(fwBase,sizeof(fwBase),"%s",image.profile->firmwareBase);
    EventLog("FIRMWARE_SELECTED",fwBase);
}
static u32 Little32(const u8* p){return p[0]|((u32)p[1]<<8)|((u32)p[2]<<16)|((u32)p[3]<<24);}
static void LinkInfo() {
    u8 data[32]={};u32 n=0;
    // Optional telemetry: lack of support does not fail synchronization.
    haveBssid=Bcdc_Ioctl(23,false,data,6,data,6,&n,500000)&&n>=6;
    if(haveBssid)memcpy(bssid,data,6);
    memset(data,0,sizeof(data));
    haveChannel=Bcdc_Ioctl(29,false,data,12,data,12,&n,500000)&&n>=12;
    if(haveChannel){channel=Little32(data+8);haveChannel=channel>0&&channel<=196;}
    memset(data,0,sizeof(data));
    haveRssi=Bcdc_Ioctl(127,false,data,12,data,12,&n,500000)&&n>=4;
    if(haveRssi)rssi=(s32)Little32(data);
}
static bool WifiTest() {
    // Match the known-working PiCMD Pi 3B path: preload files on SD,
    // switch to WLAN once, identify, initialize and start the radio.
    // A probe -> SD -> WLAN cycle reset the device unnecessarily in v0.1.
    if(!RadioCandidate(board.revision,0))return Fail("UNSUPPORTED_BOARD","no WLAN profile for this board");
    EventLog("WIFI_PROFILE","preload firmware before first WLAN switch");
    bool anyLoaded=false;
    for(unsigned i=0;i<2;++i) {
        const RadioProfile* profile=RadioCandidate(board.revision,i);
        if(profile&&LoadFirmwareImage(images[i],profile))anyLoaded=true;
    }
    if(!anyLoaded)return Fail("FIRMWARE_FILES",images[0].loadError);
    PlatformPrepareWifi(board);
    EventLog("SDIO_INIT","begin");
    if(!WifiSdio_SwitchToWlan())return Fail("SDIO_FAILED",WifiSdio_LastError());
    BrcmChipInfo actual={};BrcmAlpDebug alp={};
    bool identified=BrcmChip_Identify(actual);
    chip=actual;
    char detected[100];snprintf(detected,sizeof(detected),"id=%u rev=%u",chip.chipId,chip.revision);EventLog("CHIP_DETECTED",detected);
    if(!identified)return Fail("CHIP_PROBE_FAILED",BrcmChip_LastError());
    const RadioProfile* matching=RadioMatch(board.revision,chip.chipId,chip.revision);
    if(!matching)return Fail("CHIP_PROFILE_MISMATCH","no matching board/chip/revision profile; no firmware uploaded");
    for(unsigned i=0;i<2;++i)if(images[i].profile==matching) {
        if(!images[i].loaded)return Fail("FIRMWARE_FILE",images[i].loadError);
        SelectFirmware(images[i]);break;
    }
    if(!selectedProfile)return Fail("FIRMWARE_NOT_PRELOADED",matching->firmwareBase);
    EventLog("CHIP_INIT","ALP/passive");
    if(!BrcmChip_RequestAlp(alp,1000000)||!BrcmChip_SetPassive(chip))return Fail("CHIP_INIT_FAILED",BrcmChip_LastError());
    if(((board.revision>>4)&255)==18) {
        if(!BrcmChip_ReadSocramSize(chip))return Fail("CHIP_RAM_FAILED",BrcmChip_LastError());
        snprintf(detected,sizeof(detected),"%lu bytes",(unsigned long)chip.ramSize);EventLog("CHIP_RAM",detected);
    }
    EventLog("FIRMWARE_UPLOAD","begin");u32 upload=(fwSize+3)&~3u;
    memset(firmware+fwSize,0,upload-fwSize);u32 packed=PackWifiNvram(nvram,nvSize,sizeof(images[0].nvram));
    packedNvSize=packed;packedNvCrc=Crc32(nvram,packed);
    if(!packed||upload>chip.ramSize||packed>chip.ramSize-upload)return Fail("FIRMWARE_SIZE","firmware/NVRAM exceeds chip RAM");
    if(!BrcmChip_BackplaneWriteBlock(chip.ramBase,firmware,upload)||!BrcmChip_BackplaneWriteBlock(chip.ramBase+chip.ramSize-packed,nvram,packed))return Fail("FIRMWARE_UPLOAD_FAILED",BrcmChip_LastError());
    EventLog("FIRMWARE_START","begin");
    if(!BrcmChip_StartFirmware(chip,firmware)) {
        char error[160];snprintf(error,sizeof(error),"%s: %s",BrcmChip_LastStage(),BrcmChip_LastError());
        return Fail("FIRMWARE_START_FAILED",error);
    }
    if(!Sdpcm_WaitReady(chip,3000000))return Fail("FIRMWARE_READY_TIMEOUT",Sdpcm_LastError());
    if(!Bcdc_GetVersion(fwVersion,sizeof(fwVersion))||!Bcdc_SetInt("mpc",0))return Fail("BCDC_FAILED",Bcdc_LastError());
    EventLog("REGULATORY",config.country);
    if(selectedProfile->externalClm) {
        if(!Bcdc_UploadClm(clm,clmSize))return Fail("REGULATORY_FAILED",Bcdc_LastError());
    }else EventLog("CLM","embedded in firmware; no external blob required");
    if(!Bcdc_SetCountry(config.country)||!Bcdc_EnableAssociationEvents())return Fail("REGULATORY_FAILED",Bcdc_LastError());
    EventLog("ASSOCIATION",config.ssid);Wpa2Debug debug={};
    associated=Wpa2_Associate(config.ssid,config.password,15000000,debug)==WPA2_ASSOCIATED;
    if(!associated)return Fail("ASSOCIATION_FAILED",debug.failure);
    EventLog("ASSOCIATION","OK");LinkInfo();
    if(!WifiDataLink_GetMac(mac))return Fail("MAC_FAILED",Bcdc_LastError());
    if(!NtpFetch(WifiDataLink_GetFrameIO(),PlatformNow,EventLog,mac,config.server,15000,ntp))return Fail("NETWORK_FAILED",ntp.error);
#ifdef WIFIBOOT_LOADER
    u64 now=PlatformNow64();sampleAbsoluteUs=now-(u32)((u32)now-ntp.sampleUs);
#endif
    char date[32];DateString(NtpCalendar((s64)ntp.unixSeconds),date);EventLog("NTP_OK_UTC",date);return true;
}
static void Diagnostics() {
    if(!config.debug)return;
    const WifiSdioFailure& transfer=WifiSdio_LastFailure();
    if(transfer.valid) {
        char detail[160];
        snprintf(detail,sizeof(detail),"CMD%lu f%lu addr=%05lx arg=%08lx: %s",(unsigned long)transfer.command,(unsigned long)((transfer.argument>>28)&7),(unsigned long)((transfer.argument>>9)&0x1ffff),(unsigned long)transfer.argument,transfer.phase);
        EventLog("FIRST_SDIO_ERROR",detail);
        snprintf(detail,sizeof(detail),"irq=%08lx resp=%08lx status=%08lx control1=%08lx",(unsigned long)transfer.interrupt,(unsigned long)transfer.response,(unsigned long)transfer.hostStatus,(unsigned long)transfer.control1);
        EventLog("SDIO_ERROR_REGS",detail);
    }
    u32 att,ok,fail;u8 seq;Sdpcm_GetTxStats(att,ok,fail,seq);char detail[160];
    snprintf(detail,sizeof(detail),"attempts=%lu ok=%lu failed=%lu next_seq=%u",(unsigned long)att,(unsigned long)ok,(unsigned long)fail,seq);EventLog("SDPCM_TX",detail);
    u32 count,c1,c2,other,badHeader,badPayload,cmdFail;Sdpcm_GetRxStats(count,c1,c2,other,badHeader,badPayload,cmdFail);
    snprintf(detail,sizeof(detail),"frames=%lu event=%lu data=%lu other=%lu header=%lu payload=%lu cmd53=%lu",(unsigned long)count,(unsigned long)c1,(unsigned long)c2,(unsigned long)other,(unsigned long)badHeader,(unsigned long)badPayload,(unsigned long)cmdFail);EventLog("SDPCM_RX",detail);
    BrcmEventLog log=BrcmEvent_GetLog();u32 first=log.totalEventsEver-log.storedEvents;
    for(u32 i=first;i<log.totalEventsEver;++i) {
        const BrcmEvent& e=log.events[i%16];snprintf(detail,sizeof(detail),"type=%lu status=%lu reason=%lu link=%u",(unsigned long)e.type,(unsigned long)e.status,(unsigned long)e.reason,e.linkUp);EventLog("WIFI_EVENT",detail);
    }
}
static void Halt(){for(;;)asm volatile("wfi");}
extern "C" void kernel_main(unsigned,unsigned,unsigned) {
    PlatformInit();startUs=PlatformNow();ConsoleInit();
#ifdef WIFIBOOT_LOADER
    EventLog("START","WiFiBoot " POC_BUILD_ID);
#else
    EventLog("START","PiCMD-wifi-poc " POC_BUILD_ID);
#endif
    board=PlatformBoard();EventLog("BOARD",board.model);
    indicatorReady=PlatformIndicatorBegin(board);
#ifdef WIFIBOOT_LOADER
    EventLog("INDICATOR",indicatorReady?"green LED on; TEST completes with flashes, CHAINLOAD hands over without flashes":"LED unavailable; use HDMI/UART");
#else
    EventLog("INDICATOR",indicatorReady?"green LED on; completion = 3 flashes then off":"LED unavailable; use HDMI/UART completion message");
#endif
    char clocks[128];snprintf(clocks,sizeof(clocks),"ARM=%d CORE=%d EMMC=%d Hz",get_clock_rate(ARM_CLK_ID),get_clock_rate(CORE_CLK_ID),get_clock_rate(EMMC_CLK_ID));EventLog("CLOCKS",clocks);
    if(!sd.Initialize()){EventLog("SD_INIT_FAILED","no results file can be written");Halt();}
    disk_setEMM(&sd);
    if(f_mount(&filesystem,"SD:",1)!=FR_OK){EventLog("SD_MOUNT_FAILED","FAT32 card required");Halt();}
    sdRestored=true;ConfigDefaults(config);
    bool ready=true;static u8 options[8192];u32 count=0;char configError[160];
#ifdef WIFIBOOT_LOADER
    if(!Load("SD:/WIFIBOOT.TXT",options,sizeof(options)-1,count))ready=Fail("CONFIG_READ_FAILED","WIFIBOOT.TXT missing, empty or too large");
    else {
        options[count]=0;
        if(memchr(options,0,count))ready=Fail("CONFIG_INVALID","embedded NUL byte");
        else if(!ParseBootConfig((char*)options,bootConfig,configError,sizeof(configError)))ready=Fail("CONFIG_INVALID",configError);
        else config=bootConfig.network;
    }
    // No diagnostic directory or writes until the entire configuration is valid.
    if(!ready){EventLog("LOADER_HALT","invalid configuration; diagnostics on HDMI/UART only");f_mount(0,"SD:",0);Halt();}
    if(!resultFiles.Begin(bootConfig.writeResults)){EventLog("RESULT_DIR_FAILED","check SD free space/write access");Halt();}
    EventLog("RESULT_FILES",bootConfig.writeResults?"enabled":"disabled; RTC output and chainloading remain active");
    if(!Summary(true)||!StorageCheck("before.txt")){EventLog("SD_WRITE_FAILED","before WiFi; test stopped");Halt();}
    if(ready&&bootConfig.mode==BootMode::Chainload) {
        const char* error=0;handoffState="PREPARING";
        if(!ChainPrepare(bootConfig.nextKernel,&error)){ready=Fail("KERNEL_PREPARE_FAILED",error);loaderFatal=true;handoffState="REJECTED";}
        else {handoffState="LOADED";EventLog("KERNEL_LOADED",bootConfig.nextKernel);}
    }
    if(ready) {
        RtcStoreResult recovery=RecoverRtcFile(FatfsRtcOps(),bootConfig.timeFile);
        if(!recovery.ok){ready=Fail("TIME_RECOVERY_FAILED",recovery.error);loaderFatal=true;timeState="UNRESOLVED";}
        else {
            timeState=recovery.previousValid?"PREVIOUS_TIME":"NO_TIME";
            EventLog("TIME_RECOVERY",recovery.recovered?"interrupted replacement recovered":timeState);
        }
    }
#else
    if(!resultFiles.Begin(true)){EventLog("RESULT_DIR_FAILED","check SD free space/write access");Halt();}
    if(!Summary(true)||!StorageCheck("before.txt")){EventLog("SD_WRITE_FAILED","before WiFi; test stopped");Halt();}
    if(!Load("SD:/options.txt",options,sizeof(options)-1,count))ready=Fail("CONFIG_READ_FAILED","options.txt missing, empty or too large");
    else {options[count]=0;if(memchr(options,0,count))ready=Fail("CONFIG_INVALID","embedded NUL byte");else if(!ParseConfig((char*)options,config,configError,sizeof(configError)))ready=Fail("CONFIG_INVALID",configError);}
#endif
    if(ready&&!board.supported){strcpy(status,"UNSUPPORTED");snprintf(failure,sizeof(failure),"platform support not implemented");EventLog("UNSUPPORTED",board.model);ready=false;}
    if(ready&&(!config.enabled||!config.server[0])){strcpy(status,"SKIPPED");EventLog("SKIPPED","WiFiEnabled=0 or empty NTPServer");ready=false;}
    bool passed=false;
    if(ready){Sdpcm_SetDebug(config.debug);passed=WifiTest();Diagnostics();}
    if(WifiSdio_IsOnWlanRoute()) {
        if(associated){EventLog("DISCONNECT","begin");if(!Bcdc_Ioctl(52,true,0,0,0,0,0,1000000))passed=Fail("DISCONNECT_FAILED",Bcdc_LastError());delay_us(100000);}
        if(!RestoreSD()){Fail("SD_RESTORE_FAILED","results remain RUNNING; inspect UART");Halt();}
    }
    if(!sdRestored){EventLog("SD_UNAVAILABLE","results remain RUNNING; inspect UART");Halt();}
    memset(config.password,0,sizeof(config.password));
#ifdef WIFIBOOT_LOADER
    memset(bootConfig.network.password,0,sizeof(bootConfig.network.password));
#endif
    if(passed){strcpy(status,"PASS");failure[0]=0;}
#ifdef WIFIBOOT_LOADER
    if(passed) {
        EventLog("TIME_OUTPUT",bootConfig.timeFile);
        if(!FormatRtcLine(ntp.unixSeconds,ntp.fraction,PlatformNow64()-sampleAbsoluteUs,config,rtcOutput,rtcStamp)) {
            Fail("TIME_FORMAT_FAILED","PICMD_RTC requires a valid local date in 1980..2079");loaderFatal=true;
        }else {
            RtcStoreResult stored=ReplaceRtcFile(FatfsRtcOps(),bootConfig.timeFile,rtcOutput,23);
            if(!stored.ok){Fail("TIME_WRITE_FAILED",stored.error);loaderFatal=true;timeState=stored.previousValid?"PREVIOUS_TIME":"UNRESOLVED";}
            else {timeState="NEW_TIME";EventLog("TIME_COMMITTED",bootConfig.timeFile);}
        }
    }
#endif
    if(!StorageCheck("after.txt")) {
        Fail("SD_READBACK_FAILED","after WiFi");
#ifdef WIFIBOOT_LOADER
        loaderFatal=true;
#endif
    }
    EventLog("RESULT",status);
#ifdef WIFIBOOT_LOADER
    if(!loaderFatal&&bootConfig.mode==BootMode::Chainload) {
        bool skipped=!strcmp(status,"SKIPPED");
        if(!passed&&!skipped&&!bootConfig.bootOnSyncFailure){loaderFatal=true;handoffState="SYNC_FAILED_HALT";}
        else if(!ChainVerify()){Fail("KERNEL_RAM_CHANGED","target image/trampoline differs after WiFi");loaderFatal=true;handoffState="RAM_CHECK_FAILED";}
        else {
            handoffState="PREPARED";EventLog("HANDOFF_PREPARED",bootConfig.nextKernel);
            if(!Summary()){EventLog("RESULT_SAVE_FAILED","no handoff");Halt();}
            if(f_mount(0,"SD:",0)!=FR_OK){EventLog("UNMOUNT_FAILED","no handoff");Halt();}
            ConsoleLine("Starting next kernel (not a power-off signal)");
            ChainEnter();
        }
    }
    if(loaderFatal) {
        EventLog("LOADER_HALT","configuration/time storage error; no completion signal");
        if(!Summary())EventLog("RESULT_SAVE_FAILED","summary not committed");
        if(f_mount(0,"SD:",0)!=FR_OK)EventLog("UNMOUNT_FAILED","inspect storage");
        Halt();
    }
#endif
    CompletionOps finish={
        [](){return Summary();},
        [](){return f_mount(0,"SD:",0)==FR_OK;},
        [](){EventLog("SAFE_TO_POWER_OFF",resultFiles.Enabled()?resultFiles.Path():"diagnostic files disabled; storage unmounted");},
        [](){PlatformCompleteAndHalt();}
    };
    CompletionResult result=CompleteRun(finish);
    if(result==CompletionResult::SaveFailed)EventLog("RESULT_SAVE_FAILED","LED stays on; summary not committed");
    else if(result==CompletionResult::UnmountFailed)EventLog("UNMOUNT_FAILED","LED stays on; filesystem not unmounted");
    else EventLog("COMPLETION_FAILED","LED stays on; inspect storage");
    Halt();
}

// SPDX-License-Identifier: GPL-3.0-or-later
#include "rtc_file.h"
#include "boot_config.h"
#include <stdio.h>
#include <string.h>
namespace {
bool Leap(unsigned y){return y%4==0&&(y%100!=0||y%400==0);}
unsigned MonthDays(unsigned y,unsigned m){static const unsigned n[]={31,28,31,30,31,30,31,31,30,31,30,31};return m==2?n[m-1]+Leap(y):n[m-1];}
bool Valid(const NtpDateTime& d){return d.year>=1980&&d.year<=2079&&d.month>=1&&d.month<=12&&d.day>=1&&d.day<=MonthDays(d.year,d.month)&&d.hours<24&&d.minutes<60&&d.seconds<60;}
u8 Weekday(const NtpDateTime& d){unsigned days=0;for(unsigned y=1970;y<d.year;++y)days+=365+Leap(y);for(unsigned m=1;m<d.month;++m)days+=MonthDays(d.year,m);return (u8)((days+d.day-1+4)%7);}
struct File {RtcRead read;char bytes[64];u32 length;bool valid;};
File Read(const RtcFileOps& ops,const char* path){File f={};f.read=ops.read(path,f.bytes,sizeof(f.bytes),&f.length);f.valid=f.read==RtcRead::Ok&&ParseRtcLine(f.bytes,f.length);return f;}
bool Exists(const File& f){return f.read!=RtcRead::Missing;}
RtcStoreResult Fail(const char* why,bool previous=false){return {false,previous,false,why};}
bool Paths(const char* path,char* temp,char* backup) {
    char normalized[64];
    if(!NormalizeRootFile(path,normalized,sizeof(normalized))||strcmp(path,normalized)||!AllowedTimeOutput(path))return false;
    snprintf(temp,80,"%s.WBT",path);snprintf(backup,80,"%s.WBB",path);return true;
}
bool Verify(const RtcFileOps& o,const char* p,const char* bytes,u32 n){File f=Read(o,p);return f.valid&&f.length==n&&!memcmp(f.bytes,bytes,n);}
bool Restore(const RtcFileOps& o,const char* path,const char* backupPath,const File& target,const File& backup) {
    if(!backup.valid)return false;
    if(Exists(target)&&!o.remove(path))return false;
    if(o.writeNew(path,backup.bytes,backup.length)&&Verify(o,path,backup.bytes,backup.length))return true;
    // A full card may prevent copying the backup. Restore by rename as a
    // fallback, consuming the backup rather than leaving the target absent.
    if(!o.remove(path))return false;
    return o.rename(backupPath,path)&&Verify(o,path,backup.bytes,backup.length);
}
}
bool ParseRtcLine(const char* text,u32 n,NtpDateTime* date,u8* weekday) {
    if(!text||n!=23||text[4]!='-'||text[7]!='-'||text[10]!=' '||text[13]!=':'||text[16]!=':'||text[19]!=' '||text[21]!='\r'||text[22]!='\n'||text[20]<'0'||text[20]>'6')return false;
    for(unsigned i=0;i<19;++i)if(i!=4&&i!=7&&i!=10&&i!=13&&i!=16&&(text[i]<'0'||text[i]>'9'))return false;
    auto two=[&](unsigned i){return (unsigned)((text[i]-'0')*10+text[i+1]-'0');};
    NtpDateTime d={(u16)(two(0)*100+two(2)),(u8)two(5),(u8)two(8),(u8)two(11),(u8)two(14),(u8)two(17)};
    u8 wd=(u8)(text[20]-'0');if(!Valid(d)||Weekday(d)!=wd)return false;
    if(date)*date=d;
    if(weekday)*weekday=wd;
    return true;
}
bool FormatRtcLine(u64 utc,u32 fraction,u64 elapsed,const Config& c,char output[24],RtcStamp& stamp) {
    if(elapsed>30ull*60*1000000)return false; // no stale/wrapped monotonic samples
    u64 extra=(elapsed+(((u64)fraction*1000000)>>32))/1000000;
    if(utc>4102444800ull||extra>4102444800ull-utc)return false;
    stamp.utcSeconds=utc+extra;stamp.local=NtpLocalTime(stamp.utcSeconds,c.utcOffset,c.dstRule,c.dstOffset);
    if(!Valid(stamp.local))return false;
    stamp.weekday=Weekday(stamp.local);
    const NtpDateTime& d=stamp.local;
    int n=snprintf(output,24,"%04u-%02u-%02u %02u:%02u:%02u %u\r\n",d.year,d.month,d.day,d.hours,d.minutes,d.seconds,stamp.weekday);
    return n==23&&ParseRtcLine(output,23);
}
RtcStoreResult RecoverRtcFile(const RtcFileOps& o,const char* path) {
    char temp[80],backup[80];if(!o.read||!o.writeNew||!o.remove||!o.rename||!Paths(path,temp,backup))return Fail("INVALID_STORE_ARGUMENT");
    File target=Read(o,path),staged=Read(o,temp),saved=Read(o,backup);
    if(target.read==RtcRead::Error||staged.read==RtcRead::Error||saved.read==RtcRead::Error)return Fail("RECOVERY_READ_FAILED");
    if(target.valid) {
        if(Exists(staged)&&!o.remove(temp))return Fail("RECOVERY_TEMP_CLEANUP_FAILED",true);
        return {true,true,Exists(staged),""};
    }
    if(saved.valid) {
        if(!Restore(o,path,backup,target,saved))return Fail("RECOVERY_RESTORE_FAILED");
        if(Exists(staged)&&!o.remove(temp))return Fail("RECOVERY_TEMP_CLEANUP_FAILED",true);
        return {true,true,true,""};
    }
    if(staged.valid) {
        if(Exists(target)&&!o.remove(path))return Fail("RECOVERY_REMOVE_INVALID_FAILED");
        if(!o.rename(temp,path)||!Verify(o,path,staged.bytes,staged.length))return Fail("RECOVERY_PROMOTE_FAILED");
        return {true,true,true,""};
    }
    if(Exists(staged)||Exists(saved))return Fail("RECOVERY_NO_VALID_COPY");
    return {true,false,false,""}; // absent/invalid original remains untouched
}
RtcStoreResult ReplaceRtcFile(const RtcFileOps& o,const char* path,const char* line,u32 n) {
    char temp[80],backup[80];if(!o.read||!o.writeNew||!o.remove||!o.rename||!Paths(path,temp,backup)||!ParseRtcLine(line,n))return Fail("INVALID_TIME_OUTPUT");
    File target=Read(o,path),staged=Read(o,temp),saved=Read(o,backup);
    if(target.read==RtcRead::Error||staged.read==RtcRead::Error||saved.read==RtcRead::Error)return Fail("TIME_READ_FAILED");
    if(Exists(staged))return Fail("TIME_PENDING_RECOVERY",target.valid);
    if(!o.writeNew(temp,line,n))return Fail("TIME_TEMP_WRITE_FAILED",target.valid);
    if(!Verify(o,temp,line,n))return Fail("TIME_TEMP_VERIFY_FAILED",target.valid);
    bool moved=false;
    if(Exists(target)) {
        if(Exists(saved)&&!o.remove(backup))return Fail("TIME_BACKUP_REMOVE_FAILED",target.valid);
        if(!o.rename(path,backup))return Fail("TIME_BACKUP_RENAME_FAILED",target.valid);
        moved=true;
    }
    bool renamed=o.rename(temp,path);
    if(renamed&&Verify(o,path,line,n))return {true,target.valid,false,""};
    if(moved) {
        File current=Read(o,path),old=Read(o,backup);
        if(current.read==RtcRead::Error||old.read==RtcRead::Error)return Fail("TIME_ROLLBACK_READ_FAILED");
        bool restored=old.valid?Restore(o,path,backup,current,old):
            ((!Exists(current)||o.remove(path))&&o.rename(backup,path));
        if(!restored)return Fail("TIME_ROLLBACK_FAILED");
    }
    return Fail(renamed?"TIME_FINAL_VERIFY_FAILED":"TIME_COMMIT_RENAME_FAILED",target.valid);
}

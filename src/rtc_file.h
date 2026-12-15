#pragma once
#include "config.h"
#include "ntpclient.h"
struct RtcStamp { u64 utcSeconds;NtpDateTime local;u8 weekday; };
bool ParseRtcLine(const char*,u32 length,NtpDateTime* date=0,u8* weekday=0);
bool FormatRtcLine(u64 utc,u32 ntpFraction,u64 elapsedUs,const Config&,char output[24],RtcStamp&);
enum class RtcRead { Ok, Missing, TooLarge, Error };
struct RtcFileOps {
    RtcRead (*read)(const char*,char*,u32,u32*);
    bool (*writeNew)(const char*,const char*,u32); // must sync and close
    bool (*remove)(const char*);
    bool (*rename)(const char*,const char*);
};
struct RtcStoreResult { bool ok,previousValid,recovered;const char* error; };
RtcStoreResult RecoverRtcFile(const RtcFileOps&,const char* path);
RtcStoreResult ReplaceRtcFile(const RtcFileOps&,const char* path,const char* line,u32 length);

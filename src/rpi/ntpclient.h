#pragma once
#include "types.h"
typedef bool (*NetSendFrameFn)(const u8*,u32);
typedef bool (*NetReceiveFrameFn)(u8*,u32,u32*);
struct NetFrameIO { NetSendFrameFn send; NetReceiveFrameFn receive; };
typedef u32 (*NetClockFn)();
typedef void (*NetEventFn)(const char* stage,const char* detail);
struct NtpResult {
    u8 ip[4], mask[4], gateway[4], dhcpServer[4];
    u64 unixSeconds;
    u32 fraction, rttUs, txPackets, rxPackets, rejectedPackets;
    u32 sampleUs; // monotonic low word at receipt of the accepted time sample
    u8 stratum, leap;
    const char* error;
};
struct NtpDateTime { u16 year;u8 month,day,hours,minutes,seconds; };
bool ParseIPv4(const char*,u8 out[4]);
// One independent deadline per DHCP phase / ARP / NTP. No RTC dependency.
bool NtpFetch(const NetFrameIO&,NetClockFn,NetEventFn,const u8 mac[6],const char* server,u32 phaseTimeoutMs,NtpResult&);
NtpDateTime NtpCalendar(s64 unixSeconds);
NtpDateTime NtpLocalTime(u64 utc,s32 offset,const char* dstRule,s32 dstOffset);

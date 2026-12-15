// SPDX-License-Identifier: GPL-3.0-or-later
// Calendar routines derived from radius75/PiCMD ntpclient.cpp (see vendor provenance).
#include "ntpclient.h"
#include <strings.h>
// Converts days since 1970-01-01 to a calendar date.
static void CivilFromDays(s64 z, int& y, int& m, int& d)
{
	z += 719468;
	s64 era = (z >= 0 ? z : z - 146096) / 146097;
	u32 doe = (u32)(z - era * 146097);				// [0, 146096]
	u32 yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;	// [0, 399]
	s64 y0 = (s64)yoe + era * 400;
	u32 doy = doe - (365 * yoe + yoe / 4 - yoe / 100);	// [0, 365]
	u32 mp = (5 * doy + 2) / 153;						// [0, 11]
	d = (int)(doy - (153 * mp + 2) / 5 + 1);			// [1, 31]
	m = (int)(mp + (mp < 10 ? 3 : -9));				// [1, 12]
	y = (int)(y0 + (m <= 2 ? 1 : 0));
}

// Calendar helpers for DST transitions; timestamps remain UTC until the final offset.
static s64 DaysFromCivil(int y, unsigned m, unsigned d)
{
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned mp = m > 2 ? m - 3 : m + 9;
    const unsigned doy = (153 * mp + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (s64)era * 146097 + (s64)doe - 719468;
}

static int SundayOfMonth(int year, int month, int occurrence)
{
    // 1970-01-01 was Thursday, Sunday is 0.
    int first = (int)((DaysFromCivil(year, month, 1) + 4) % 7);
    if (first < 0) first += 7;
    int firstSunday = 1 + (7 - first) % 7;
    if (occurrence > 0) return firstSunday + (occurrence - 1) * 7;
    int nextMonth = month == 12 ? 1 : month + 1;
    int nextYear = year + (month == 12);
    int lastDay = (int)(DaysFromCivil(nextYear, nextMonth, 1) - DaysFromCivil(year, month, 1));
    return firstSunday + ((lastDay - firstSunday) / 7) * 7;
}

static s64 UtcTransition(int year, int month, int day, int hourLocal, int offsetMinutes)
{
    return DaysFromCivil(year, month, day) * 86400 + hourLocal * 3600 - (s64)offsetMinutes * 60;
}

static bool IsDST(s64 utcSeconds, const char* rule, s32 standardOffset, s32 dstOffset)
{
    if (!rule || !dstOffset) return false;
    int year, month, day;
    CivilFromDays(utcSeconds / 86400, year, month, day);
    if (!strcasecmp(rule, "EU"))
    {
        // EU transitions at 01:00 UTC, irrespective of the standard offset.
        s64 start = UtcTransition(year, 3, SundayOfMonth(year, 3, -1), 1, 0);
        s64 end = UtcTransition(year, 10, SundayOfMonth(year, 10, -1), 1, 0);
        return utcSeconds >= start && utcSeconds < end;
    }
    if (!strcasecmp(rule, "US"))
    {
        // Second Sunday March, 02:00 standard; first Sunday November, 02:00 daylight.
        s64 start = UtcTransition(year, 3, SundayOfMonth(year, 3, 2), 2, standardOffset);
        s64 end = UtcTransition(year, 11, SundayOfMonth(year, 11, 1), 2, standardOffset + dstOffset);
        return utcSeconds >= start && utcSeconds < end;
    }
    if (!strcasecmp(rule, "AU"))
    {
        // Eastern/southern AU: first Sunday October 02:00 standard,
        // first Sunday April 03:00 daylight. Season spans New Year.
        s64 end = UtcTransition(year, 4, SundayOfMonth(year, 4, 1), 3, standardOffset + dstOffset);
        s64 start = UtcTransition(year, 10, SundayOfMonth(year, 10, 1), 2, standardOffset);
        return utcSeconds < end || utcSeconds >= start;
    }
    return false;
}


NtpDateTime NtpCalendar(s64 seconds) {
    NtpDateTime out={}; s64 days=seconds/86400,rem=seconds%86400;
    if(rem<0){rem+=86400;--days;}
    int y,m,d;CivilFromDays(days,y,m,d);
    out.year=(u16)y;out.month=(u8)m;out.day=(u8)d;
    out.hours=(u8)(rem/3600);out.minutes=(u8)((rem/60)%60);out.seconds=(u8)(rem%60);return out;
}
NtpDateTime NtpLocalTime(u64 utc,s32 offset,const char* rule,s32 dst) {
    s32 effective=offset+(IsDST((s64)utc,rule,offset,dst)?dst:0);
    return NtpCalendar((s64)utc+(s64)effective*60);
}

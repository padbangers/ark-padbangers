#ifndef session_name_h
#define session_name_h 1

// Date and file name of Session REC (Padbangers). Plain C++, tested on the computer (tests/host/test_record.cpp).
// The ARK has no clock that runs while it is off: the date is a setting, in days since 1.1.2000.

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "coreFlash.h"

struct SessionDate { uint16_t year; uint8_t month, day; };

const uint16_t SESSION_DAY_MIN = 9497;      // 1.1.2026
const uint16_t SESSION_DAY_MAX = 36524;     // 31.12.2099. Anything else (0xFFFF: unwritten EEPROM) = no date
const uint16_t SESSION_DAY_FIRST = 9862;    // 1.1.2027: where the knob starts

inline bool sessionDayValid(uint16_t day) { return day >= SESSION_DAY_MIN && day <= SESSION_DAY_MAX; }

CORE_FLASH inline uint8_t sessionMonthDays(uint16_t year, uint8_t month)
{
    if(month == 2) return year % 4 == 0 ? 29 : 28;      // 2000 to 2099
    return month == 4 || month == 6 || month == 9 || month == 11 ? 30 : 31;
}

CORE_FLASH inline SessionDate sessionDate(uint16_t day)
{
    SessionDate d = {2000, 1, 1};
    uint16_t length;
    while(day >= (length = d.year % 4 == 0 ? 366 : 365)) { day -= length; d.year++; }
    while(day >= (length = sessionMonthDays(d.year, d.month))) { day -= length; d.month++; }
    d.day = day + 1;
    return d;
}

CORE_FLASH inline uint16_t sessionDay(SessionDate d)
{
    uint16_t day = d.day - 1;
    for(uint16_t y = 2000; y < d.year; y++) day += y % 4 == 0 ? 366 : 365;
    for(uint8_t m = 1; m < d.month; m++) day += sessionMonthDays(d.year, m);
    return day;
}

// knob: days, or months while it is pressed (31.1. + 1 month = the last day of February)
CORE_FLASH inline uint16_t sessionDayMove(uint16_t day, int8_t amount, bool months)
{
    if(!sessionDayValid(day)) return SESSION_DAY_FIRST;
    int32_t to = (int32_t)day + amount;
    if(months)
    {
        SessionDate d = sessionDate(day);
        const int32_t month = d.year * 12 + d.month - 1 + amount;
        d.year = month / 12;
        d.month = month % 12 + 1;
        if(d.year < 2026) return SESSION_DAY_MIN;
        if(d.year > 2099) return SESSION_DAY_MAX;
        const uint8_t last = sessionMonthDays(d.year, d.month);
        if(d.day > last) d.day = last;
        to = sessionDay(d);
    }
    return to < SESSION_DAY_MIN ? SESSION_DAY_MIN : to > SESSION_DAY_MAX ? SESSION_DAY_MAX : to;
}

CORE_FLASH inline void sessionDateText(char* out, uint16_t day)     // 11 bytes
{
    if(!sessionDayValid(day)) { strcpy(out, "SET"); return; }
    const SessionDate d = sessionDate(day);
    snprintf(out, 11, "%04u-%02u-%02u", (unsigned)(d.year % 10000), (unsigned)(d.month % 100), (unsigned)(d.day % 100));
}

const uint8_t SESSION_PROJECT = 17;         // buffer for the name of a project as a file name
const uint8_t SESSION_PATH = 96;

// name: up to max characters, not always terminated. What Windows and macOS do not allow becomes _
CORE_FLASH inline void sessionProject(char* out, const char* name, uint8_t max)
{
    uint8_t n = 0;
    for(uint8_t i = 0; i < max && name[i] != '\0' && n < SESSION_PROJECT - 1; i++)
    {
        const char c = name[i];
        if(c == ' ' && n == 0) continue;
        out[n++] = c < ' ' || c > '~' || strchr("\\/:*?\"<>|", c) != nullptr ? '_' : c;
    }
    while(n > 0 && (out[n - 1] == ' ' || out[n - 1] == '.')) n--;
    out[n] = '\0';
    if(n == 0) strcpy(out, "NO NAME");
}

// /Recordings/<project>, the folder
CORE_FLASH inline void sessionFolder(char* out, const char* project) { snprintf(out, SESSION_PATH, "/Recordings/%s", project); }

// /Recordings/<project>/<date> <project>.WAV; take 2 and up: a number at the end. Without a date, only the project
CORE_FLASH inline void sessionPath(char* out, const char* project, uint16_t day, uint16_t take)
{
    char date[12] = "", number[8] = "";
    if(sessionDayValid(day)) { sessionDateText(date, day); strcat(date, " "); }
    if(take > 1) snprintf(number, sizeof(number), " %u", (unsigned)take);
    snprintf(out, SESSION_PATH, "/Recordings/%s/%s%s%s.WAV", project, date, project, number);
}

#endif

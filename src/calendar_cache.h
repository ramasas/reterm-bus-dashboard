#pragma once

#include <Arduino.h>

struct LunarInfo {
    String lunarDate;  // Simplified LunarMonthDay, e.g. "十一月十四" (no GanZhi year prefix)
    String solarTerm;  // Optional 24 Solar Term, e.g. "冬至", or empty
};

class CalendarCache {
public:
    bool begin();
    bool syncYear(int year);
    bool isHoliday(const String& yyyymmdd, String& outSummary) const;
    bool getLunarInfo(const String& isoDate, LunarInfo& outInfo) const;
};

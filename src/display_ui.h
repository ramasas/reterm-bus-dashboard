#pragma once

#include "config_manager.h"
#include <Arduino.h>

struct DisplayData {
    int year = 2026;
    int month = 1;
    int day = 1;
    int wday = 0; // 0=Sunday .. 6=Saturday
    String lunarDate;   // Simplified LunarMonthDay, e.g., "十一月十五"
    String solarTerm;   // Optional 24 Solar Term, e.g., "冬至"
    String holidayName; // Optional TC holiday name, e.g., "聖誕節"
    bool isHoliday = false;
    bool isSleeping = false;
    bool partialRightPanel = false;
    int batteryPercent = -1;
    bool hasEnvData = false;
    float temperatureC = 0.0f;
    float humidityPct = 0.0f;
    BusRouteSlot slots[MAX_BUS_SLOTS];
    int cachedEtas[MAX_BUS_SLOTS] = {-1, -1, -1, -1, -1};
    int cachedNextEtas[MAX_BUS_SLOTS] = {-1, -1, -1, -1, -1};
};

class DisplayUI {
public:
    void begin(bool isTimerWake = false);
    void render(const DisplayData& data);
    void hibernate();
};

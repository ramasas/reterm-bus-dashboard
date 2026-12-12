#pragma once

#include <Arduino.h>

static constexpr size_t MAX_BUS_SLOTS = 5;

struct BusRouteSlot {
    String operatorCode; // "KMB" or "CTB"
    String route;        // e.g., "788", "8P"
    String stopId;       // e.g., "001122" or KMB 16-char stop ID
    String stopLabel;    // Optional 1-char Traditional Chinese stop alias (max 4 UTF-8 bytes, e.g., "翠", "樂")
};

// Truncate a UTF-8 string to at most one character (max 4 bytes)
String truncateOneUtf8Char(const String& s);

struct AppConfig {
    String wifiSsid;
    String wifiPass;
    int cachedYear = 0;
    BusRouteSlot slots[MAX_BUS_SLOTS];
};

class ConfigManager {
public:
    bool load(AppConfig& cfg);
    bool save(const AppConfig& cfg);
    bool saveCachedYear(int year);
    bool hasWifiCredentials(const AppConfig& cfg) const;
};

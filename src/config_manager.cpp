#include "config_manager.h"
#include <Preferences.h>

namespace {
constexpr const char* NVS_NAMESPACE = "bus_dash";
}

String truncateOneUtf8Char(const String& s) {
    String trimmed = s;
    trimmed.trim();
    if (trimmed.isEmpty()) return "";

    uint8_t lead = static_cast<uint8_t>(trimmed[0]);
    size_t charLen = 1;
    if ((lead & 0x80) == 0x00) {
        charLen = 1;
    } else if ((lead & 0xE0) == 0xC0) {
        charLen = 2;
    } else if ((lead & 0xF0) == 0xE0) {
        charLen = 3;
    } else if ((lead & 0xF8) == 0xF0) {
        charLen = 4;
    }
    if (charLen > 4) charLen = 4;
    if (charLen > trimmed.length()) charLen = trimmed.length();
    return trimmed.substring(0, charLen);
}

bool ConfigManager::load(AppConfig& cfg) {
    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, true)) {
        return false;
    }

    cfg.wifiSsid = prefs.getString("ssid", "");
    cfg.wifiPass = prefs.getString("pass", "");
    cfg.cachedYear = prefs.getInt("cal_yr", 0);

    for (size_t i = 0; i < MAX_BUS_SLOTS; ++i) {
        String prefix = "s" + String(i) + "_";
        cfg.slots[i].operatorCode = prefs.getString((prefix + "op").c_str(), "");
        cfg.slots[i].route = prefs.getString((prefix + "rt").c_str(), "");
        cfg.slots[i].stopId = prefs.getString((prefix + "st").c_str(), "");
        cfg.slots[i].stopLabel = truncateOneUtf8Char(prefs.getString((prefix + "lb").c_str(), ""));
    }

    prefs.end();
    return true;
}

bool ConfigManager::save(const AppConfig& cfg) {
    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, false)) {
        return false;
    }

    prefs.putString("ssid", cfg.wifiSsid);
    prefs.putString("pass", cfg.wifiPass);
    prefs.putInt("cal_yr", cfg.cachedYear);

    for (size_t i = 0; i < MAX_BUS_SLOTS; ++i) {
        String prefix = "s" + String(i) + "_";
        prefs.putString((prefix + "op").c_str(), cfg.slots[i].operatorCode);
        prefs.putString((prefix + "rt").c_str(), cfg.slots[i].route);
        prefs.putString((prefix + "st").c_str(), cfg.slots[i].stopId);
        prefs.putString((prefix + "lb").c_str(), truncateOneUtf8Char(cfg.slots[i].stopLabel));
    }

    prefs.end();
    return true;
}

bool ConfigManager::saveCachedYear(int year) {
    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, false)) {
        return false;
    }
    prefs.putInt("cal_yr", year);
    prefs.end();
    return true;
}

bool ConfigManager::hasWifiCredentials(const AppConfig& cfg) const {
    return cfg.wifiSsid.length() > 0;
}

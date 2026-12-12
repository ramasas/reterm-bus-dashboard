#include "calendar_cache.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <LittleFS.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>

namespace {
constexpr const char* HOLIDAYS_PATH = "/holidays.txt";
constexpr const char* LUNAR_PATH = "/lunar.txt";

struct SolarTermEntry {
    String isoDate;
    String term;
};

int monthAbbrevToNum(const String& m) {
    if (m.equalsIgnoreCase("Jan")) return 1;
    if (m.equalsIgnoreCase("Feb")) return 2;
    if (m.equalsIgnoreCase("Mar")) return 3;
    if (m.equalsIgnoreCase("Apr")) return 4;
    if (m.equalsIgnoreCase("May")) return 5;
    if (m.equalsIgnoreCase("Jun")) return 6;
    if (m.equalsIgnoreCase("Jul")) return 7;
    if (m.equalsIgnoreCase("Aug")) return 8;
    if (m.equalsIgnoreCase("Sep")) return 9;
    if (m.equalsIgnoreCase("Oct")) return 10;
    if (m.equalsIgnoreCase("Nov")) return 11;
    if (m.equalsIgnoreCase("Dec")) return 12;
    return 0;
}

// Convert "1-Jan-28" or "2028-01-01" -> "YYYY-MM-DD"
String normalizeCsvDateIso(const String& raw) {
    String dmy = raw;
    dmy.trim();
    int firstDash = dmy.indexOf('-');
    int secondDash = dmy.indexOf('-', firstDash + 1);
    if (firstDash < 0 || secondDash < 0) return "";

    if (firstDash == 4) {
        int year = dmy.substring(0, 4).toInt();
        int mon = dmy.substring(5, secondDash).toInt();
        int day = dmy.substring(secondDash + 1).toInt();
        if (year < 2000 || mon <= 0 || day <= 0) return "";
        char buf[11];
        snprintf(buf, sizeof(buf), "%04d-%02d-%02d", year, mon, day);
        return String(buf);
    }

    int day = dmy.substring(0, firstDash).toInt();
    int mon = monthAbbrevToNum(dmy.substring(firstDash + 1, secondDash));
    int yr = dmy.substring(secondDash + 1).toInt();
    if (day <= 0 || mon <= 0) return "";

    int year = (yr < 100) ? (2000 + yr) : yr;
    char buf[11];
    snprintf(buf, sizeof(buf), "%04d-%02d-%02d", year, mon, day);
    return String(buf);
}

// Strip any leading GanZhi year prefix ending with "年" (e.g., "丙午年十一月十四" -> "十一月十四")
String stripGanZhiYearPrefix(const String& lunarText) {
    String s = lunarText;
    s.trim();
    int yrIdx = s.indexOf("年");
    if (yrIdx >= 0) {
        s = s.substring(yrIdx + strlen("年"));
        s.trim();
    }
    return s;
}

// Fetch the 24 Solar Terms from HKO Traditional Chinese table T{year}c.txt (UTF-8)
size_t fetchSolarTerms(int year, SolarTermEntry* outTerms, size_t maxTerms) {
    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    String url = "https://www.hko.gov.hk/tc/gts/time/calendar/text/files/T" + String(year) + "c.txt";
    if (!http.begin(client, url)) {
        return 0;
    }
    http.setTimeout(12000);
    int code = http.GET();
    if (code != HTTP_CODE_OK) {
        Serial.printf("[Calendar] T%dc.txt HTTP %d\n", year, code);
        http.end();
        return 0;
    }

    size_t count = 0;
    WiFiClient* stream = http.getStreamPtr();
    unsigned long lastDataMs = millis();

    while ((http.connected() || stream->available()) && count < maxTerms) {
        if (!stream->available()) {
            if (millis() - lastDataMs > 3000) break;
            delay(5);
            continue;
        }
        lastDataMs = millis();

        String line = stream->readStringUntil('\n');
        line.trim();
        // Strip UTF-8 BOM if present on first line
        if (line.length() >= 3 &&
            static_cast<uint8_t>(line[0]) == 0xEF &&
            static_cast<uint8_t>(line[1]) == 0xBB &&
            static_cast<uint8_t>(line[2]) == 0xBF) {
            line = line.substring(3);
        }

        // Match lines starting with "{year}年" e.g. "2026年1月5日          十七        星期一      小寒"
        String yearPrefix = String(year) + "年";
        if (!line.startsWith(yearPrefix)) continue;

        int yrEnd = line.indexOf("年");
        int monEnd = line.indexOf("月", yrEnd + 1);
        int dayEnd = line.indexOf("日", monEnd + 1);
        if (yrEnd < 0 || monEnd < 0 || dayEnd < 0) continue;

        int y = line.substring(0, yrEnd).toInt();
        int m = line.substring(yrEnd + strlen("年"), monEnd).toInt();
        int d = line.substring(monEnd + strlen("月"), dayEnd).toInt();
        if (y < 2000 || m <= 0 || d <= 0) continue;

        // Find "星期X" column; anything non-empty after it is the Solar Term
        int wdayIdx = line.indexOf("星期", dayEnd);
        if (wdayIdx < 0) continue;
        // "星期" (6 bytes) + 1 Chinese weekday char (3 bytes) = 9 bytes
        int afterWday = wdayIdx + 9;
        if (afterWday >= static_cast<int>(line.length())) continue;

        String term = line.substring(afterWday);
        term.trim();
        if (term.isEmpty()) continue;

        char isoBuf[11];
        snprintf(isoBuf, sizeof(isoBuf), "%04d-%02d-%02d", y, m, d);
        outTerms[count].isoDate = String(isoBuf);
        outTerms[count].term = term;
        ++count;
    }

    http.end();
    Serial.printf("[Calendar] Loaded %u solar terms from T%dc.txt\n", static_cast<unsigned>(count), year);
    return count;
}

bool syncHolidays() {
    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    if (!http.begin(client, "https://www.1823.gov.hk/common/ical/tc.json")) {
        return false;
    }
    http.setTimeout(12000);
    int code = http.GET();
    if (code != HTTP_CODE_OK) {
        Serial.printf("[Calendar] tc.json HTTP %d\n", code);
        http.end();
        return false;
    }

    String payload = http.getString();
    http.end();

    // Strip UTF-8 BOM (0xEF 0xBB 0xBF) if present
    if (payload.length() >= 3 &&
        static_cast<uint8_t>(payload[0]) == 0xEF &&
        static_cast<uint8_t>(payload[1]) == 0xBB &&
        static_cast<uint8_t>(payload[2]) == 0xBF) {
        payload = payload.substring(3);
    }

    JsonDocument filter;
    filter["vcalendar"][0]["vevent"][0]["dtstart"][0] = true;
    filter["vcalendar"][0]["vevent"][0]["summary"] = true;

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, payload, DeserializationOption::Filter(filter));
    if (err) {
        Serial.printf("[Calendar] tc.json parse err: %s (len=%u)\n", err.c_str(), static_cast<unsigned>(payload.length()));
        return false;
    }

    File f = LittleFS.open(HOLIDAYS_PATH, FILE_WRITE);
    if (!f) return false;

    JsonArray events = doc["vcalendar"][0]["vevent"].as<JsonArray>();
    size_t written = 0;
    for (JsonObject ev : events) {
        const char* dt = ev["dtstart"][0] | "";
        const char* summary = ev["summary"] | "";
        if (strlen(dt) == 8 && strlen(summary) > 0) {
            f.print(dt);
            f.print('|');
            f.println(summary);
            ++written;
        }
    }
    f.close();
    Serial.printf("[Calendar] Saved %u holidays to %s\n", static_cast<unsigned>(written), HOLIDAYS_PATH);
    return written > 0;
}

bool syncLunar(int year) {
    SolarTermEntry solarTerms[32];
    size_t solarTermCount = fetchSolarTerms(year, solarTerms, 32);

    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    String url = "https://data.weather.gov.hk/weatherAPI/hko_data/calendar/nongli_calendar_" + String(year) + ".csv";
    if (!http.begin(client, url)) {
        return false;
    }
    http.setTimeout(12000);
    int code = http.GET();
    if (code != HTTP_CODE_OK) {
        Serial.printf("[Calendar] nongli_calendar_%d.csv HTTP %d\n", year, code);
        http.end();
        return false;
    }

    File f = LittleFS.open(LUNAR_PATH, FILE_WRITE);
    if (!f) {
        http.end();
        return false;
    }

    WiFiClient* stream = http.getStreamPtr();
    bool isHeader = true;
    size_t written = 0;
    unsigned long lastDataMs = millis();

    while (http.connected() || stream->available()) {
        if (!stream->available()) {
            if (millis() - lastDataMs > 3000) break;
            delay(5);
            continue;
        }
        lastDataMs = millis();

        String line = stream->readStringUntil('\n');
        line.trim();
        if (line.isEmpty()) continue;
        if (isHeader) {
            isHeader = false;
            continue;
        }

        // Format: D-MMM-YY,GanZhi,Zodiac,LunarMonth,LunarDate[,SolarTerm]
        int c1 = line.indexOf(',');
        int c2 = line.indexOf(',', c1 + 1);
        int c3 = line.indexOf(',', c2 + 1);
        int c4 = line.indexOf(',', c3 + 1);
        if (c1 < 0 || c2 < 0 || c3 < 0 || c4 < 0) continue;

        String isoDate = normalizeCsvDateIso(line.substring(0, c1));
        if (isoDate.isEmpty()) continue;

        String lMonth = line.substring(c3 + 1, c4);
        lMonth.trim();

        int c5 = line.indexOf(',', c4 + 1);
        String lDate;
        String solarTerm;
        if (c5 >= 0) {
            lDate = line.substring(c4 + 1, c5);
            solarTerm = line.substring(c5 + 1);
            int c6 = solarTerm.indexOf(',');
            if (c6 >= 0) {
                solarTerm = solarTerm.substring(0, c6);
            }
        } else {
            lDate = line.substring(c4 + 1);
        }
        lDate.trim();
        solarTerm.trim();

        // Merge Solar Term from T{year}c.txt if CSV didn't include a 6th column
        if (solarTerm.isEmpty()) {
            for (size_t i = 0; i < solarTermCount; ++i) {
                if (solarTerms[i].isoDate == isoDate) {
                    solarTerm = solarTerms[i].term;
                    break;
                }
            }
        }

        String lunarMonthDay = stripGanZhiYearPrefix(lMonth + lDate);

        // Store as YYYY-MM-DD|LunarMonthDay|SolarTerm (or trailing | when empty)
        f.print(isoDate);
        f.print('|');
        f.print(lunarMonthDay);
        f.print('|');
        f.println(solarTerm);
        ++written;
    }

    f.close();
    http.end();
    Serial.printf("[Calendar] Saved %u lunar days to %s\n", static_cast<unsigned>(written), LUNAR_PATH);
    return written > 0;
}
} // namespace

bool CalendarCache::begin() {
    return LittleFS.begin(true);
}

bool CalendarCache::syncYear(int year) {
    bool okHol = syncHolidays();
    bool okLun = syncLunar(year);
    return okHol && okLun;
}

bool CalendarCache::isHoliday(const String& yyyymmdd, String& outSummary) const {
    File f = LittleFS.open(HOLIDAYS_PATH, FILE_READ);
    if (!f) return false;

    String prefix = yyyymmdd + "|";
    while (f.available()) {
        String line = f.readStringUntil('\n');
        line.trim();
        if (line.startsWith(prefix)) {
            outSummary = line.substring(prefix.length());
            f.close();
            return true;
        }
    }
    f.close();
    return false;
}

bool CalendarCache::getLunarInfo(const String& isoDate, LunarInfo& outInfo) const {
    outInfo.lunarDate = "";
    outInfo.solarTerm = "";

    File f = LittleFS.open(LUNAR_PATH, FILE_READ);
    if (!f) return false;

    String prefix = isoDate + "|";
    while (f.available()) {
        String line = f.readStringUntil('\n');
        line.trim();
        if (line.startsWith(prefix)) {
            String rest = line.substring(prefix.length());
            int sep = rest.indexOf('|');
            if (sep >= 0) {
                outInfo.lunarDate = stripGanZhiYearPrefix(rest.substring(0, sep));
                outInfo.solarTerm = rest.substring(sep + 1);
                outInfo.solarTerm.trim();
            } else {
                outInfo.lunarDate = stripGanZhiYearPrefix(rest);
            }
            f.close();
            return true;
        }
    }
    f.close();
    return false;
}

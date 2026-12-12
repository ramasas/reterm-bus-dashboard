#include "bus_api.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

namespace {
// Parse ISO-8601 timestamp "YYYY-MM-DDTHH:MM:SS+08:00" into epoch seconds (HKT UTC+8)
bool parseIso8601Hkt(const char* iso, time_t& outEpoch) {
    if (!iso || strlen(iso) < 19) return false;
    struct tm t = {};
    int year = 0, mon = 0, day = 0, hour = 0, min = 0, sec = 0;
    if (sscanf(iso, "%d-%d-%dT%d:%d:%d", &year, &mon, &day, &hour, &min, &sec) != 6) {
        return false;
    }
    t.tm_year = year - 1900;
    t.tm_mon = mon - 1;
    t.tm_mday = day;
    t.tm_hour = hour;
    t.tm_min = min;
    t.tm_sec = sec;
    t.tm_isdst = -1;
    outEpoch = mktime(&t);
    return outEpoch != static_cast<time_t>(-1);
}
} // namespace

BusEtaResult BusApi::fetchEta(const BusRouteSlot& slot, time_t nowEpoch) {
    BusEtaResult result;
    if (slot.operatorCode.isEmpty() || slot.route.isEmpty() || slot.stopId.isEmpty()) {
        return result;
    }

    String routeUpper = slot.route;
    routeUpper.toUpperCase();
    String stopUpper = slot.stopId;
    stopUpper.toUpperCase();

    String url;
    if (slot.operatorCode == "KMB") {
        url = "https://data.etabus.gov.hk/v1/transport/kmb/eta/" + stopUpper + "/" + routeUpper + "/1";
    } else if (slot.operatorCode == "CTB") {
        url = "https://rt.data.gov.hk/v2/transport/citybus/eta/CTB/" + stopUpper + "/" + routeUpper;
    } else {
        return result;
    }

    WiFiClientSecure client;
    client.setInsecure();

    HTTPClient http;
    if (!http.begin(client, url)) {
        Serial.printf("[BusApi] %s %s http.begin failed\n", slot.operatorCode.c_str(), routeUpper.c_str());
        return result;
    }
    http.setTimeout(10000);

    int httpCode = http.GET();
    if (httpCode != HTTP_CODE_OK) {
        Serial.printf("[BusApi] %s %s (%s) HTTP %d\n", slot.operatorCode.c_str(), routeUpper.c_str(), stopUpper.c_str(), httpCode);
        http.end();
        return result;
    }

    String payload = http.getString();
    http.end();

    JsonDocument filter;
    filter["data"][0]["eta"] = true;

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, payload, DeserializationOption::Filter(filter));

    if (err) {
        Serial.printf("[BusApi] %s %s JSON err: %s (len=%u)\n", slot.operatorCode.c_str(), routeUpper.c_str(), err.c_str(), static_cast<unsigned>(payload.length()));
        return result;
    }

    JsonArray data = doc["data"].as<JsonArray>();
    if (data.isNull() || data.size() == 0) {
        Serial.printf("[BusApi] %s %s (%s) empty data (len=%u)\n", slot.operatorCode.c_str(), routeUpper.c_str(), stopUpper.c_str(), static_cast<unsigned>(payload.length()));
        return result;
    }

    for (JsonObject item : data) {
        const char* etaStr = item["eta"] | "";
        time_t etaEpoch = 0;
        if (parseIso8601Hkt(etaStr, etaEpoch)) {
            int diffMin = static_cast<int>((etaEpoch - nowEpoch) / 60);
            if (diffMin < 0) diffMin = 0;
            if (!result.valid) {
                result.valid = true;
                result.etaMinutes = diffMin;
                Serial.printf("[BusApi] %s %s (%s) -> %d min (eta=%s)\n",
                              slot.operatorCode.c_str(), routeUpper.c_str(), stopUpper.c_str(), diffMin, etaStr);
            } else {
                result.nextEtaMinutes = diffMin;
                Serial.printf("[BusApi] %s %s (%s) next -> %d min (eta=%s)\n",
                              slot.operatorCode.c_str(), routeUpper.c_str(), stopUpper.c_str(), diffMin, etaStr);
                break;
            }
        }
    }

    if (!result.valid) {
        Serial.printf("[BusApi] %s %s (%s) no valid eta in %u entries\n",
                      slot.operatorCode.c_str(), routeUpper.c_str(), stopUpper.c_str(), static_cast<unsigned>(data.size()));
    }

    return result;
}

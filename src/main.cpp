#include <Arduino.h>
#include <WiFi.h>
#include <Wire.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>
#include <ctime>

#include "admin_portal.h"
#include "bus_api.h"
#include "calendar_cache.h"
#include "config_manager.h"
#include "display_ui.h"
#include "pin_config.h"

RTC_DATA_ATTR int cachedEtas[MAX_BUS_SLOTS] = {-1, -1, -1, -1, -1};
RTC_DATA_ATTR int cachedNextEtas[MAX_BUS_SLOTS] = {-1, -1, -1, -1, -1};
RTC_DATA_ATTR uint32_t sleepCycles = 0;
RTC_DATA_ATTR bool wasSleeping = false;
RTC_DATA_ATTR int lastFullRefreshYday = -1;

namespace {
constexpr uint64_t ONE_MIN_US = 60ULL * 1000000ULL;
constexpr long HKT_OFFSET_SEC = 8 * 3600;

bool connectWifiAndSyncTime(const AppConfig& cfg, struct tm& timeInfo, time_t& nowEpoch) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(cfg.wifiSsid.c_str(), cfg.wifiPass.c_str());

    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) {
        delay(200);
    }
    if (WiFi.status() != WL_CONNECTED) {
        return false;
    }

    configTime(HKT_OFFSET_SEC, 0, "stdtime.gov.hk", "pool.ntp.org", "time.google.com");
    if (!getLocalTime(&timeInfo, 15000)) {
        return false;
    }
    if (timeInfo.tm_year < 120) {
        return false;
    }
    time(&nowEpoch);
    return true;
}

uint64_t secondsUntilNext0700OrMidnight(const struct tm& t) {
    int nowSec = t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec;
    int target0700 = 7 * 3600;
    if (nowSec < target0700) {
        return static_cast<uint64_t>(target0700 - nowSec);
    }
    // Sleep until next midnight check (24:00:00)
    return static_cast<uint64_t>(24 * 3600 - nowSec);
}

int readBatteryPercent() {
    pinMode(BAT_EN_PIN, OUTPUT);
    digitalWrite(BAT_EN_PIN, HIGH);
    delay(20);
    analogReadResolution(12);
    analogSetPinAttenuation(BAT_ADC_PIN, ADC_11db);

    uint32_t mvSum = 0;
    for (int i = 0; i < 4; ++i) {
        mvSum += analogReadMilliVolts(BAT_ADC_PIN);
        delay(5);
    }
    digitalWrite(BAT_EN_PIN, LOW);

    float volts = (mvSum / 4.0f) * 2.0f / 1000.0f;
    if (volts >= 4.15f) return 100;
    if (volts <= 3.35f) return 0;
    return static_cast<int>(((volts - 3.35f) / (4.15f - 3.35f)) * 100.0f + 0.5f);
}

uint8_t sht40Crc8(const uint8_t* data, size_t len) {
    uint8_t crc = 0xFF;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            crc = (crc & 0x80) ? static_cast<uint8_t>((crc << 1) ^ 0x31) : static_cast<uint8_t>(crc << 1);
        }
    }
    return crc;
}

bool readSht40(float& outTempC, float& outHumidityPct) {
    Wire.begin(SHT40_SDA_PIN, SHT40_SCL_PIN);
    Wire.beginTransmission(SHT40_I2C_ADDR);
    Wire.write(0xFD); // High-precision measurement
    if (Wire.endTransmission() != 0) {
        return false;
    }
    delay(12);

    if (Wire.requestFrom(static_cast<uint8_t>(SHT40_I2C_ADDR), static_cast<uint8_t>(6)) != 6) {
        return false;
    }
    uint8_t buf[6];
    for (int i = 0; i < 6; ++i) {
        buf[i] = static_cast<uint8_t>(Wire.read());
    }
    if (sht40Crc8(buf, 2) != buf[2] || sht40Crc8(buf + 3, 2) != buf[5]) {
        return false;
    }

    uint16_t tRaw = (static_cast<uint16_t>(buf[0]) << 8) | buf[1];
    uint16_t rhRaw = (static_cast<uint16_t>(buf[3]) << 8) | buf[4];
    outTempC = -45.0f + 175.0f * (static_cast<float>(tRaw) / 65535.0f);
    outHumidityPct = -6.0f + 125.0f * (static_cast<float>(rhRaw) / 65535.0f);
    if (outHumidityPct < 0.0f) outHumidityPct = 0.0f;
    if (outHumidityPct > 100.0f) outHumidityPct = 100.0f;
    return true;
}
} // namespace

void setup() {
    Serial.begin(115200);
    rtc_gpio_deinit(static_cast<gpio_num_t>(REFRESH_BTN_PIN));
    pinMode(ADMIN_BTN_PIN, INPUT_PULLUP);
    pinMode(5, INPUT_PULLUP); // Also allow KEY2 (GPIO 5) to trigger setup portal
    pinMode(REFRESH_BTN_PIN, INPUT_PULLUP);
    delay(20);

    Serial.printf("\n[Boot] wakeCause=%d, ADMIN(GPIO%d)=%d, KEY2(GPIO5)=%d, REFRESH(GPIO%d)=%d\n",
                  static_cast<int>(esp_sleep_get_wakeup_cause()),
                  ADMIN_BTN_PIN, digitalRead(ADMIN_BTN_PIN),
                  digitalRead(5),
                  REFRESH_BTN_PIN, digitalRead(REFRESH_BTN_PIN));

    ConfigManager configMgr;
    AppConfig cfg;
    configMgr.load(cfg);

    if (digitalRead(ADMIN_BTN_PIN) == LOW || digitalRead(5) == LOW || !configMgr.hasWifiCredentials(cfg)) {
        Serial.println("[Boot] Entering AdminPortal (E1001_Bus_Setup)...");
        AdminPortal portal;
        portal.run(configMgr, cfg);
    }

    CalendarCache calCache;
    calCache.begin();

    esp_sleep_wakeup_cause_t wakeCause = esp_sleep_get_wakeup_cause();
    bool isManualWake = (wakeCause == ESP_SLEEP_WAKEUP_EXT0);
    bool isColdBoot = (wakeCause == ESP_SLEEP_WAKEUP_UNDEFINED);
    bool isTimerWake = (wakeCause == ESP_SLEEP_WAKEUP_TIMER);

    DisplayUI displayUI;
    displayUI.begin(isTimerWake);

    setenv("TZ", "HKT-8", 1);
    tzset();

    struct tm timeInfo = {};
    time_t nowEpoch = 0;
    bool needWifi = isColdBoot || isManualWake || (sleepCycles % 2 == 0);

    bool timeSynced = false;
    if (needWifi) {
        if (connectWifiAndSyncTime(cfg, timeInfo, nowEpoch)) {
            timeSynced = true;
            int currentYear = timeInfo.tm_year + 1900;
            if (currentYear != cfg.cachedYear) {
                if (calCache.syncYear(currentYear)) {
                    cfg.cachedYear = currentYear;
                    configMgr.saveCachedYear(currentYear);
                }
            }
        } else {
            Serial.println("[Boot] Wi-Fi/NTP sync failed; checking RTC fallback.");
            if (isColdBoot) {
                Serial.println("[Boot] Cold boot Wi-Fi failed; opening AdminPortal (E1001_Bus_Setup) for 3 min...");
                AdminPortal portal;
                portal.run(configMgr, cfg, 180000);
            }
            time(&nowEpoch);
            localtime_r(&nowEpoch, &timeInfo);
            timeSynced = (timeInfo.tm_year >= 120);
        }
    } else {
        time(&nowEpoch);
        localtime_r(&nowEpoch, &timeInfo);
        timeSynced = (timeInfo.tm_year >= 120);
    }

    if (!timeSynced) {
        // Fallback to safe placeholder if RTC has never synced yet, and retry in 1 minute
        timeInfo.tm_year = 2026 - 1900;
        timeInfo.tm_mon = 0;
        timeInfo.tm_mday = 1;
        timeInfo.tm_wday = 4;
    }

    char yyyymmdd[9];
    snprintf(yyyymmdd, sizeof(yyyymmdd), "%04d%02d%02d",
             timeInfo.tm_year + 1900, timeInfo.tm_mon + 1, timeInfo.tm_mday);

    char isoDate[11];
    snprintf(isoDate, sizeof(isoDate), "%04d-%02d-%02d",
             timeInfo.tm_year + 1900, timeInfo.tm_mon + 1, timeInfo.tm_mday);

    String holidayName;
    bool holiday = calCache.isHoliday(String(yyyymmdd), holidayName);

    LunarInfo lunarInfo;
    calCache.getLunarInfo(String(isoDate), lunarInfo);

    // Active auto-refresh every day (including weekends & public holidays) from 07:00 to 20:59 HKT
    bool isActiveHours = (timeInfo.tm_hour >= 7 && timeInfo.tm_hour < 21);
    bool activeUpdate = isActiveHours || isManualWake;

    Serial.printf("[State] date=%s %02d:%02d wday=%d holiday=%d lunar='%s' solar='%s' active=%d\n",
                  isoDate, timeInfo.tm_hour, timeInfo.tm_min, timeInfo.tm_wday,
                  holiday ? 1 : 0, lunarInfo.lunarDate.c_str(), lunarInfo.solarTerm.c_str(),
                  activeUpdate ? 1 : 0);

    DisplayData uiData;
    uiData.year = timeInfo.tm_year + 1900;
    uiData.month = timeInfo.tm_mon + 1;
    uiData.day = timeInfo.tm_mday;
    uiData.wday = timeInfo.tm_wday;
    uiData.lunarDate = lunarInfo.lunarDate;
    uiData.solarTerm = lunarInfo.solarTerm;
    uiData.holidayName = holidayName;
    uiData.isHoliday = holiday;
    uiData.batteryPercent = readBatteryPercent();
    uiData.hasEnvData = readSht40(uiData.temperatureC, uiData.humidityPct);
    if (uiData.hasEnvData) {
        Serial.printf("[Env] temp=%.1fC hum=%.0f%%\n", uiData.temperatureC, uiData.humidityPct);
    } else {
        Serial.println("[Env] SHT40 read failed.");
    }
    for (size_t i = 0; i < MAX_BUS_SLOTS; ++i) {
        uiData.slots[i] = cfg.slots[i];
    }

    bool isNewDay = timeSynced && (lastFullRefreshYday != timeInfo.tm_yday);
    bool isFirstActiveWake = activeUpdate && wasSleeping;
    bool isHalfHourMark = activeUpdate && timeSynced && (timeInfo.tm_min == 0 || timeInfo.tm_min == 30);
    bool needFullRefresh = isColdBoot || isManualWake || isNewDay || isFirstActiveWake || isHalfHourMark;
    uiData.partialRightPanel = !needFullRefresh;

    if (activeUpdate) {
        if (needWifi && WiFi.status() == WL_CONNECTED) {
            BusApi busApi;
            for (size_t i = 0; i < MAX_BUS_SLOTS; ++i) {
                BusEtaResult res = busApi.fetchEta(cfg.slots[i], nowEpoch);
                cachedEtas[i] = res.valid ? res.etaMinutes : -1;
                cachedNextEtas[i] = res.valid ? res.nextEtaMinutes : -1;
            }
        } else {
            for (size_t i = 0; i < MAX_BUS_SLOTS; ++i) {
                if (cachedEtas[i] > 0) {
                    cachedEtas[i] -= 1;
                }
                if (cachedNextEtas[i] > 0) {
                    cachedNextEtas[i] -= 1;
                }
            }
        }
        uiData.isSleeping = false;
        for (size_t i = 0; i < MAX_BUS_SLOTS; ++i) {
            uiData.cachedEtas[i] = cachedEtas[i];
            uiData.cachedNextEtas[i] = cachedNextEtas[i];
        }
        displayUI.render(uiData);
        wasSleeping = false;
        if (needFullRefresh && timeSynced) {
            lastFullRefreshYday = timeInfo.tm_yday;
        }
        if (timeSynced) {
            ++sleepCycles;
        } else {
            sleepCycles = 0;
        }
        esp_sleep_enable_timer_wakeup(ONE_MIN_US);
    } else {
        uiData.isSleeping = true;
        for (size_t i = 0; i < MAX_BUS_SLOTS; ++i) {
            uiData.cachedEtas[i] = cachedEtas[i];
            uiData.cachedNextEtas[i] = cachedNextEtas[i];
        }
        displayUI.render(uiData);
        wasSleeping = true;
        if (needFullRefresh && timeSynced) {
            lastFullRefreshYday = timeInfo.tm_yday;
        }
        uint64_t sleepSec = timeSynced ? secondsUntilNext0700OrMidnight(timeInfo) : 60;
        if (!timeSynced) {
            sleepCycles = 0;
        }
        esp_sleep_enable_timer_wakeup(sleepSec * 1000000ULL);
    }

    if (digitalRead(REFRESH_BTN_PIN) == HIGH) {
        const gpio_num_t wakePin = static_cast<gpio_num_t>(REFRESH_BTN_PIN);
        rtc_gpio_init(wakePin);
        rtc_gpio_set_direction(wakePin, RTC_GPIO_MODE_INPUT_ONLY);
        rtc_gpio_pullup_en(wakePin);
        rtc_gpio_pulldown_dis(wakePin);
        esp_sleep_enable_ext0_wakeup(wakePin, 0);
    } else {
        Serial.println("[Sleep] REFRESH_BTN_PIN is LOW; skipping EXT0 wakeup to prevent wake loop.");
    }
    displayUI.hibernate();
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    esp_deep_sleep_start();
}

void loop() {
    // Intentionally empty: all work executes in setup() before deep sleep.
}

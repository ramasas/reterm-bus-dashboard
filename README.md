# reTerminal E1001 Hong Kong Bus & Lunar Dashboard

An ultra-low-power Hong Kong bus arrival (ETA) and Traditional Chinese Lunar Calendar dashboard built for the **Seeed Studio reTerminal E1001** (ESP32-S3 with 7.5" 800×480 1-bit monochrome e-ink display). Designed for elderly Hong Kong residents with low vision—featuring oversized high-contrast typography, zero English on screen, and single-character stop aliases.

---

## UI Mockups

### Normal Day — Awake (with Solar Term)
![Normal Day - Awake - Solar Term](Normal%20Day%20-%20Awake%20-%20Solar%20Term.png)

### Normal Day — Awake (No Solar Term)
![Normal Day - No Solar Terms](Normal%20Day%20-%20No%20Solar%20Terms.png)

### Normal Day — Sleeping (`? 分` Outside Active Hours)
![Normal Day - Sleeping](Normal%20Day%20-%20Sleeping.png)

### Public Holiday (Inverted Left Panel)
![Public Holiday](Public%20Holiday.png)

---

## Features

- **Real-time Hong Kong Bus ETAs:**
  - Supports up to **5 bus route slots** across **KMB** (`data.etabus.gov.hk`) and **Citybus (CTB)** (`rt.data.gov.hk`).
  - Displays each route with an optional **1-character Traditional Chinese stop alias** (e.g., `翠`, `樂`) and uniform `[Number] 分` ETAs (`0 分` when arriving) using monospaced **Google Sans Code** digits.
- **Traditional Chinese Lunar Calendar, Solar Terms & Holidays:**
  - Annual offline sync stored in LittleFS (`/holidays.txt` and `/lunar.txt`).
  - Fetches Hong Kong public holidays from `1823.gov.hk` (`tc.json`), Lunar Month & Day from Hong Kong Observatory Open Data (`nongli_calendar_YYYY.csv`), and all 24 Solar Terms from HKO (`T{year}c.txt`).
  - Daily holiday, Solar Term, and Lunar lookups run completely offline with Wi-Fi disabled.
  - Public holidays invert the left date panel (`#000000` background, `#FFFFFF` text) with a white header divider.
- **Smart Power Management (Deep Sleep):**
  - Active updates run **every day (including weekends and public holidays)** between **07:00 and 20:59 HKT (UTC+8)**.
  - **Alternating API / Local Decrement:** Fetches live API data on cold boot, manual wake, or even sleep cycles; on odd cycles, decrements cached ETAs locally without turning on Wi-Fi.
  - Outside active hours (21:00–06:59 HKT), displays **`? 分`** as a tactile cue to press the physical green refresh button, and sleeps until the next midnight / 07:00 HKT check.
  - Manual refresh anytime via the green **`KEY0`** button (`GPIO 3`, `EXT0` deep-sleep wakeup).
- **Web Admin Portal (`E1001_Bus_Setup`):**
  - Automatically opens on empty Wi-Fi credentials, cold-boot Wi-Fi failure, or when holding **`KEY1`** (`GPIO 4`) / **`KEY2`** (`GPIO 5`) LOW on boot.
  - Configures 2.4 GHz Wi-Fi and up to 5 bus route slots (`KMB`/`CTB`, route, stop ID, and 1-char stop alias).

---

## Hardware & Pinout

- **Device:** Seeed Studio reTerminal E1001 (ESP32-S3, 8MB OPI PSRAM, 7.5" 800×480 B/W E-Ink Display)
- **Pin Configuration** (defined in [`src/pin_config.h`](src/pin_config.h)):

| Signal | GPIO | Description |
| :--- | :---: | :--- |
| `EPD_CS` | 10 | E-Ink SPI Chip Select |
| `EPD_DC` | 11 | E-Ink Data/Command |
| `EPD_RST` | 12 | E-Ink Reset |
| `EPD_BUSY` | 13 | E-Ink Busy Status |
| `EPD_SCK` | 7 | E-Ink SPI Clock |
| `EPD_MOSI` | 9 | E-Ink SPI MOSI |
| `ADMIN_BTN_PIN` | 4 | `KEY1` (Arrow button) — Hold LOW on boot for Setup Portal (`KEY2` / GPIO 5 also supported) |
| `REFRESH_BTN_PIN` | 3 | `KEY0` (Green button) — Manual refresh (`EXT0` wakeup with RTC pull-up) |

---

## Project Structure

```text
├── platformio.ini              # PlatformIO configuration (ESP32-S3, LittleFS, LVGL 8.4, GxEPD2, ArduinoJson)
├── include/
│   └── lv_conf.h               # LVGL 1-bit monochrome (LV_COLOR_DEPTH 1) & Flex layout configuration
├── src/
│   ├── main.cpp                # Wake cycle orchestration, NTP sync & deep sleep entry
│   ├── pin_config.h            # GPIO pinout & GxEPD2 display driver definition
│   ├── config_manager.h/.cpp   # NVS Preferences storage (Wi-Fi, year, 5 bus slots + 1-char stop alias)
│   ├── admin_portal.h/.cpp     # SoftAP (E1001_Bus_Setup) & WebServer setup UI
│   ├── calendar_cache.h/.cpp   # Annual 1823 tc.json & HKO lunar/solar-term sync + LittleFS lookup
│   ├── bus_api.h/.cpp          # KMB & Citybus HTTPClient + ArduinoJson v7 parser
│   ├── display_ui.h/.cpp       # LVGL 8.4 (800×480 PSRAM framebuffer) + GxEPD2 1-bit renderer
│   └── fonts/                  # 1-bit monochrome LVGL C fonts (Google Sans Code, Noto Sans CJK TC, Condensed Black)
└── *.png                       # UI mockup designs
```

---

## Getting Started

### Prerequisites
- [PlatformIO](https://platformio.org/) (CLI or VS Code extension)

### Build & Upload
```bash
# Build firmware
pio run

# Upload firmware to reTerminal E1001
pio run --target upload

# Open serial monitor (115200 baud)
pio device monitor
```

### Initial Setup
1. On first boot (or if Wi-Fi fails on cold boot, or while holding `KEY1` / GPIO 4 or `KEY2` / GPIO 5 on boot), the device starts a Wi-Fi Access Point named **`E1001_Bus_Setup`**.
2. Connect to `E1001_Bus_Setup` and open `http://192.168.4.1` in your browser.
3. Enter your **2.4 GHz** Wi-Fi SSID/password and configure up to 5 bus routes (`KMB` or `CTB`, route number, stop ID, and optional 1-character Traditional Chinese stop alias).
4. Save and reboot. The device will sync the annual holiday, Solar Term, and Lunar calendar data and begin displaying live bus ETAs.

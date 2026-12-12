# reTerminal E1001 Hong Kong Bus & Lunar Dashboard

An ultra-low-power Hong Kong bus arrival (ETA) and Traditional Chinese Lunar Calendar dashboard built for the **Seeed Studio reTerminal E1001** (ESP32-S3 with 7.5" 800×480 monochrome e-ink display).

---

## UI Mockups

### Normal Day — Awake (with Solar Term)
![Normal Day - Awake - Solar Term](Normal%20Day%20-%20Awake%20-%20Solar%20Term.png)

### Normal Day — Awake (No Solar Term)
![Normal Day - No Solar Terms](Normal%20Day%20-%20No%20Solar%20Terms.png)

### Normal Day — Sleeping (`[Zzz]` Outside Commute Hours)
![Normal Day - Sleeping](Normal%20Day%20-%20Sleeping.png)

### Public Holiday
![Public Holiday](Public%20Holiday.png)

---

## Features

- **Real-time Hong Kong Bus ETAs:** Supports up to **5 bus route slots** across **KMB** (`data.etabus.gov.hk`) and **Citybus (CTB)** (`rt.data.gov.hk`).
- **Traditional Chinese Lunar Calendar & Holidays:**
  - Annual offline sync stored in LittleFS (`/holidays.txt` and `/lunar.txt`).
  - Fetches Hong Kong public holidays from `1823.gov.hk` and Lunar calendar / Solar Terms from Hong Kong Observatory (`nongli_calendar_YYYY.csv`).
  - Daily holiday and Lunar lookups run completely offline with Wi-Fi disabled.
- **Smart Power Management (Deep Sleep):**
  - Active updates run only on **non-holiday weekdays** between **07:00 and 08:59 HKT (UTC+8)**.
  - **Alternating API / Local Decrement:** Fetches live API data on cold boot, manual wake, or even sleep cycles; on odd cycles, decrements cached ETAs locally without turning on Wi-Fi.
  - Outside commute hours, displays the `[Zzz]` sleeping indicator and sleeps until the next 07:00 HKT (or midnight check).
  - Manual refresh anytime via the physical `REFRESH_BTN_PIN` (`EXT0` deep-sleep wakeup).
- **Web Admin Portal:**
  - Hold `ADMIN_BTN_PIN` LOW on boot (or boot with empty Wi-Fi credentials) to start a Wi-Fi SoftAP (`E1001_Bus_Setup`) with a web form to configure Wi-Fi and up to 5 bus routes.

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
| `ADMIN_BTN_PIN` | 4 | KEY1 (Top-left) — Hold LOW on boot for Setup Portal |
| `REFRESH_BTN_PIN` | 3 | KEY0 (Green) — Manual refresh (`EXT0` wakeup) |

---

## Project Structure

```text
├── platformio.ini          # PlatformIO configuration (ESP32-S3, LittleFS, libraries)
├── src/
│   ├── main.cpp            # Wake cycle orchestration & deep sleep entry
│   ├── pin_config.h        # GPIO pinout & GxEPD2 display driver definition
│   ├── config_manager.h/.cpp   # NVS Preferences storage (Wi-Fi, year, 5 bus slots)
│   ├── admin_portal.h/.cpp     # SoftAP (E1001_Bus_Setup) & WebServer setup UI
│   ├── calendar_cache.h/.cpp   # Annual 1823/HKO sync & LittleFS offline lookup
│   ├── bus_api.h/.cpp          # KMB & Citybus HTTPClient + ArduinoJson v7 parser
│   └── display_ui.h/.cpp       # GxEPD2 + U8g2 Traditional Chinese UI renderer
└── *.png                   # UI mockup designs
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
1. On first boot (or while holding `KEY1` / GPIO 4 on boot), the device starts a Wi-Fi Access Point named **`E1001_Bus_Setup`**.
2. Connect to `E1001_Bus_Setup` and open `http://192.168.4.1` in your browser.
3. Enter your Wi-Fi SSID/password and configure up to 5 bus routes (`KMB` or `CTB`, route number, and stop ID).
4. Save and reboot. The device will sync the annual holiday & Lunar calendar data and begin displaying live bus ETAs.

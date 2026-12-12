#pragma once

#include <GxEPD2_BW.h>

// ============================================================================
// Seeed Studio reTerminal E1001 (ESP32-S3 + 7.5" 800x480 B/W E-Ink Display)
// Adjust GPIOs below if your hardware revision uses different pin mappings.
// ============================================================================

// SPI E-Ink Display Pins
#define EPD_CS   10
#define EPD_DC   11
#define EPD_RST  12
#define EPD_BUSY 13
#define EPD_SCK  7
#define EPD_MOSI 9

// Physical Buttons (Active LOW with internal pull-up)
#define ADMIN_BTN_PIN   4   // KEY1 (Top-left button, GPIO 4) - Hold LOW on boot to enter Wi-Fi/Route Setup Portal
#define REFRESH_BTN_PIN 3   // KEY0 (Green button, GPIO 3) - RTC-capable GPIO for EXT0 deep-sleep wakeup

// Battery Voltage Monitoring (10k/10k divider on GPIO 1, load switch enable on GPIO 21)
#define BAT_ADC_PIN 1
#define BAT_EN_PIN  21

// Built-in Temperature & Humidity Sensor (Sensirion SHT40 on internal I2C)
#define SHT40_SDA_PIN  19
#define SHT40_SCL_PIN  20
#define SHT40_I2C_ADDR 0x44

// Display Driver Type (7.5" 800x480 monochrome B/W)
using DisplayType = GxEPD2_BW<GxEPD2_750_T7, GxEPD2_750_T7::HEIGHT>;
extern DisplayType display;

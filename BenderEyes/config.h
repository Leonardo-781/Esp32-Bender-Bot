#pragma once
#include <Arduino.h>

// ============================================================
// BENDER EYES - HARDWARE CONFIGURATION (ESP32 DevKit v1)
// ============================================================

// Shared VSPI Bus for 2x GC9A01 1.28" 240x240 Round TFT Displays
#define PIN_TFT_SCLK      18   // SCL (shared - D18)
#define PIN_TFT_MOSI      23   // SDA (shared - D23)
#define PIN_TFT_MISO      -1   // Not used by GC9A01
#define PIN_TFT_DC        21   // DC  (shared - D21)
#define PIN_TFT_RST       22   // RES (shared - D22, pulsed once manually)
#define PIN_TFT_CS_LEFT   5    // CS  (Olho Esquerdo - D5)
#define PIN_TFT_CS_RIGHT  4    // CS  (Olho Direito  - D4)
#define PIN_TFT_BLK       -1   // Opcional: ligar BLK dos displays direto no 3V3

// SPI speeds: Init runs at ultra-safe 8 MHz; pixel streaming defaults to 40 MHz (toggleable to 24 MHz in Web UI)
#define TFT_SPI_INIT_HZ   8000000
#define TFT_SPI_FAST_HZ   40000000
#define TFT_SPI_SAFE_HZ   24000000

// Antenna Touch on GPIO 32 (supports BOTH native ESP32 capacitive wire AND digital TTP223!)
#define PIN_ANTENNA_TOUCH   32
#define TOUCH_LONG_PRESS_MS 850 // Hold >= 0.85s -> Electric Shock + Angry; quick tap -> Next Mood!

// ============================================================
// AUDIO HARDWARE: MAX98357A (I2S) + MICROSD READER (HSPI)
// ============================================================
#define ENABLE_I2S_AUDIO    1   // MAX98357A I2S Amplifier (DMA on Core 0)
#define PIN_I2S_BCLK        26  // D26 -> MAX98357A BCLK
#define PIN_I2S_LRC         25  // D25 -> MAX98357A LRC
#define PIN_I2S_DIN         27  // D27 -> MAX98357A DIN

#define ENABLE_SD_AUDIO     1   // MicroSD Reader on separate HSPI bus (100% boot-safe, avoids GPIO 12!)
#define PIN_SD_SCK          14  // D14 -> MicroSD SCK / CLK
#define PIN_SD_MOSI         13  // D13 -> MicroSD MOSI / DI
#define PIN_SD_MISO         16  // RX2 (GPIO 16) -> MicroSD MISO / DO
#define PIN_SD_CS           17  // TX2 (GPIO 17) -> MicroSD CS
#define SD_SPI_HZ           10000000
#define SD_SPI_SAFE_HZ      4000000

#define ENABLE_DFPLAYER     0   // Legacy option (disabled when using MAX98357A + MicroSD)
#define PIN_DF_RX           16
#define PIN_DF_TX           17

// ============================================================
// WI-FI ACCESS POINT DEFAULTS (altere a senha antes de usar em locais publicos)
// ============================================================
#define AP_SSID           "Bender-WiFi"
#define AP_PASS           "bender123"
#define MDNS_HOSTNAME     "bender"

// Display geometry & Turbo circular strip height (240 / 24 = 10 strips -> 11.5 KB RAM!)
#define EYE_WIDTH         240
#define EYE_HEIGHT        240
#define STRIP_HEIGHT      24
#define NUM_STRIPS        (EYE_HEIGHT / STRIP_HEIGHT)

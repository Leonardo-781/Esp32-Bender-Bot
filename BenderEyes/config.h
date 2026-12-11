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

// Digital Touch Sensor Module (TTP223: VCC=3V3, GND=GND, I/O -> GPIO 32)
#define PIN_ANTENNA_TOUCH   32
#define TOUCH_LONG_PRESS_MS 850 // Hold >= 0.85s -> Electric Shock + Angry; quick tap -> Next Mood!

// ============================================================
// OPTIONAL AUDIO HARDWARE (Ready to plug in later!)
// ============================================================
#define ENABLE_DFPLAYER   0    // DFPlayer Mini via UART2 (RX2=16, TX2=17)
#define PIN_DF_RX         16
#define PIN_DF_TX         17

#define ENABLE_I2S_AUDIO  0    // MAX98357A I2S Amplifier
#define PIN_I2S_BCLK      26
#define PIN_I2S_LRC       25
#define PIN_I2S_DIN       27

// ============================================================
// WI-FI ACCESS POINT DEFAULTS
// ============================================================
#define AP_SSID           "Bender-WiFi"
#define AP_PASS           "bender123"
#define MDNS_HOSTNAME     "bender"

// Display geometry & Turbo circular strip height (240 / 24 = 10 strips -> 11.5 KB RAM!)
#define EYE_WIDTH         240
#define EYE_HEIGHT        240
#define STRIP_HEIGHT      24
#define NUM_STRIPS        (EYE_HEIGHT / STRIP_HEIGHT)

#pragma once
#include <Arduino.h>

// ============================================================
// BENDER EYES - HARDWARE CONFIGURATION (ESP32 DevKit v1)
// ============================================================

// Shared VSPI Bus for 2x GC9A01 1.28" 240x240 Round TFT Displays
#define PIN_TFT_SCLK      18   // SCL (shared)
#define PIN_TFT_MOSI      23   // SDA (shared)
#define PIN_TFT_MISO      -1   // Not used by GC9A01
#define PIN_TFT_DC        21   // DC  (shared)
#define PIN_TFT_RST       22   // RES (shared - pulsed once manually before init)
#define PIN_TFT_CS_LEFT   5    // CS  (Olho Esquerdo - D5)
#define PIN_TFT_CS_RIGHT  4    // CS  (Olho Direito  - D4, evita conflito com GPIO 19 MISO!)
#define PIN_TFT_BLK       -1   // Opcional: ligar BLK dos displays direto no 3V3

// SPI speed: Init seguro em 8 MHz; pixels em 24 MHz no VSPI nativo
#define TFT_SPI_INIT_HZ   8000000
#define TFT_SPI_FREQ_HZ   24000000

// Capacitive Touch Antenna (Native ESP32 Touch9 = GPIO 32)
#define PIN_ANTENNA_TOUCH 32

// ============================================================
// OPTIONAL AUDIO HARDWARE (Ready to plug in later!)
// Set ONE of these to 1 when you connect your audio module
// ============================================================
#define ENABLE_DFPLAYER   0    // DFPlayer Mini via UART2 (RX2=16, TX2=17)
#define PIN_DF_RX         16   // ESP32 RX2 <- DFPlayer TX
#define PIN_DF_TX         17   // ESP32 TX2 -> 1k resistor -> DFPlayer RX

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

// Display geometry & strip DMA buffer size
#define EYE_WIDTH         240
#define EYE_HEIGHT        240
#define STRIP_HEIGHT      40   // 240 / 40 = 6 strips per eye (2 x 19.2 KB DMA buffers)
#define NUM_STRIPS        (EYE_HEIGHT / STRIP_HEIGHT)

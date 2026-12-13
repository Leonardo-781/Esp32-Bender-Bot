#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <math.h>
#include "config.h"
#include "bender_state.h"

#ifndef M_PI_2
#define M_PI_2 1.57079632679489661923
#endif

// ============================================================
// FAST BIG-ENDIAN SWAP565 COLOR HELPERS (Zero-copy SPI.writeBytes!)
// ============================================================
static inline uint16_t packSwap565(uint8_t r, uint8_t g, uint8_t b) {
  uint16_t c = (uint16_t)(((uint16_t)(r & 0xF8) << 8) | ((uint16_t)(g & 0xFC) << 3) | (b >> 3));
  return (uint16_t)((c >> 8) | (c << 8));
}

static inline uint16_t darkenSwap565(uint16_t sw, uint8_t scale256) {
  uint16_t c = (uint16_t)((sw >> 8) | (sw << 8));
  uint16_t r = ((c >> 11) & 0x1F) * scale256 >> 8;
  uint16_t g = ((c >> 5)  & 0x3F) * scale256 >> 8;
  uint16_t b = ( c        & 0x1F) * scale256 >> 8;
  uint16_t out = (uint16_t)((r << 11) | (g << 5) | b);
  return (uint16_t)((out >> 8) | (out << 8));
}

// ============================================================
// OFFICIAL ADAFRUIT GC9A01A INIT SEQUENCE (proven across all GC9A01 modules)
// ============================================================
static const uint8_t PROGMEM GC9A01_INIT_CMD[] = {
  0x01, 0x80,    // SWRESET + 150ms delay
  0xEF, 0,
  0xEB, 1, 0x14,
  0xFE, 0,
  0xEF, 0,
  0xEB, 1, 0x14,
  0x84, 1, 0x40,
  0x85, 1, 0xFF,
  0x86, 1, 0xFF,
  0x87, 1, 0xFF,
  0x88, 1, 0x0A,
  0x89, 1, 0x21,
  0x8A, 1, 0x00,
  0x8B, 1, 0x80,
  0x8C, 1, 0x01,
  0x8D, 1, 0x01,
  0x8E, 1, 0xFF,
  0x8F, 1, 0xFF,
  0xB6, 2, 0x00, 0x00,
  0x36, 1, 0x48, // MADCTL: MX | BGR
  0x3A, 1, 0x05, // COLMOD: 16-bit RGB565
  0x90, 4, 0x08, 0x08, 0x08, 0x08,
  0xBD, 1, 0x06,
  0xBC, 1, 0x00,
  0xFF, 3, 0x60, 0x01, 0x04,
  0xC3, 1, 0x13,
  0xC4, 1, 0x13,
  0xC9, 1, 0x22,
  0xBE, 1, 0x11,
  0xE1, 2, 0x10, 0x0E,
  0xDF, 3, 0x21, 0x0C, 0x02,
  0xF0, 6, 0x45, 0x09, 0x08, 0x08, 0x26, 0x2A,
  0xF1, 6, 0x43, 0x70, 0x72, 0x36, 0x37, 0x6F,
  0xF2, 6, 0x45, 0x09, 0x08, 0x08, 0x26, 0x2A,
  0xF3, 6, 0x43, 0x70, 0x72, 0x36, 0x37, 0x6F,
  0xED, 2, 0x1B, 0x0B,
  0xAE, 1, 0x77,
  0xCD, 1, 0x63,
  0xE8, 1, 0x34,
  0x62, 12, 0x18, 0x0D, 0x71, 0xED, 0x70, 0x70, 0x18, 0x0F, 0x71, 0xEF, 0x70, 0x70,
  0x63, 12, 0x18, 0x11, 0x71, 0xF1, 0x70, 0x70, 0x18, 0x13, 0x71, 0xF3, 0x70, 0x70,
  0x64,  7, 0x28, 0x29, 0xF1, 0x01, 0xF1, 0x00, 0x07,
  0x66, 10, 0x3C, 0x00, 0xCD, 0x67, 0x45, 0x45, 0x10, 0x00, 0x00, 0x00,
  0x67, 10, 0x00, 0x3C, 0x00, 0x00, 0x00, 0x01, 0x54, 0x10, 0x32, 0x98,
  0x74,  7, 0x10, 0x85, 0x80, 0x00, 0x00, 0x4E, 0x00,
  0x98,  2, 0x3E, 0x07,
  0x35,  0,       // TEON
  0x21,  0,       // INVON
  0x11,  0x80,    // SLPOUT + 150ms
  0x29,  0x80,    // DISPON + 150ms
  0x00            // END
};

// Tiny crisp 5x7 bitmaps for '$', 'Z', 'z', 'E', 'R' (zero font library overhead!)
static const uint8_t GLYPH_DOLLAR[7] = { 0x04, 0x0F, 0x14, 0x0E, 0x05, 0x1E, 0x04 };
static const uint8_t GLYPH_Z_UP[7]   = { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F };
static const uint8_t GLYPH_Z_LO[7]   = { 0x00, 0x00, 0x1F, 0x02, 0x04, 0x08, 0x1F };
static const uint8_t GLYPH_E[7]      = { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F };
static const uint8_t GLYPH_R[7]      = { 0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11 };

// ============================================================
// TURBO DUAL GC9A01 EYE RENDERER
// - Native ESP32 VSPI (40 MHz pixels / 8 MHz safe init)
// - Pre-swapped Big-Endian strip buffer + SPI.writeBytes()
// - Circular horizontal strip clipping + Dirty-Strip Skipping (35-60 FPS!)
// ============================================================
class BenderEyeRenderer {
public:
  uint16_t* stripBuf = nullptr; // 240 x 24 x 2 = 11.5 KB

  // Quarter-symmetry polar LUTs (120x120 = 14.4 KB each)
  uint8_t* lutR = nullptr;
  uint8_t* lutA = nullptr;

  // Per-strip circular horizontal clipping bounds & per-row exact circular chord
  int stripX0[NUM_STRIPS];
  int stripX1[NUM_STRIPS];
  uint8_t rowHalfW[EYE_HEIGHT]; // Exact radius-118 half-width for branchless inner loops!

  // Dirty-strip signature cache [eye 0/1][strip 0..9]
  uint32_t lastStripSig[2][NUM_STRIPS];
  bool forceFullRedraw = true;
  uint32_t animNonce = 1;
  uint32_t activeSpiHz = TFT_SPI_FAST_HZ;

  uint16_t scleraLut[172];
  uint16_t firePal[256];
  uint16_t hypnoPal[256];
  uint16_t eqSegPal[24];

  static constexpr int FIRE_W = 60;
  static constexpr int FIRE_H = 64;
  uint8_t fireGrid[FIRE_W * FIRE_H];
  uint32_t lastFireStepMs = 0;

  static constexpr int EQ_BANDS = 10;
  float eqLevel[2][EQ_BANDS];
  float eqPeak[2][EQ_BANDS];
  float eqPeakVel[2][EQ_BANDS];
  float eqBeatPulse = 0.0f;

  static constexpr int MAT_COLS = 16;
  int16_t matHead[MAT_COLS];
  uint8_t matSpeed[MAT_COLS];
  uint32_t lastMatStepMs = 0;

  uint16_t colLidFill;
  uint16_t colLidBorder;
  uint16_t colBlack;
  uint16_t colWhite;

  uint32_t rngState = 0x13579BDFu;
  inline uint32_t fastRand() {
    uint32_t x = rngState;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return rngState = x;
  }

  // ---- Low-level Native VSPI GC9A01 helpers ----
  inline void sendCmd(int csPin, uint8_t cmd, const uint8_t* args = nullptr, uint8_t nArgs = 0, uint32_t freq = TFT_SPI_INIT_HZ) {
    SPI.beginTransaction(SPISettings(freq, MSBFIRST, SPI_MODE0));
    digitalWrite(csPin, LOW);
    digitalWrite(PIN_TFT_DC, LOW);
    SPI.transfer(cmd);
    if (nArgs > 0 && args != nullptr) {
      digitalWrite(PIN_TFT_DC, HIGH);
      for (uint8_t i = 0; i < nArgs; ++i) SPI.transfer(args[i]);
    }
    digitalWrite(csPin, HIGH);
    SPI.endTransaction();
  }

  void initGC9A01(int csPin) {
    const uint8_t* addr = GC9A01_INIT_CMD;
    uint8_t cmd, argBuf[16];
    while ((cmd = pgm_read_byte(addr++)) != 0x00) {
      uint8_t x = pgm_read_byte(addr++);
      uint8_t numArgs = x & 0x7F;
      for (uint8_t i = 0; i < numArgs && i < sizeof(argBuf); ++i) argBuf[i] = pgm_read_byte(addr++);
      sendCmd(csPin, cmd, argBuf, numArgs, TFT_SPI_INIT_HZ);
      if (x & 0x80) delay(150);
    }
  }

  void setRotationOnCS(int csPin, uint8_t rot) {
    static const uint8_t madctl[4] = { 0x48, 0x28, 0x88, 0xE8 };
    uint8_t val = madctl[rot & 3];
    sendCmd(csPin, 0x36, &val, 1, TFT_SPI_INIT_HZ);
  }

  void setInvertOnCS(int csPin, bool invert) {
    sendCmd(csPin, invert ? 0x21 : 0x20, nullptr, 0, TFT_SPI_INIT_HZ);
  }

  inline void pushWindow(int csPin, int x0, int y0, int w, int h, const uint16_t* swappedPixels) {
    uint16_t x1 = (uint16_t)(x0 + w - 1);
    uint16_t y1 = (uint16_t)(y0 + h - 1);
    uint8_t ca[4] = { (uint8_t)(x0 >> 8), (uint8_t)(x0 & 0xFF), (uint8_t)(x1 >> 8), (uint8_t)(x1 & 0xFF) };
    uint8_t ra[4] = { (uint8_t)(y0 >> 8), (uint8_t)(y0 & 0xFF), (uint8_t)(y1 >> 8), (uint8_t)(y1 & 0xFF) };

    SPI.beginTransaction(SPISettings(activeSpiHz, MSBFIRST, SPI_MODE0));
    digitalWrite(csPin, LOW);

    digitalWrite(PIN_TFT_DC, LOW);  SPI.transfer(0x2A);
    digitalWrite(PIN_TFT_DC, HIGH); SPI.writeBytes(ca, 4);

    digitalWrite(PIN_TFT_DC, LOW);  SPI.transfer(0x2B);
    digitalWrite(PIN_TFT_DC, HIGH); SPI.writeBytes(ra, 4);

    digitalWrite(PIN_TFT_DC, LOW);  SPI.transfer(0x2C);
    digitalWrite(PIN_TFT_DC, HIGH);
    SPI.writeBytes((const uint8_t*)swappedPixels, (uint32_t)w * h * 2);

    digitalWrite(csPin, HIGH);
    SPI.endTransaction();
  }

  // Dual-CS Hardware Broadcast: blasts the same strip to BOTH write-only GC9A01 displays simultaneously (2x FPS!)
  inline void pushWindowBoth(int x0, int y0, int w, int h, const uint16_t* swappedPixels) {
    uint16_t x1 = (uint16_t)(x0 + w - 1);
    uint16_t y1 = (uint16_t)(y0 + h - 1);
    uint8_t ca[4] = { (uint8_t)(x0 >> 8), (uint8_t)(x0 & 0xFF), (uint8_t)(x1 >> 8), (uint8_t)(x1 & 0xFF) };
    uint8_t ra[4] = { (uint8_t)(y0 >> 8), (uint8_t)(y0 & 0xFF), (uint8_t)(y1 >> 8), (uint8_t)(y1 & 0xFF) };

    SPI.beginTransaction(SPISettings(activeSpiHz, MSBFIRST, SPI_MODE0));
    digitalWrite(PIN_TFT_CS_LEFT, LOW);
    digitalWrite(PIN_TFT_CS_RIGHT, LOW);

    digitalWrite(PIN_TFT_DC, LOW);  SPI.transfer(0x2A);
    digitalWrite(PIN_TFT_DC, HIGH); SPI.writeBytes(ca, 4);

    digitalWrite(PIN_TFT_DC, LOW);  SPI.transfer(0x2B);
    digitalWrite(PIN_TFT_DC, HIGH); SPI.writeBytes(ra, 4);

    digitalWrite(PIN_TFT_DC, LOW);  SPI.transfer(0x2C);
    digitalWrite(PIN_TFT_DC, HIGH);
    SPI.writeBytes((const uint8_t*)swappedPixels, (uint32_t)w * h * 2);

    digitalWrite(PIN_TFT_CS_LEFT, HIGH);
    digitalWrite(PIN_TFT_CS_RIGHT, HIGH);
    SPI.endTransaction();
  }

  void fillScreenSolid(int csPin, uint16_t swapCol) {
    for (int i = 0; i < EYE_WIDTH * STRIP_HEIGHT; ++i) stripBuf[i] = swapCol;
    for (int s = 0; s < NUM_STRIPS; ++s) {
      pushWindow(csPin, 0, s * STRIP_HEIGHT, EYE_WIDTH, STRIP_HEIGHT, stripBuf);
    }
  }

  // ---- Ultra-fast direct drawing helpers into clipped stripBuf (stride = sw) ----
  inline void rawSetPx(int x, int y, int sx0, int y0, int sw, uint16_t c) {
    int lx = x - sx0, ly = y - y0;
    if ((unsigned)lx < (unsigned)sw && (unsigned)ly < (unsigned)STRIP_HEIGHT) {
      stripBuf[ly * sw + lx] = c;
    }
  }

  void rawFillRect(int rx, int ry, int rw, int rh, int sx0, int y0, int sw, uint16_t c) {
    int x0 = max(rx, sx0);
    int x1 = min(rx + rw - 1, sx0 + sw - 1);
    int iy0 = max(ry, y0);
    int iy1 = min(ry + rh - 1, y0 + STRIP_HEIGHT - 1);
    if (x0 > x1 || iy0 > iy1) return;
    for (int y = iy0; y <= iy1; ++y) {
      uint16_t* row = stripBuf + (y - y0) * sw + (x0 - sx0);
      int n = x1 - x0 + 1;
      for (int i = 0; i < n; ++i) row[i] = c;
    }
  }

  void rawFillRoundRect3(int rx, int ry, int rw, int rh, int sx0, int y0, int sw, uint16_t c) {
    // Crisp square with subtle 2px rounded Bender corners!
    if (rw < 8 || rh < 8) { rawFillRect(rx, ry, rw, rh, sx0, y0, sw, c); return; }
    rawFillRect(rx + 2, ry,     rw - 4, 1,      sx0, y0, sw, c);
    rawFillRect(rx + 1, ry + 1, rw - 2, 1,      sx0, y0, sw, c);
    rawFillRect(rx,     ry + 2, rw,     rh - 4, sx0, y0, sw, c);
    rawFillRect(rx + 1, ry + rh - 2, rw - 2, 1, sx0, y0, sw, c);
    rawFillRect(rx + 2, ry + rh - 1, rw - 4, 1, sx0, y0, sw, c);
  }

  void rawDrawRect(int rx, int ry, int rw, int rh, int sx0, int y0, int sw, uint16_t c) {
    rawFillRect(rx, ry, rw, 1, sx0, y0, sw, c);
    rawFillRect(rx, ry + rh - 1, rw, 1, sx0, y0, sw, c);
    rawFillRect(rx, ry, 1, rh, sx0, y0, sw, c);
    rawFillRect(rx + rw - 1, ry, 1, rh, sx0, y0, sw, c);
  }

  void rawFillCircle(int cx, int cy, int r, int sx0, int y0, int sw, uint16_t c) {
    int r2 = r * r;
    int iy0 = max(cy - r, y0);
    int iy1 = min(cy + r, y0 + STRIP_HEIGHT - 1);
    for (int y = iy0; y <= iy1; ++y) {
      int dy = y - cy;
      int dx = (int)sqrtf((float)(r2 - dy * dy));
      rawFillRect(cx - dx, y, dx * 2 + 1, 1, sx0, y0, sw, c);
    }
  }

  void rawDrawCircle(int cx, int cy, int r, int sx0, int y0, int sw, uint16_t c) {
    int x = r, y = 0, err = 1 - r;
    while (x >= y) {
      rawSetPx(cx + x, cy + y, sx0, y0, sw, c); rawSetPx(cx + y, cy + x, sx0, y0, sw, c);
      rawSetPx(cx - y, cy + x, sx0, y0, sw, c); rawSetPx(cx - x, cy + y, sx0, y0, sw, c);
      rawSetPx(cx - x, cy - y, sx0, y0, sw, c); rawSetPx(cx - y, cy - x, sx0, y0, sw, c);
      rawSetPx(cx + y, cy - x, sx0, y0, sw, c); rawSetPx(cx + x, cy - y, sx0, y0, sw, c);
      y++;
      if (err < 0) err += 2 * y + 1;
      else { x--; err += 2 * (y - x) + 1; }
    }
  }

  void rawDrawLine(int x0, int y0p, int x1, int y1p, int sx0, int y0, int sw, uint16_t c) {
    if ((y0p < y0 && y1p < y0) || (y0p >= y0 + STRIP_HEIGHT && y1p >= y0 + STRIP_HEIGHT)) return;
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1p - y0p), sy = y0p < y1p ? 1 : -1;
    int err = dx + dy;
    for (;;) {
      rawSetPx(x0, y0p, sx0, y0, sw, c);
      if (x0 == x1 && y0p == y1p) break;
      int e2 = err << 1;
      if (e2 >= dy) { err += dy; x0 += sx; }
      if (e2 <= dx) { err += dx; y0p += sy; }
    }
  }

  void rawDrawGlyph5x7(const uint8_t glyph[7], int cx, int cy, int scale, int sx0, int y0, int sw, uint16_t c) {
    int ox = cx - (5 * scale) / 2;
    int oy = cy - (7 * scale) / 2;
    if (oy + 7 * scale <= y0 || oy >= y0 + STRIP_HEIGHT) return;
    for (int row = 0; row < 7; ++row) {
      uint8_t bits = glyph[row];
      for (int col = 0; col < 5; ++col) {
        if (bits & (1 << (4 - col))) {
          rawFillRect(ox + col * scale, oy + row * scale, scale, scale, sx0, y0, sw, c);
        }
      }
    }
  }

  bool begin() {
    colLidFill   = packSwap565(24, 28, 34);
    colLidBorder = packSwap565(6, 7, 10);
    colBlack     = 0x0000;
    colWhite     = 0xFFFF;

    pinMode(2, OUTPUT);
    digitalWrite(2, HIGH);

    pinMode(PIN_TFT_CS_LEFT, OUTPUT);
    pinMode(PIN_TFT_CS_RIGHT, OUTPUT);
    pinMode(PIN_TFT_DC, OUTPUT);
    digitalWrite(PIN_TFT_CS_LEFT, HIGH);
    digitalWrite(PIN_TFT_CS_RIGHT, HIGH);
    digitalWrite(PIN_TFT_DC, HIGH);

    if (PIN_TFT_BLK >= 0) {
      pinMode(PIN_TFT_BLK, OUTPUT);
      digitalWrite(PIN_TFT_BLK, HIGH);
    }

    SPI.begin(PIN_TFT_SCLK, -1, PIN_TFT_MOSI, -1);

    if (PIN_TFT_RST >= 0) {
      pinMode(PIN_TFT_RST, OUTPUT);
      digitalWrite(PIN_TFT_RST, HIGH); delay(20);
      digitalWrite(PIN_TFT_RST, LOW);  delay(50);
      digitalWrite(PIN_TFT_RST, HIGH); delay(150);
    }

    initGC9A01(PIN_TFT_CS_LEFT);
    initGC9A01(PIN_TFT_CS_RIGHT);

    stripBuf = (uint16_t*)malloc(EYE_WIDTH * STRIP_HEIGHT * sizeof(uint16_t));
    if (!stripBuf) {
      Serial.println("[EYE] ERROR: Failed to allocate stripBuf!");
      return false;
    }

    activeSpiHz = gState.fastSpi ? TFT_SPI_FAST_HZ : TFT_SPI_SAFE_HZ;
    applyDisplaySettings(gState.rotLeft, gState.rotRight, gState.invertColors, gState.fastSpi);

    // Quick crisp boot splash (clear entire square including outside circle to pitch black!)
    fillScreenSolid(PIN_TFT_CS_LEFT,  packSwap565(247, 236, 138));
    fillScreenSolid(PIN_TFT_CS_RIGHT, packSwap565(247, 236, 138));
    delay(220);
    fillScreenSolid(PIN_TFT_CS_LEFT,  colBlack);
    fillScreenSolid(PIN_TFT_CS_RIGHT, colBlack);
    digitalWrite(2, LOW);

    buildLUTs();
    memset(fireGrid, 0, sizeof(fireGrid));
    memset(eqLevel, 0, sizeof(eqLevel));
    memset(eqPeak, 0, sizeof(eqPeak));
    memset(eqPeakVel, 0, sizeof(eqPeakVel));
    invalidateAll();
    return true;
  }

  void invalidateAll() {
    memset(lastStripSig, 0, sizeof(lastStripSig));
    forceFullRedraw = true;
  }

  void applyDisplaySettings(uint8_t rotL, uint8_t rotR, bool invert, bool fastSpi) {
    activeSpiHz = fastSpi ? TFT_SPI_FAST_HZ : TFT_SPI_SAFE_HZ;
    setRotationOnCS(PIN_TFT_CS_LEFT,  rotL);
    setRotationOnCS(PIN_TFT_CS_RIGHT, rotR);
    setInvertOnCS(PIN_TFT_CS_LEFT,  invert);
    setInvertOnCS(PIN_TFT_CS_RIGHT, invert);
    fillScreenSolid(PIN_TFT_CS_LEFT,  colBlack);
    fillScreenSolid(PIN_TFT_CS_RIGHT, colBlack);
    invalidateAll();
  }

  void buildLUTs() {
    lutR = (uint8_t*)malloc(120 * 120);
    lutA = (uint8_t*)malloc(120 * 120);

    for (int y = 0; y < 120; ++y) {
      for (int x = 0; x < 120; ++x) {
        float fx = x + 0.5f, fy = y + 0.5f;
        float r = sqrtf(fx * fx + fy * fy);
        lutR[y * 120 + x] = (r > 170.0f) ? 170 : (uint8_t)(r + 0.5f);
        float a = atan2f(fy, fx);
        uint8_t qa = (uint8_t)(a * (64.0f / (float)M_PI_2));
        lutA[y * 120 + x] = (qa > 63) ? 63 : qa;
      }
    }

    // Precompute exact per-row circular half-width (r=118) for zero-branch inner loops
    for (int y = 0; y < EYE_HEIGHT; ++y) {
      float dy = (y < 120) ? (119.5f - y) : (y - 119.5f);
      float r2 = 118.0f * 118.0f - dy * dy;
      rowHalfW[y] = (r2 > 1.0f) ? (uint8_t)min(118, (int)sqrtf(r2)) : 0;
    }

    // Precompute circular horizontal bounding box for each 24px strip (saves ~16% SPI bytes!)
    for (int s = 0; s < NUM_STRIPS; ++s) {
      int y0 = s * STRIP_HEIGHT;
      int y1 = y0 + STRIP_HEIGHT - 1;
      int dyMin = 120;
      for (int y = y0; y <= y1; ++y) {
        int d = abs(y - 120);
        if (d < dyMin) dyMin = d;
      }
      int halfW = (dyMin >= 119) ? 4 : (int)ceilf(sqrtf(120.0f * 120.0f - (float)(dyMin * dyMin))) + 2;
      int x0 = max(0, 120 - halfW) & ~1; // even aligned for fast 32-bit SPI bursts
      int x1 = min(239, 120 + halfW) | 1;
      stripX0[s] = x0;
      stripX1[s] = x1;
    }

    for (int i = 0; i < 256; ++i) {
      uint8_t r, g, b;
      if (i < 64)       { r = i * 3; g = 0; b = 0; }
      else if (i < 128) { r = 192 + (i - 64); g = (i - 64) * 2; b = 0; }
      else if (i < 192) { r = 255; g = 128 + (i - 128) * 2; b = (i - 128) / 2; }
      else              { r = 255; g = 255; int bv = 32 + (i - 192) * 3; b = (bv > 255) ? 255 : (uint8_t)bv; }
      firePal[i] = packSwap565(r, g, b);
    }

    for (int i = 0; i < 256; ++i) {
      float ph = i * (2.0f * (float)M_PI / 256.0f);
      float w1 = 0.5f + 0.5f * sinf(ph);
      float w2 = 0.5f + 0.5f * sinf(ph * 2.0f + 1.3f);
      hypnoPal[i] = packSwap565((uint8_t)(30 + w1 * 225),
                                (uint8_t)(12 + w1 * w2 * 235),
                                (uint8_t)(55 + (1.0f - w1) * 165));
    }

    // Precompute 24 neon equalizer segment colors (zero float math per bar!)
    for (int i = 0; i < 24; ++i) {
      float norm = (float)i / 21.0f;
      if (norm > 1.0f) norm = 1.0f;
      uint8_t rr, gg, bb;
      if (norm < 0.35f)      { float t = norm / 0.35f; rr = 0; gg = (uint8_t)(210 + t * 45); bb = (uint8_t)(240 * (1.0f - t * 0.7f)); }
      else if (norm < 0.70f) { float t = (norm - 0.35f) / 0.35f; rr = (uint8_t)(t * 255); gg = 255; bb = (uint8_t)(60 * (1.0f - t)); }
      else                   { float t = (norm - 0.70f) / 0.30f; rr = 255; gg = (uint8_t)(215 * (1.0f - t * 0.85f)); bb = (uint8_t)(t * 145); }
      eqSegPal[i] = packSwap565(rr, gg, bb);
    }

    for (int c = 0; c < MAT_COLS; ++c) {
      matHead[c]  = (int16_t)(fastRand() % 280) - 40;
      matSpeed[c] = (uint8_t)(6 + (fastRand() % 8));
    }
  }

  void stepMatrix(uint32_t nowMs) {
    if (nowMs - lastMatStepMs < 35) return;
    lastMatStepMs = nowMs;
    for (int c = 0; c < MAT_COLS; ++c) {
      matHead[c] += matSpeed[c];
      if (matHead[c] > 320) {
        matHead[c] = -(int16_t)(fastRand() % 60);
        matSpeed[c] = (uint8_t)(6 + (fastRand() % 9));
      }
    }
  }

  void rawDrawThickLine(int x0, int y0p, int x1, int y1p, int rad, int sx0, int y0, int sw, uint16_t c) {
    int minY = min(y0p, y1p) - rad;
    int maxY = max(y0p, y1p) + rad;
    if (maxY < y0 || minY >= y0 + STRIP_HEIGHT) return;
    int steps = max(abs(x1 - x0), abs(y1p - y0p));
    if (steps < 1) { rawFillCircle(x0, y0p, rad, sx0, y0, sw, c); return; }
    int stepInc = max(1, rad / 2);
    for (int i = 0; i <= steps; i += stepInc) {
      int px = x0 + ((x1 - x0) * i) / steps;
      int py = y0p + ((y1p - y0p) * i) / steps;
      if (py + rad >= y0 && py - rad < y0 + STRIP_HEIGHT) {
        rawFillCircle(px, py, rad, sx0, y0, sw, c);
      }
    }
    rawFillCircle(x1, y1p, rad, sx0, y0, sw, c);
  }

  void updateScleraPalette(float baseR, float baseG, float baseB) {
    for (int r = 0; r < 172; ++r) {
      if (r >= 119) {
        scleraLut[r] = colBlack;
      } else {
        float rf = r / 118.0f;
        float shade;
        if (rf < 0.65f)      shade = 1.04f - 0.08f * (rf / 0.65f);
        else if (rf < 0.90f) { float t = (rf - 0.65f) / 0.25f; shade = 0.96f - 0.30f * t * t; }
        else                 { float t = (rf - 0.90f) / 0.10f; shade = 0.66f * (1.0f - 0.72f * t); }
        scleraLut[r] = packSwap565((uint8_t)min(255, (int)(baseR * shade)),
                                   (uint8_t)min(255, (int)(baseG * shade)),
                                   (uint8_t)min(255, (int)(baseB * shade)));
      }
    }
  }

  void stepFire(uint32_t nowMs) {
    if (nowMs - lastFireStepMs < 24) return;
    lastFireStepMs = nowMs;
    for (int x = 0; x < FIRE_W; ++x) {
      int baseHeat = max(120, 248 - abs(x - FIRE_W / 2) * 2);
      uint32_t rnd = fastRand();
      int heat = baseHeat + (int)(rnd & 31) - 16;
      if ((rnd & 0xF00) == 0) heat = 255;
      heat = constrain(heat, 80, 255);
      fireGrid[(FIRE_H - 1) * FIRE_W + x] = (uint8_t)heat;
      fireGrid[(FIRE_H - 2) * FIRE_W + x] = (uint8_t)((heat + 220) >> 1);
    }
    for (int y = 0; y < FIRE_H - 2; ++y) {
      int row = y * FIRE_W, nr = (y + 1) * FIRE_W, n2r = (y + 2) * FIRE_W;
      for (int x = 0; x < FIRE_W; ++x) {
        int xl = (x > 0) ? x - 1 : 0, xr = (x < FIRE_W - 1) ? x + 1 : FIRE_W - 1;
        int val = ((fireGrid[nr + xl] + fireGrid[nr + x] + fireGrid[nr + xr] + fireGrid[n2r + x]) >> 2) - ((int)(fastRand() % 11) + 2);
        fireGrid[row + x] = (val > 0) ? (uint8_t)val : 0;
      }
    }
  }

  void stepEqualizer(float dt, float tSec, uint16_t bpm) {
    float bps = bpm / 60.0f;
    float beatPos   = fmodf(tSec * bps, 4.0f);
    float subBeat   = fmodf(tSec * bps, 1.0f);
    float sixteenth = fmodf(tSec * bps * 4.0f, 1.0f);

    float kickEnv  = ((beatPos < 1.0f) || (beatPos >= 2.0f && beatPos < 3.0f))
                     ? expf(-subBeat * 6.5f) : expf(-subBeat * 9.0f) * 0.35f;
    float snareEnv = ((beatPos >= 1.0f && beatPos < 2.0f) || (beatPos >= 3.0f))
                     ? expf(-subBeat * 7.5f) : 0.12f;
    float hatEnv   = expf(-sixteenth * 5.0f) * 0.55f;

    float liveAud = gState.audioPlaying ? gState.audioLiveLevel : 0.0f;
    bool useLive  = (liveAud > 0.025f);
    float pulseTarget = useLive ? clampf(liveAud * 1.15f, 0.0f, 1.0f) : kickEnv;
    eqBeatPulse = lerpf(eqBeatPulse, pulseTarget, clampf(dt * 18.0f, 0.0f, 1.0f));

    for (int eye = 0; eye < 2; ++eye) {
      float stereoOffset = eye ? 0.85f : 0.0f;
      for (int b = 0; b < EQ_BANDS; ++b) {
        float target = 0.08f;
        float wave = 0.5f + 0.5f * sinf(tSec * (2.6f + b * 0.75f) + b * 1.1f + stereoOffset);
        if (useLive) {
          // Real Audio-Reactive spectrum driven by live MicroSD WAV energy!
          float bandShape = (b <= 2) ? 1.08f : ((b <= 6) ? (0.85f + 0.30f * wave) : (0.55f + 0.45f * wave));
          target = 0.07f + liveAud * bandShape * (0.78f + 0.22f * sinf(tSec * (9.0f + b * 2.1f) + stereoOffset));
        } else if (b <= 2) {
          target = 0.15f + kickEnv * (0.82f - b * 0.07f) + wave * 0.15f;
        } else if (b <= 6) {
          target = 0.12f + snareEnv * 0.52f + (0.5f + 0.5f * sinf(tSec * bps * 1.5f + b * 0.9f + stereoOffset)) * 0.36f + wave * 0.14f;
        } else {
          target = 0.08f + hatEnv * 0.62f + wave * 0.28f;
        }
        target = clampf(target, 0.06f, 0.98f);

        float rate = (target > eqLevel[eye][b]) ? 24.0f : 7.5f;
        eqLevel[eye][b] = lerpf(eqLevel[eye][b], target, clampf(dt * rate, 0.0f, 1.0f));

        if (eqLevel[eye][b] >= eqPeak[eye][b]) {
          eqPeak[eye][b] = eqLevel[eye][b];
          eqPeakVel[eye][b] = -0.10f;
        } else {
          eqPeakVel[eye][b] += dt * 1.65f;
          if (eqPeakVel[eye][b] > 0.0f) eqPeak[eye][b] -= eqPeakVel[eye][b] * dt;
          if (eqPeak[eye][b] < eqLevel[eye][b]) eqPeak[eye][b] = eqLevel[eye][b];
        }
      }
    }
  }

  // Exact per-strip dirty signature: 0% ghosting, skips untouched strips for 35-60 FPS!
  uint32_t computeStripSig(int s, bool isRight, BenderMood mood, float shockTimer, float tSec,
                           int pCx, int pCy, int pSz, float topFrac, float botFrac, float tilt) {
    if (shockTimer > 1.45f || mood == MOOD_FIRE || mood == MOOD_EQUALIZER || mood == MOOD_HYPNO ||
        mood == MOOD_MATRIX || mood == MOOD_LOADING || mood == MOOD_GLITCH ||
        mood == MOOD_DIZZY || mood == MOOD_LOVE || mood == MOOD_COOL || mood == MOOD_HAPPY ||
        gState.eurekaFlash > 0.02f) {
      return ++animNonce;
    }

    int y0 = s * STRIP_HEIGHT;
    int y1 = y0 + STRIP_HEIGHT - 1;
    uint32_t h = 2166136261u;
    auto mix = [&](uint32_t v) { h ^= v; h *= 16777619u; };

    mix((uint32_t)mood);
    mix(isRight ? 1u : 0u);

    // Check if entirely covered by upper or lower solid eyelid
    float absTilt = fabsf(tilt);
    float yTopC = topFrac * 240.0f;
    float yBotC = 240.0f - botFrac * 240.0f;
    bool hasTop = (topFrac > 0.01f);
    bool hasBot = (botFrac > 0.01f);

    if (mood != MOOD_SLEEP) {
      if (hasTop && y1 < (int)(yTopC - absTilt * 120.0f) - 7) {
        return 0x5A000001u; // 100% solid upper eyelid (constant!)
      }
      if (hasBot && y0 > (int)(yBotC + absTilt * 42.0f) + 7) {
        return 0x5A000002u; // 100% solid lower eyelid (constant!)
      }
    }

    // Sclera base color (quantized to 6-bit so smooth mood color fades trigger updates)
    mix(((uint32_t)((int)gState.colR >> 2) << 12) | ((uint32_t)((int)gState.colG >> 2) << 6) | (uint32_t)((int)gState.colB >> 2));

    // Upper lid transition zone intersects strip?
    if (hasTop && y0 <= (int)(yTopC + absTilt * 120.0f) + 15) {
      mix(0x100u);
      mix((uint32_t)(int)(topFrac * 512.0f));
      mix((uint32_t)(int)(tilt * 512.0f));
    }

    // Lower lid transition zone intersects strip?
    if (hasBot && y1 >= (int)(yBotC - absTilt * 42.0f) - 7) {
      mix(0x200u);
      mix((uint32_t)(int)(botFrac * 512.0f));
      mix((uint32_t)(int)(tilt * 512.0f));
    }

    // Pupil / symbol intersects strip?
    int halfY = (mood == MOOD_MONEY) ? 38 : ((mood == MOOD_TERMINATOR) ? (pSz / 2 + 10) : (pSz / 2 + 2));
    if (pCy + halfY >= y0 && pCy - halfY <= y1) {
      mix(0x300u);
      mix((uint32_t)(pCx + 512));
      mix((uint32_t)(pCy + 512));
      mix((uint32_t)pSz);
      if (mood == MOOD_MONEY) mix((sinf(tSec * 8.0f) > 0.0f) ? 10u : 9u);
    }

    // Sleep floating Zzz intersects strip?
    if (mood == MOOD_SLEEP) {
      int zY = (int)(126.0f - fmodf(tSec * 22.0f, 52.0f));
      int zX = 114 + (int)(sinf(tSec * 2.5f) * 14.0f);
      if (zY + 18 >= y0 && zY - 18 <= y1) {
        mix(0x400u);
        mix((uint32_t)(zX + 256));
        mix((uint32_t)(zY + 256));
      }
    }

    return h ? h : 1u;
  }

  void renderStrip(int s, bool isRight, BenderMood mood, float shockTimer, float tSec,
                   int pCx, int pCy, int pSz, float topFrac, float botFrac, float tilt) {
    int y0  = s * STRIP_HEIGHT;
    int sx0 = stripX0[s];
    int sx1 = stripX1[s];
    int sw  = sx1 - sx0 + 1;

    // ---- ANTENNA ELECTRIC SHOCK GLITCH ----
    if (shockTimer > 1.45f) {
      uint16_t cBg = packSwap565(12, 22, 34), cCyan = packSwap565(90, 248, 255);
      uint16_t cYellow = packSwap565(250, 238, 120), cDark = packSwap565(18, 34, 48);

      for (int sy = 0; sy < STRIP_HEIGHT; ++sy) {
        int y = y0 + sy;
        int ay = (y < 120) ? (119 - y) : (y - 120);
        const uint8_t* rowR = lutR + ay * 120;
        uint16_t* dst = stripBuf + sy * sw;
        uint32_t rv = fastRand() & 15;
        uint16_t barCol = (rv > 12) ? cCyan : ((rv > 9) ? cYellow : ((y & 4) ? cBg : cDark));
        for (int x = sx0; x <= sx1; ++x) {
          int ax = (x < 120) ? (119 - x) : (x - 120);
          dst[x - sx0] = (rowR[ax] >= 119) ? colBlack : barCol;
        }
      }
      int boltY = 120 + (int)((fastRand() % 31) - 15);
      if (y0 <= 165 && y0 + STRIP_HEIGHT >= 75) {
        int prevX = 16, prevY = 120;
        for (int bx = 40; bx <= 224; bx += 26) {
          int by = boltY + (int)((fastRand() % 76) - 38);
          rawDrawLine(prevX, prevY, bx, by, sx0, y0, sw, colWhite);
          rawDrawLine(prevX, prevY + 1, bx, by + 1, sx0, y0, sw, cCyan);
          prevX = bx; prevY = by;
        }
      }
      return;
    }

    // ---- HYPNOTOAD SPIRAL (Branchless Turbo Split-Half Kernel!) ----
    if (mood == MOOD_HYPNO) {
      int dir = isRight ? -1 : 1;
      uint8_t phRot = (uint8_t)((int)(tSec * 210.0f) * dir);
      uint8_t phRad = (uint8_t)((int)(tSec * 165.0f));
      const uint16_t* pal = hypnoPal;

      for (int sy = 0; sy < STRIP_HEIGHT; ++sy) {
        int y = y0 + sy;
        uint16_t* dst = stripBuf + sy * sw;
        int hw = rowHalfW[y];
        if (hw == 0) {
          memset(dst, 0, sw * 2);
          continue;
        }
        int cx0 = 120 - hw;
        int cx1 = 119 + hw;
        if (cx0 > sx0) memset(dst, 0, (cx0 - sx0) * 2);
        if (cx1 < sx1) memset(dst + (cx1 + 1 - sx0), 0, (sx1 - cx1) * 2);

        bool yNeg = (y < 120);
        int ay = yNeg ? (119 - y) : (y - 120);
        const uint8_t* rowR = lutR + ay * 120;
        const uint8_t* rowA = lutA + ay * 120;

        int lx0 = max(sx0, cx0);
        int lx1 = min(sx1, 119);
        int rx0 = max(sx0, 120);
        int rx1 = min(sx1, cx1);

        if (yNeg) {
          uint8_t offL = (uint8_t)(128 + phRot - phRad);
          uint16_t* pOut = dst + (lx0 - sx0);
          for (int ax = 119 - lx0, n = lx1 - lx0 + 1; n > 0; --n, --ax) {
            uint8_t r = rowR[ax], qa = rowA[ax];
            *pOut++ = pal[(uint8_t)(((r << 2) + r) + ((qa << 1) + qa) + offL)];
          }
          uint8_t offR = (uint8_t)(253 + phRot - phRad);
          pOut = dst + (rx0 - sx0);
          for (int ax = rx0 - 120, n = rx1 - rx0 + 1; n > 0; --n, ++ax) {
            uint8_t r = rowR[ax], qa = rowA[ax];
            *pOut++ = pal[(uint8_t)(((r << 2) + r) - ((qa << 1) + qa) + offR)];
          }
        } else {
          uint8_t offL = (uint8_t)(125 + phRot - phRad);
          uint16_t* pOut = dst + (lx0 - sx0);
          for (int ax = 119 - lx0, n = lx1 - lx0 + 1; n > 0; --n, --ax) {
            uint8_t r = rowR[ax], qa = rowA[ax];
            *pOut++ = pal[(uint8_t)(((r << 2) + r) - ((qa << 1) + qa) + offL)];
          }
          uint8_t offR = (uint8_t)(phRot - phRad);
          pOut = dst + (rx0 - sx0);
          for (int ax = rx0 - 120, n = rx1 - rx0 + 1; n > 0; --n, ++ax) {
            uint8_t r = rowR[ax], qa = rowA[ax];
            *pOut++ = pal[(uint8_t)(((r << 2) + r) + ((qa << 1) + qa) + offR)];
          }
        }
      }
      int hs = (int)(22.0f + sinf(tSec * 12.0f) * 8.0f);
      rawFillRoundRect3(120 - hs / 2, 120 - hs / 2, hs, hs, sx0, y0, sw, colBlack);
      applyEyelidsClipped(sx0, sx1, y0, topFrac, botFrac, tilt);
      return;
    }

    // ---- MUSIC / EQUALIZER (Zero-Float Color LUT Turbo Kernel!) ----
    if (mood == MOOD_EQUALIZER) {
      int eyeIdx = isRight ? 1 : 0;
      uint8_t ringGlow = (uint8_t)(65 + eqBeatPulse * 190);
      uint16_t cRing  = packSwap565(ringGlow, (uint8_t)(ringGlow * 0.28f), (uint8_t)min(255, (int)ringGlow + 40));
      uint16_t cBgIn  = packSwap565(10, 12, 22);
      uint16_t cBgOut = packSwap565(5, 6, 12);

      for (int sy = 0; sy < STRIP_HEIGHT; ++sy) {
        int y = y0 + sy;
        int ay = (y < 120) ? (119 - y) : (y - 120);
        const uint8_t* rowR = lutR + ay * 120;
        uint16_t* dst = stripBuf + sy * sw;
        for (int x = sx0; x <= sx1; ++x) {
          int ax = (x < 120) ? (119 - x) : (x - 120);
          uint8_t r = rowR[ax];
          dst[x - sx0] = (r >= 119) ? colBlack : ((r >= 111) ? cRing : ((r > 86) ? cBgOut : cBgIn));
        }
      }

      const int baseLineY = 192, maxBarH = 144, startX = 32, pitchX = 18, barW = 13;
      if (y0 + STRIP_HEIGHT > 42 && y0 <= baseLineY + 6) {
        for (int b = 0; b < EQ_BANDS; ++b) {
          int bx = startX + b * pitchX;
          int bh = (int)(eqLevel[eyeIdx][b] * maxBarH);
          int barTopY = baseLineY - bh;

          for (int segIdx = 0, segY = baseLineY - 6; segY >= barTopY && segIdx < 24; segY -= 7, ++segIdx) {
            if (segY + 5 <= y0 || segY >= y0 + STRIP_HEIGHT) continue;
            rawFillRect(bx, segY, barW, 5, sx0, y0, sw, eqSegPal[segIdx]);
          }
          int peakY = baseLineY - (int)(eqPeak[eyeIdx][b] * maxBarH) - 4;
          rawFillRect(bx, peakY, barW, 3, sx0, y0, sw, colWhite);
        }
        rawFillRect(30, baseLineY + 2, 180, 2, sx0, y0, sw, packSwap565(70, 90, 120));

        // Clean circular rim mask
        for (int sy = 0; sy < STRIP_HEIGHT; ++sy) {
          int y = y0 + sy;
          int ay = (y < 120) ? (119 - y) : (y - 120);
          const uint8_t* rowR = lutR + ay * 120;
          uint16_t* dst = stripBuf + sy * sw;
          for (int x = sx0; x <= sx1; ++x) {
            int ax = (x < 120) ? (119 - x) : (x - 120);
            uint8_t r = rowR[ax];
            if (r >= 119) dst[x - sx0] = colBlack;
            else if (r >= 112) dst[x - sx0] = cRing;
          }
        }
      }
      return;
    }

    // ---- FIRE / CIGAR MODE (Branchless Chord Turbo Kernel!) ----
    if (mood == MOOD_FIRE) {
      int xShift = isRight ? 7 : 0;
      uint16_t cFireDark = packSwap565(135, 92, 34);
      const uint16_t* fPal = firePal;
      for (int sy = 0; sy < STRIP_HEIGHT; ++sy) {
        int y = y0 + sy;
        uint16_t* dst = stripBuf + sy * sw;
        int hw = rowHalfW[y];
        if (hw == 0) {
          memset(dst, 0, sw * 2);
          continue;
        }
        int cx0 = max(sx0, 120 - hw);
        int cx1 = min(sx1, 119 + hw);
        if (cx0 > sx0) memset(dst, 0, (cx0 - sx0) * 2);
        if (cx1 < sx1) memset(dst + (cx1 + 1 - sx0), 0, (sx1 - cx1) * 2);

        const uint8_t* fRow = fireGrid + ((y * (FIRE_H - 1)) / 239) * FIRE_W;
        uint16_t* pOut = dst + (cx0 - sx0);
        for (int x = cx0; x <= cx1; ++x) {
          int fx = (x >> 2) + xShift;
          if (fx >= FIRE_W) fx -= FIRE_W;
          uint8_t heat = fRow[fx];
          *pOut++ = (heat > 38) ? fPal[heat] : cFireDark;
        }
      }
      int half = pSz / 2;
      rawFillRoundRect3(pCx - half, pCy - half, pSz, pSz, sx0, y0, sw, colBlack);
      rawFillCircle(pCx - half / 3, pCy + half / 4, 5 + (int)(fastRand() & 3), sx0, y0, sw, packSwap565(255, 195, 55));
      applyEyelidsClipped(sx0, sx1, y0, topFrac, botFrac, tilt);
      return;
    }

    // ---- MATRIX CODE RAIN (Turbo Dual-CS!) ----
    if (mood == MOOD_MATRIX) {
      uint16_t cBg    = packSwap565(2, 10, 4);
      uint16_t cHead  = packSwap565(215, 255, 225);
      uint16_t cBr    = packSwap565(40, 245, 75);
      uint16_t cMid   = packSwap565(12, 145, 38);
      uint16_t cDim   = packSwap565(5, 62, 18);
      uint16_t cRim   = packSwap565(18, 120, 40);

      for (int sy = 0; sy < STRIP_HEIGHT; ++sy) {
        int y = y0 + sy;
        uint16_t* dst = stripBuf + sy * sw;
        int hw = rowHalfW[y];
        if (hw == 0) { memset(dst, 0, sw * 2); continue; }
        int cx0 = max(sx0, 120 - hw);
        int cx1 = min(sx1, 119 + hw);
        if (cx0 > sx0) memset(dst, 0, (cx0 - sx0) * 2);
        if (cx1 < sx1) memset(dst + (cx1 + 1 - sx0), 0, (sx1 - cx1) * 2);

        int cellY = y / 12;
        int inY   = y % 12;
        uint16_t* pOut = dst + (cx0 - sx0);
        for (int x = cx0; x <= cx1; ++x) {
          int col = x / 15;
          if (col >= MAT_COLS) col = MAT_COLS - 1;
          int inX = x % 15;
          int dist = matHead[col] - y;
          if (dist >= 0 && dist < 126 && inX >= 2 && inX <= 11 && inY >= 1 && inY <= 9) {
            uint32_t h = (uint32_t)(col * 73 + cellY * 131 + ((int)(tSec * 6.0f)) * 17);
            h ^= h >> 5;
            bool bitOn = (((h >> ((inX - 2) / 3 + ((inY - 1) / 3) * 3)) & 1u) != 0) || (dist < 14);
            if (!bitOn) {
              *pOut++ = cBg;
            } else if (dist < 14) {
              *pOut++ = cHead;
            } else if (dist < 44) {
              *pOut++ = cBr;
            } else if (dist < 86) {
              *pOut++ = cMid;
            } else {
              *pOut++ = cDim;
            }
          } else {
            *pOut++ = cBg;
          }
        }
        if (cx0 >= sx0 && cx0 <= sx1) dst[cx0 - sx0] = cRim;
        if (cx1 >= sx0 && cx1 <= sx1) dst[cx1 - sx0] = cRim;
      }
      return;
    }

    // ---- LOADING / BRAIN BUFFERING SPINNER (Turbo Dual-CS!) ----
    if (mood == MOOD_LOADING) {
      uint16_t cBg    = packSwap565(10, 16, 26);
      uint16_t cTrack = packSwap565(26, 42, 62);
      uint8_t headAng = (uint8_t)((int)(tSec * 310.0f));
      for (int sy = 0; sy < STRIP_HEIGHT; ++sy) {
        int y = y0 + sy;
        bool yNeg = (y < 120);
        int ay = yNeg ? (119 - y) : (y - 120);
        const uint8_t* rowR = lutR + ay * 120;
        const uint8_t* rowA = lutA + ay * 120;
        uint16_t* dst = stripBuf + sy * sw;
        for (int x = sx0; x <= sx1; ++x) {
          bool xNeg = (x < 120);
          int ax = xNeg ? (119 - x) : (x - 120);
          uint8_t r = rowR[ax];
          if (r >= 119) {
            dst[x - sx0] = colBlack;
          } else if (r >= 58 && r <= 78) {
            uint8_t qa = rowA[ax];
            uint8_t ang = (!xNeg && !yNeg) ? qa : ((xNeg && !yNeg) ? (128 - qa) : ((xNeg && yNeg) ? (128 + qa) : (255 - qa)));
            uint8_t diff = (uint8_t)(headAng - ang);
            if (diff < 110) {
              uint8_t br = (uint8_t)(255 - (diff * 215) / 110);
              dst[x - sx0] = packSwap565((uint8_t)(br >> 2), br, 255);
            } else {
              dst[x - sx0] = cTrack;
            }
          } else {
            dst[x - sx0] = cBg;
          }
        }
      }
      // 3 pulsing center dots
      int dotPhase = ((int)(tSec * 4.5f)) % 3;
      for (int d = 0; d < 3; ++d) {
        uint16_t dc = (d == dotPhase) ? packSwap565(120, 248, 255) : packSwap565(40, 82, 108);
        rawFillCircle(96 + d * 24, 120, (d == dotPhase) ? 7 : 5, sx0, y0, sw, dc);
      }
      return;
    }

    // ---- GLITCH / SYSTEM ERROR (Turbo Dual-CS!) ----
    if (mood == MOOD_GLITCH) {
      uint16_t cBg   = packSwap565(16, 8, 18);
      uint16_t cRed  = packSwap565(255, 36, 48);
      uint16_t cCyan = packSwap565(30, 245, 255);
      uint16_t cMag  = packSwap565(255, 35, 220);
      uint16_t cRim  = ((int)(tSec * 7.0f) & 1) ? cRed : packSwap565(90, 12, 18);
      for (int sy = 0; sy < STRIP_HEIGHT; ++sy) {
        int y = y0 + sy;
        int ay = (y < 120) ? (119 - y) : (y - 120);
        const uint8_t* rowR = lutR + ay * 120;
        uint16_t* dst = stripBuf + sy * sw;
        uint32_t rv = fastRand();
        uint16_t rowCol = ((rv & 31) == 0) ? cCyan : (((rv & 31) == 1) ? cMag : (((rv & 15) == 2) ? cRed : ((y & 2) ? cBg : colBlack)));
        for (int x = sx0; x <= sx1; ++x) {
          int ax = (x < 120) ? (119 - x) : (x - 120);
          uint8_t r = rowR[ax];
          dst[x - sx0] = (r >= 119) ? colBlack : ((r >= 112) ? cRim : rowCol);
        }
      }
      // Random horizontal glitch bars
      if ((fastRand() & 3) == 0) {
        int gy = y0 + (int)(fastRand() % STRIP_HEIGHT);
        rawFillRect(20 + (int)(fastRand() % 80), gy, 60 + (int)(fastRand() % 90), 4, sx0, y0, sw, (fastRand() & 1) ? cCyan : cRed);
      }
      // Jittering RGB-split "ERR" text
      int jx = (int)(fastRand() % 9) - 4;
      int jy = (int)(fastRand() % 7) - 3;
      if (((int)(tSec * 8.0f) % 5) != 0) {
        rawDrawGlyph5x7(GLYPH_E, 68 + jx - 3, 120 + jy, 7, sx0, y0, sw, cCyan);
        rawDrawGlyph5x7(GLYPH_R, 120 + jx - 3, 120 + jy, 7, sx0, y0, sw, cCyan);
        rawDrawGlyph5x7(GLYPH_R, 172 + jx - 3, 120 + jy, 7, sx0, y0, sw, cCyan);
        rawDrawGlyph5x7(GLYPH_E, 68 + jx + 3, 120 + jy, 7, sx0, y0, sw, cRed);
        rawDrawGlyph5x7(GLYPH_R, 120 + jx + 3, 120 + jy, 7, sx0, y0, sw, cRed);
        rawDrawGlyph5x7(GLYPH_R, 172 + jx + 3, 120 + jy, 7, sx0, y0, sw, cRed);
        rawDrawGlyph5x7(GLYPH_E, 68 + jx,     120 + jy, 7, sx0, y0, sw, colWhite);
        rawDrawGlyph5x7(GLYPH_R, 120 + jx,     120 + jy, 7, sx0, y0, sw, colWhite);
        rawDrawGlyph5x7(GLYPH_R, 172 + jx,     120 + jy, 7, sx0, y0, sw, colWhite);
      }
      return;
    }

    // ---- STANDARD FUTURAMA BENDER EYES ----
    // Fast solid-lid shortcut (skips sclera & pupil completely when strip is 100% under closed lid!)
    float absTilt = fabsf(tilt);
    if (mood != MOOD_SLEEP && topFrac > 0.01f && (y0 + STRIP_HEIGHT - 1) < (int)(topFrac * 240.0f - absTilt * 120.0f) - 7) {
      for (int sy = 0; sy < STRIP_HEIGHT; ++sy) {
        int y = y0 + sy;
        int ay = (y < 120) ? (119 - y) : (y - 120);
        const uint8_t* rowR = lutR + ay * 120;
        uint16_t* dst = stripBuf + sy * sw;
        for (int x = sx0; x <= sx1; ++x) {
          int ax = (x < 120) ? (119 - x) : (x - 120);
          uint8_t r = rowR[ax];
          dst[x - sx0] = (r >= 119) ? colBlack : ((r >= 114) ? darkenSwap565(colLidFill, (uint8_t)((119 - r) * 44)) : colLidFill);
        }
      }
      return;
    }

    // Fill 3D spherical sclera
    for (int sy = 0; sy < STRIP_HEIGHT; ++sy) {
      int y = y0 + sy;
      int ay = (y < 120) ? (119 - y) : (y - 120);
      const uint8_t* rowR = lutR + ay * 120;
      uint16_t* dst = stripBuf + sy * sw;
      for (int x = sx0; x <= sx1; ++x) {
        int ax = (x < 120) ? (119 - x) : (x - 120);
        dst[x - sx0] = scleraLut[rowR[ax]];
      }
    }

    if (mood == MOOD_DRUNK) {
      uint16_t cVein = packSwap565(205, 36, 36);
      auto drawVein = [&](int x1, int y1, int x2, int y2, int x3, int y3) {
        rawDrawLine(x1, y1, x2, y2, sx0, y0, sw, cVein);
        rawDrawLine(x2, y2, x3, y3, sx0, y0, sw, cVein);
        rawDrawLine(x1, y1 + 1, x2, y2 + 1, sx0, y0, sw, cVein);
      };
      drawVein(16,  86,  45,  97,  64, 108);
      drawVein(26, 166,  54, 154,  74, 146);
      drawVein(224, 92, 195, 104, 174, 111);
      drawVein(212,172, 184, 158, 166, 149);
      drawVein(116,222, 120, 196, 128, 182);
    }

    if (mood == MOOD_TERMINATOR) {
      uint16_t cHud = packSwap565(255, 185, 175);
      rawDrawCircle(120, 120, 66, sx0, y0, sw, cHud);
      rawFillRect(28, 120, 184, 1, sx0, y0, sw, cHud);
      rawFillRect(120, 28, 1, 184, sx0, y0, sw, cHud);
    }

    // Draw Pupil / Symbol
    int half = pSz / 2;
    if (mood == MOOD_MONEY) {
      int scale = (sinf(tSec * 8.0f) > 0.0f) ? 10 : 9;
      rawDrawGlyph5x7(GLYPH_DOLLAR, pCx + 3, pCy + 3, scale, sx0, y0, sw, packSwap565(8, 42, 18));
      rawDrawGlyph5x7(GLYPH_DOLLAR, pCx - 2, pCy - 2, scale, sx0, y0, sw, packSwap565(8, 42, 18));
      rawDrawGlyph5x7(GLYPH_DOLLAR, pCx,     pCy,     scale, sx0, y0, sw, packSwap565(18, 165, 55));
    } else if (mood == MOOD_TERMINATOR) {
      rawFillRect(pCx - half, pCy - half, pSz, pSz, sx0, y0, sw, packSwap565(26, 4, 4));
      rawDrawRect(pCx - half - 6, pCy - half - 6, pSz + 12, pSz + 12, sx0, y0, sw, packSwap565(255, 240, 140));
      rawDrawRect(pCx - half - 5, pCy - half - 5, pSz + 10, pSz + 10, sx0, y0, sw, packSwap565(255, 240, 140));
      rawFillRect(pCx - 6, pCy - 6, 12, 12, sx0, y0, sw, packSwap565(255, 35, 35));
    } else if (mood == MOOD_HAPPY) {
      // Joyful laughing upward arch ^ ^ with rhythmic bounce!
      int bounce = (int)(fabsf(sinf(tSec * 7.5f)) * 10.0f);
      int cyArc = 128 - bounce;
      int prevX = 58, prevY = cyArc + 22;
      for (int i = 1; i <= 16; ++i) {
        float u = (float)i / 8.0f - 1.0f; // -1..+1
        int ax = 120 + (int)(u * 62.0f);
        int ay = cyArc - (int)((1.0f - u * u) * 44.0f) + 22;
        rawDrawThickLine(prevX, prevY, ax, ay, 7, sx0, y0, sw, colBlack);
        prevX = ax; prevY = ay;
      }
      // Subtle rosy happy cheek glow at bottom
      rawFillCircle(74, 176 - bounce / 2, 12, sx0, y0, sw, packSwap565(255, 165, 145));
      rawFillCircle(166, 176 - bounce / 2, 12, sx0, y0, sw, packSwap565(255, 165, 145));
    } else if (mood == MOOD_LOVE) {
      // Double-heartbeat (lub-dub!) vivid red heart with specular gleam!
      float cyc = fmodf(tSec * 1.45f, 1.0f);
      float beat = (cyc < 0.14f) ? sinf(cyc / 0.14f * 3.14159f)
                 : ((cyc >= 0.22f && cyc < 0.36f) ? 0.72f * sinf((cyc - 0.22f) / 0.14f * 3.14159f) : 0.0f);
      float sc = 46.0f + beat * 9.5f;
      uint16_t cOut  = packSwap565(120, 8, 22);
      uint16_t cFill = packSwap565(242, 24, 58);
      uint16_t cHi   = packSwap565(255, 185, 200);
      int iy0 = max(y0, pCy - (int)(sc * 1.35f));
      int iy1 = min(y0 + STRIP_HEIGHT - 1, pCy + (int)(sc * 1.35f));
      int ix0 = max(sx0, pCx - (int)(sc * 1.35f));
      int ix1 = min(sx1, pCx + (int)(sc * 1.35f));
      float invSc = 1.0f / sc;
      for (int y = iy0; y <= iy1; ++y) {
        float ny = -(float)(y - pCy - 4) * invSc;
        uint16_t* row = stripBuf + (y - y0) * sw;
        for (int x = ix0; x <= ix1; ++x) {
          float nx = (float)(x - pCx) * invSc;
          float a = nx * nx + ny * ny - 1.0f;
          float val = a * a * a - nx * nx * ny * ny * ny;
          if (val <= 0.0f) {
            row[x - sx0] = (val > -0.14f) ? cOut : cFill;
          }
        }
      }
      rawFillCircle(pCx - (int)(sc * 0.42f), pCy - (int)(sc * 0.32f), max(4, (int)(sc * 0.16f)), sx0, y0, sw, cHi);
    } else if (mood == MOOD_DIZZY) {
      // Rotating bold X + 2 orbiting golden stars!
      float ang = tSec * (isRight ? -4.2f : 4.2f);
      float ca = cosf(ang), sa = sinf(ang);
      float r = 46.0f;
      int dx1 = (int)(ca * r), dy1 = (int)(sa * r);
      int dx2 = (int)(-sa * r), dy2 = (int)(ca * r);
      rawDrawThickLine(pCx - dx1, pCy - dy1, pCx + dx1, pCy + dy1, 8, sx0, y0, sw, colBlack);
      rawDrawThickLine(pCx - dx2, pCy - dy2, pCx + dx2, pCy + dy2, 8, sx0, y0, sw, colBlack);
      // Orbiting golden stars
      uint16_t cStar = packSwap565(255, 210, 20);
      for (int k = 0; k < 2; ++k) {
        float sa2 = tSec * 3.1f + k * 3.14159f + (isRight ? 1.2f : 0.0f);
        int stX = 120 + (int)(cosf(sa2) * 78.0f);
        int stY = 120 + (int)(sinf(sa2) * 66.0f);
        rawFillRect(stX - 9, stY - 2, 19, 5, sx0, y0, sw, cStar);
        rawFillRect(stX - 2, stY - 9, 5, 19, sx0, y0, sw, cStar);
        rawFillCircle(stX, stY, 4, sx0, y0, sw, colWhite);
      }
    } else if (mood == MOOD_WINK && !isRight) {
      // Left eye closed into cheeky cartoon ">" wink arc!
      rawDrawThickLine(62, 92, 168, 122, 8, sx0, y0, sw, colBlack);
      rawDrawThickLine(168, 122, 66, 154, 8, sx0, y0, sw, colBlack);
    } else {
      // Classic Bender square pupil + subtle 3D specular catchlight!
      rawFillRoundRect3(pCx - half, pCy - half, pSz, pSz, sx0, y0, sw, colBlack);
      if (pSz >= 18) {
        int glSz = (pSz >= 36) ? 6 : 4;
        rawFillRect(pCx - half + 4, pCy - half + 4, glSz, glSz, sx0, y0, sw, packSwap565(255, 252, 232));
      }
    }

    // Apply eyelids ONLY if this strip intersects top/bottom lid!
    if (!(mood == MOOD_WINK && !isRight)) {
      applyEyelidsClipped(sx0, sx1, y0, topFrac, botFrac, tilt);
    }

    // ---- DEAL WITH IT PIXELATED SUNGLASSES OVERLAY ----
    if (mood == MOOD_COOL) {
      float drop = clampf(gState.moodElapsed * 2.1f, 0.0f, 1.0f);
      float ease = 1.0f - (1.0f - drop) * (1.0f - drop);
      int shY = (int)(-125.0f * (1.0f - ease));
      uint16_t cFrame = packSwap565(8, 10, 14);
      uint16_t cLens  = packSwap565(18, 22, 28);
      uint16_t cShine = packSwap565(245, 250, 255);
      // Pixelated blocky Deal-With-It frame & lens
      rawFillRect(18,  74 + shY, 204, 14, sx0, y0, sw, cFrame);
      rawFillRect(26,  88 + shY, 188, 36, sx0, y0, sw, cLens);
      rawFillRect(38, 124 + shY, 164, 18, sx0, y0, sw, cLens);
      rawFillRect(54, 142 + shY, 132, 12, sx0, y0, sw, cFrame);
      rawFillRect(18,  88 + shY,  10, 36, sx0, y0, sw, cFrame);
      rawFillRect(212, 88 + shY,  10, 36, sx0, y0, sw, cFrame);
      // Sweeping diagonal white pixel glare!
      float sweep = fmodf(tSec * 0.9f, 2.2f);
      int gx = (sweep < 1.0f) ? (30 + (int)(sweep * 165.0f)) : 64;
      for (int k = 0; k < 4; ++k) {
        int lx = gx - k * 10;
        int ly = 86 + shY + k * 12;
        if (lx >= 34 && lx <= 190) {
          rawFillRect(lx, ly, 12, 10, sx0, y0, sw, cShine);
          if (lx + 22 <= 194) rawFillRect(lx + 22, ly, 6, 10, sx0, y0, sw, cShine);
        }
      }
      // Clean circular bezel mask on edges
      for (int sy = 0; sy < STRIP_HEIGHT; ++sy) {
        int y = y0 + sy;
        int ay = (y < 120) ? (119 - y) : (y - 120);
        const uint8_t* rowR = lutR + ay * 120;
        uint16_t* dst = stripBuf + sy * sw;
        for (int x = sx0; x <= sx1; ++x) {
          int ax = (x < 120) ? (119 - x) : (x - 120);
          if (rowR[ax] >= 119) dst[x - sx0] = colBlack;
        }
      }
    }

    if (mood == MOOD_SLEEP) {
      int zY = (int)(126.0f - fmodf(tSec * 22.0f, 52.0f));
      int zX = 114 + (int)(sinf(tSec * 2.5f) * 14.0f);
      rawDrawGlyph5x7(isRight ? GLYPH_Z_UP : GLYPH_Z_LO, zX, zY, 4, sx0, y0, sw, packSwap565(150, 180, 220));
    }
  }

  void applyEyelidsClipped(int sx0, int sx1, int y0, float topFrac, float botFrac, float tilt) {
    int sw = sx1 - sx0 + 1;
    int y1 = y0 + STRIP_HEIGHT - 1;
    float absTilt = fabsf(tilt);
    bool needTop = (topFrac > 0.01f) && (y0 <= (int)(topFrac * 240.0f + absTilt * 120.0f) + 15);
    bool needBot = (botFrac > 0.01f) && (y1 >= (int)(240.0f - botFrac * 240.0f - absTilt * 42.0f) - 7);
    if (!needTop && !needBot) return;

    int32_t topSlope = (int32_t)(tilt * 256.0f);
    int32_t topStart = (int32_t)(topFrac * 240.0f * 256.0f) + (sx0 - 120) * topSlope;
    int32_t botSlope = (int32_t)(-tilt * 0.35f * 256.0f);
    int32_t botStart = (int32_t)((240.0f - botFrac * 240.0f) * 256.0f) + (sx0 - 120) * botSlope;

    for (int sy = 0; sy < STRIP_HEIGHT; ++sy) {
      int y = y0 + sy;
      int32_t y256 = y << 8;
      int ay = (y < 120) ? (119 - y) : (y - 120);
      const uint8_t* rowR = lutR + ay * 120;
      uint16_t* dst = stripBuf + sy * sw;

      int32_t tEdge = topStart;
      int32_t bEdge = botStart;

      for (int x = sx0; x <= sx1; ++x) {
        int ax = (x < 120) ? (119 - x) : (x - 120);
        uint8_t r = rowR[ax];
        if (r >= 119) {
          dst[x - sx0] = colBlack;
        } else {
          if (needTop) {
            int32_t d = y256 - tEdge;
            if (d < -1536)      dst[x - sx0] = colLidFill;
            else if (d < 0)     dst[x - sx0] = colLidBorder;
            else if (d < 3328)  dst[x - sx0] = darkenSwap565(dst[x - sx0], (uint8_t)(165 + ((d * 90) / 3328)));
          }
          if (needBot) {
            int32_t d = bEdge - y256;
            if (d < -1536)     dst[x - sx0] = colLidFill;
            else if (d < 0)    dst[x - sx0] = colLidBorder;
          }
          if (r >= 114) {
            dst[x - sx0] = darkenSwap565(dst[x - sx0], (uint8_t)((119 - r) * 44));
          }
        }
        tEdge += topSlope;
        bEdge += botSlope;
      }
    }
  }

  void renderEye(int csPin, int eyeIdx, bool isRight,
                 BenderMood mood, float shockTimer, float tSec,
                 int pCx, int pCy, int pSz, float topFrac, float botFrac, float tilt) {
    for (int s = 0; s < NUM_STRIPS; ++s) {
      uint32_t sig = computeStripSig(s, isRight, mood, shockTimer, tSec, pCx, pCy, pSz, topFrac, botFrac, tilt);
      if (!forceFullRedraw && sig == lastStripSig[eyeIdx][s]) {
        continue; // Strip unchanged -> ZERO CPU, ZERO SPI!
      }
      lastStripSig[eyeIdx][s] = sig;
      renderStrip(s, isRight, mood, shockTimer, tSec, pCx, pCy, pSz, topFrac, botFrac, tilt);
      int sx0 = stripX0[s];
      int sw  = stripX1[s] - sx0 + 1;
      pushWindow(csPin, sx0, s * STRIP_HEIGHT, sw, STRIP_HEIGHT, stripBuf);
    }
  }

  void renderBothBroadcast(BenderMood mood, float shockTimer, float tSec,
                           int pCx, int pCy, int pSz, float topFrac, float botFrac, float tilt) {
    for (int s = 0; s < NUM_STRIPS; ++s) {
      lastStripSig[0][s] = ++animNonce;
      lastStripSig[1][s] = animNonce;
      renderStrip(s, false, mood, shockTimer, tSec, pCx, pCy, pSz, topFrac, botFrac, tilt);
      int sx0 = stripX0[s];
      int sw  = stripX1[s] - sx0 + 1;
      pushWindowBoth(sx0, s * STRIP_HEIGHT, sw, STRIP_HEIGHT, stripBuf);
    }
  }

  void renderBothEyes(float dt, uint32_t nowMs) {
    float tSec = nowMs * 0.001f;

    BenderMood mood;
    float shockTimer;
    uint16_t bpm;
    bool swapEyes;
    bool configDirty = false;
    uint8_t rotL = 0, rotR = 0;
    bool inv = true, fastSpi = true;
    bool sameRot = true;

    if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(5)) == pdTRUE) {
      mood       = gState.renderMood;
      shockTimer = gState.shockTimer;
      bpm        = gState.eqBpm;
      swapEyes   = gState.swapEyes;
      sameRot    = (gState.rotLeft == gState.rotRight);
      if (gState.displayConfigDirty) {
        configDirty = true;
        rotL    = gState.rotLeft;
        rotR    = gState.rotRight;
        inv     = gState.invertColors;
        fastSpi = gState.fastSpi;
        gState.displayConfigDirty = false;
      }
      xSemaphoreGive(gStateMutex);
    } else {
      return;
    }

    if (configDirty) applyDisplaySettings(rotL, rotR, inv, fastSpi);
    if (mood == MOOD_FIRE)      stepFire(nowMs);
    if (mood == MOOD_EQUALIZER) stepEqualizer(dt, tSec, bpm);
    if (mood == MOOD_MATRIX)    stepMatrix(nowMs);

    // Apply optional golden Eureka realization flash to sclera brightness!
    float fl = gState.eurekaFlash;
    float scR = lerpf(gState.colR, 255.0f, fl);
    float scG = lerpf(gState.colG, 255.0f, fl);
    float scB = lerpf(gState.colB, 235.0f, fl);
    updateScleraPalette(scR, scG, scB);

    const MoodPreset& preset = MOOD_PRESETS[mood];
    float microX = sinf(tSec * 1.3f) * 0.025f;
    float microY = cosf(tSec * 1.7f) * 0.020f;

    // TURBO DUAL-CS BROADCAST for full-screen animated modes -> 2x-3x higher FPS!
    if (sameRot && (shockTimer > 1.45f || mood == MOOD_HYPNO || mood == MOOD_FIRE || mood == MOOD_EQUALIZER ||
                    mood == MOOD_MATRIX || mood == MOOD_LOADING || mood == MOOD_GLITCH)) {
      float px = (gState.gazeX + microX) * 42.0f;
      float py = (gState.gazeY + microY) * 34.0f;
      if (mood == MOOD_FIRE) {
        px = sinf(tSec * 0.9f) * 16.0f;
        py = 14.0f + sinf(tSec * 2.2f) * 5.0f;
      }
      float effTop = min(0.60f, gState.topL + gState.blink * (0.58f - gState.topL));
      float effBot = min(0.52f, gState.botL + gState.blink * (0.48f - gState.botL));
      renderBothBroadcast(mood, shockTimer, tSec, 120 + (int)px, 120 + (int)py,
                          (int)gState.pupil, effTop, effBot, gState.tiltL);
      forceFullRedraw = false;
      return;
    }

    auto computeEyeAndDraw = [&](int csPin, int eyeIdx, bool isRight) {
      float px = (gState.gazeX + microX) * 42.0f;
      float py = (gState.gazeY + microY) * 34.0f;

      if (mood == MOOD_DRUNK) {
        float phase = isRight ? 1.9f : 0.0f;
        px += sinf(tSec * 1.8f + phase) * 26.0f + (isRight ? -10.0f : 10.0f);
        py += cosf(tSec * 1.4f + phase) * 18.0f;
      } else if (mood == MOOD_TERMINATOR) {
        px = sinf(tSec * 2.4f) * 52.0f;
        py = sinf(tSec * 1.1f) * 8.0f;
      } else if (mood == MOOD_FIRE) {
        px = sinf(tSec * 0.9f) * 16.0f + (isRight ? -5.0f : 5.0f);
        py = 14.0f + sinf(tSec * 2.2f) * 5.0f;
      } else if (mood == MOOD_WINK) {
        px = 18.0f;
        py = -6.0f;
      } else {
        float conv = 4.0f + gState.focusConv;
        px += isRight ? -conv : conv;
      }

      if (preset.jitter > 0.0f) {
        px += ((float)(fastRand() & 255) / 127.5f - 1.0f) * preset.jitter * 2.2f;
        py += ((float)(fastRand() & 255) / 127.5f - 1.0f) * preset.jitter * 2.2f;
      }

      float topF = isRight ? gState.topR : gState.topL;
      float botF = isRight ? gState.botR : gState.botL;
      float tlt  = isRight ? gState.tiltR : gState.tiltL;
      if (mood == MOOD_SLEEP) topF += sinf(tSec * 1.8f) * 0.018f;

      // Natural slight left/right blink micro-asymmetry (feels genuinely organic!)
      float eyeBlink = isRight ? clampf(gState.blink * 1.05f - 0.04f, 0.0f, 1.0f) : gState.blink;
      float effTop = min(0.60f, topF + eyeBlink * (0.58f - topF));
      float effBot = min(0.52f, botF + eyeBlink * (0.48f - botF));

      renderEye(csPin, eyeIdx, isRight, mood, shockTimer, tSec,
                120 + (int)px, 120 + (int)py, (int)gState.pupil, effTop, effBot, tlt);
    };

    if (!swapEyes) {
      computeEyeAndDraw(PIN_TFT_CS_LEFT,  0, false);
      computeEyeAndDraw(PIN_TFT_CS_RIGHT, 1, true);
    } else {
      computeEyeAndDraw(PIN_TFT_CS_RIGHT, 0, false);
      computeEyeAndDraw(PIN_TFT_CS_LEFT,  1, true);
    }
    forceFullRedraw = false;
  }
};

#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <math.h>
#include "config.h"
#include "bender_state.h"

#ifndef M_PI_2
#define M_PI_2 1.57079632679489661923
#endif

// ============================================================
// FAST INLINE RGB565 COLOR HELPERS (Native Little-Endian for GFXcanvas16 + SPI.writePixels)
// ============================================================
static inline uint16_t pack565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((uint16_t)(r & 0xF8) << 8) | ((uint16_t)(g & 0xFC) << 3) | (b >> 3));
}

static inline uint16_t darken565(uint16_t c, uint8_t scale256) {
  uint16_t r = ((c >> 11) & 0x1F) * scale256 >> 8;
  uint16_t g = ((c >> 5)  & 0x3F) * scale256 >> 8;
  uint16_t b = ( c        & 0x1F) * scale256 >> 8;
  return (uint16_t)((r << 11) | (g << 5) | b);
}

// ============================================================
// OFFICIAL ADAFRUIT GC9A01A INIT SEQUENCE (proven across all GC9A01 modules)
// ============================================================
static const uint8_t PROGMEM GC9A01_INIT_CMD[] = {
  0x01, 0x80,    // SWRESET + 150ms delay (works even if RES pin is tied to 3V3/EN!)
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
  0x21,  0,       // INVON (IPS normal polarity)
  0x11,  0x80,    // SLPOUT + 150ms delay
  0x29,  0x80,    // DISPON + 150ms delay
  0x00            // END
};

// ============================================================
// DUAL GC9A01 EYE RENDERER (Native VSPI + Optimized Fixed-Point Strip Engine)
// ============================================================
class BenderEyeRenderer {
public:
  GFXcanvas16* strip = nullptr;

  // Quarter-symmetry polar LUTs (120x120 = 14.4 KB each)
  uint8_t* lutR = nullptr;
  uint8_t* lutA = nullptr;

  uint16_t scleraLut[172];
  uint16_t firePal[256];
  uint16_t hypnoPal[256];

  static constexpr int FIRE_W = 60;
  static constexpr int FIRE_H = 64;
  uint8_t fireGrid[FIRE_W * FIRE_H];
  uint32_t lastFireStepMs = 0;

  static constexpr int EQ_BANDS = 10;
  float eqLevel[2][EQ_BANDS];
  float eqPeak[2][EQ_BANDS];
  float eqPeakVel[2][EQ_BANDS];
  float eqBeatPulse = 0.0f;

  uint16_t colLidFill;
  uint16_t colLidBorder;
  uint16_t colBlack;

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
      for (uint8_t i = 0; i < nArgs; ++i) {
        SPI.transfer(args[i]);
      }
    }
    digitalWrite(csPin, HIGH);
    SPI.endTransaction();
  }

  void initGC9A01(int csPin) {
    const uint8_t* addr = GC9A01_INIT_CMD;
    uint8_t cmd;
    uint8_t argBuf[16];
    while ((cmd = pgm_read_byte(addr++)) != 0x00) {
      uint8_t x = pgm_read_byte(addr++);
      uint8_t numArgs = x & 0x7F;
      for (uint8_t i = 0; i < numArgs && i < sizeof(argBuf); ++i) {
        argBuf[i] = pgm_read_byte(addr++);
      }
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

  // Begin full-screen 240x240 RAMWR burst ONCE per eye (faster than 6 separate transactions!)
  inline void beginFullFrame(int csPin) {
    SPI.beginTransaction(SPISettings(TFT_SPI_FREQ_HZ, MSBFIRST, SPI_MODE0));
    digitalWrite(csPin, LOW);

    digitalWrite(PIN_TFT_DC, LOW);
    SPI.transfer(0x2A); // CASET 0..239
    digitalWrite(PIN_TFT_DC, HIGH);
    static const uint8_t ca[4] = { 0x00, 0x00, 0x00, 0xEF };
    SPI.writeBytes(ca, 4);

    digitalWrite(PIN_TFT_DC, LOW);
    SPI.transfer(0x2B); // RASET 0..239
    digitalWrite(PIN_TFT_DC, HIGH);
    static const uint8_t ra[4] = { 0x00, 0x00, 0x00, 0xEF };
    SPI.writeBytes(ra, 4);

    digitalWrite(PIN_TFT_DC, LOW);
    SPI.transfer(0x2C); // RAMWR
    digitalWrite(PIN_TFT_DC, HIGH);
  }

  inline void endFullFrame(int csPin) {
    digitalWrite(csPin, HIGH);
    SPI.endTransaction();
  }

  void fillScreenSolid(int csPin, uint16_t color) {
    uint16_t* buf = strip->getBuffer();
    for (int i = 0; i < EYE_WIDTH * STRIP_HEIGHT; ++i) buf[i] = color;
    beginFullFrame(csPin);
    for (int s = 0; s < NUM_STRIPS; ++s) {
      SPI.writePixels(buf, (uint32_t)EYE_WIDTH * STRIP_HEIGHT * 2);
    }
    endFullFrame(csPin);
  }

  bool begin() {
    colLidFill   = pack565(24, 28, 34);
    colLidBorder = pack565(6, 7, 10);
    colBlack     = 0x0000;

    // Onboard blue LED blink during boot so user sees ESP32 activity immediately
    pinMode(2, OUTPUT);
    digitalWrite(2, HIGH);

    // 1. Setup control pins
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

    // 2. Native ESP32 VSPI (SCLK=18, MOSI=23, MISO=-1, SS=-1)
    SPI.begin(PIN_TFT_SCLK, -1, PIN_TFT_MOSI, -1);

    // 3. Hardware reset pulse on shared RST (GPIO 22)
    if (PIN_TFT_RST >= 0) {
      pinMode(PIN_TFT_RST, OUTPUT);
      digitalWrite(PIN_TFT_RST, HIGH);
      delay(20);
      digitalWrite(PIN_TFT_RST, LOW);
      delay(50);
      digitalWrite(PIN_TFT_RST, HIGH);
      delay(150);
    }

    // 4. Initialize both GC9A01 displays at safe 8 MHz
    initGC9A01(PIN_TFT_CS_LEFT);
    initGC9A01(PIN_TFT_CS_RIGHT);

    // 5. Allocate 240x40 strip canvas (19.2 KB RAM)
    strip = new GFXcanvas16(EYE_WIDTH, STRIP_HEIGHT);
    if (!strip || !strip->getBuffer()) {
      Serial.println("[EYE] ERROR: Failed to allocate strip buffer!");
      return false;
    }

    applyDisplaySettings(gState.rotLeft, gState.rotRight, gState.invertColors);

    // 6. Visible boot test: RED -> GREEN -> BLUE -> BENDER YELLOW
    Serial.println("[EYE] Boot test: RED -> GREEN -> BLUE -> BENDER YELLOW");
    fillScreenSolid(PIN_TFT_CS_LEFT,  pack565(255, 0, 0));
    fillScreenSolid(PIN_TFT_CS_RIGHT, pack565(255, 0, 0));
    delay(350);
    fillScreenSolid(PIN_TFT_CS_LEFT,  pack565(0, 220, 60));
    fillScreenSolid(PIN_TFT_CS_RIGHT, pack565(0, 220, 60));
    delay(350);
    fillScreenSolid(PIN_TFT_CS_LEFT,  pack565(30, 120, 255));
    fillScreenSolid(PIN_TFT_CS_RIGHT, pack565(30, 120, 255));
    delay(350);
    fillScreenSolid(PIN_TFT_CS_LEFT,  pack565(247, 236, 138));
    fillScreenSolid(PIN_TFT_CS_RIGHT, pack565(247, 236, 138));
    delay(350);

    digitalWrite(2, LOW);

    // 7. Build polar LUTs and palettes
    buildLUTs();
    memset(fireGrid, 0, sizeof(fireGrid));
    memset(eqLevel, 0, sizeof(eqLevel));
    memset(eqPeak, 0, sizeof(eqPeak));
    memset(eqPeakVel, 0, sizeof(eqPeakVel));
    return true;
  }

  void applyDisplaySettings(uint8_t rotL, uint8_t rotR, bool invert) {
    setRotationOnCS(PIN_TFT_CS_LEFT,  rotL);
    setRotationOnCS(PIN_TFT_CS_RIGHT, rotR);
    setInvertOnCS(PIN_TFT_CS_LEFT,  invert);
    setInvertOnCS(PIN_TFT_CS_RIGHT, invert);
  }

  void buildLUTs() {
    lutR = (uint8_t*)malloc(120 * 120);
    lutA = (uint8_t*)malloc(120 * 120);

    for (int y = 0; y < 120; ++y) {
      for (int x = 0; x < 120; ++x) {
        float fx = x + 0.5f;
        float fy = y + 0.5f;
        float r  = sqrtf(fx * fx + fy * fy);
        lutR[y * 120 + x] = (r > 170.0f) ? 170 : (uint8_t)(r + 0.5f);
        float a  = atan2f(fy, fx);
        uint8_t qa = (uint8_t)(a * (64.0f / (float)M_PI_2));
        if (qa > 63) qa = 63;
        lutA[y * 120 + x] = qa;
      }
    }

    for (int i = 0; i < 256; ++i) {
      uint8_t r, g, b;
      if (i < 64)       { r = i * 3; g = 0; b = 0; }
      else if (i < 128) { r = 192 + (i - 64); g = (i - 64) * 2; b = 0; }
      else if (i < 192) { r = 255; g = 128 + (i - 128) * 2; b = (i - 128) / 2; }
      else              { r = 255; g = 255; int bv = 32 + (i - 192) * 3; b = (bv > 255) ? 255 : (uint8_t)bv; }
      firePal[i] = pack565(r, g, b);
    }

    for (int i = 0; i < 256; ++i) {
      float ph = i * (2.0f * (float)M_PI / 256.0f);
      float w1 = 0.5f + 0.5f * sinf(ph);
      float w2 = 0.5f + 0.5f * sinf(ph * 2.0f + 1.3f);
      uint8_t r = (uint8_t)(30 + w1 * 225);
      uint8_t g = (uint8_t)(12 + w1 * w2 * 235);
      uint8_t b = (uint8_t)(55 + (1.0f - w1) * 165);
      hypnoPal[i] = pack565(r, g, b);
    }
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
        scleraLut[r] = pack565((uint8_t)min(255, (int)(baseR * shade)),
                               (uint8_t)min(255, (int)(baseG * shade)),
                               (uint8_t)min(255, (int)(baseB * shade)));
      }
    }
  }

  void stepFire(uint32_t nowMs) {
    if (nowMs - lastFireStepMs < 28) return;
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
      int row = y * FIRE_W, nextRow = (y + 1) * FIRE_W, next2Row = (y + 2) * FIRE_W;
      for (int x = 0; x < FIRE_W; ++x) {
        int xl = (x > 0) ? x - 1 : 0;
        int xr = (x < FIRE_W - 1) ? x + 1 : FIRE_W - 1;
        int sum = fireGrid[nextRow + xl] + fireGrid[nextRow + x] + fireGrid[nextRow + xr] + fireGrid[next2Row + x];
        int val = (sum >> 2) - ((int)(fastRand() % 11) + 2);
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

    eqBeatPulse = lerpf(eqBeatPulse, kickEnv, clampf(dt * 18.0f, 0.0f, 1.0f));

    for (int eye = 0; eye < 2; ++eye) {
      float stereoOffset = eye ? 0.85f : 0.0f;
      for (int b = 0; b < EQ_BANDS; ++b) {
        float target = 0.08f;
        float wave = 0.5f + 0.5f * sinf(tSec * (2.6f + b * 0.75f) + b * 1.1f + stereoOffset);
        if (b <= 2)      target = 0.15f + kickEnv * (0.82f - b * 0.07f) + wave * 0.15f;
        else if (b <= 6) target = 0.12f + snareEnv * 0.52f + (0.5f + 0.5f * sinf(tSec * bps * 1.5f + b * 0.9f + stereoOffset)) * 0.36f + wave * 0.14f;
        else             target = 0.08f + hatEnv * 0.62f + wave * 0.28f;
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

  void renderStrip(GFXcanvas16& spr, bool isRight, int y0,
                   BenderMood mood, float shockTimer, float tSec,
                   float px, float py, float pupilSize,
                   float topFrac, float botFrac, float tilt) {
    uint16_t* buf = spr.getBuffer();

    // ---- ANTENNA ELECTRIC SHOCK GLITCH ----
    if (shockTimer > 1.45f) {
      uint16_t cBg = pack565(12, 22, 34), cCyan = pack565(90, 248, 255);
      uint16_t cYellow = pack565(250, 238, 120), cDark = pack565(18, 34, 48);

      for (int sy = 0; sy < STRIP_HEIGHT; ++sy) {
        int y = y0 + sy;
        int ay = (y < 120) ? (119 - y) : (y - 120);
        const uint8_t* rowR = lutR + ay * 120;
        uint16_t* dst = buf + sy * EYE_WIDTH;
        uint32_t rv = fastRand() & 15;
        uint16_t barCol = (rv > 12) ? cCyan : ((rv > 9) ? cYellow : ((y & 4) ? cBg : cDark));

        for (int x = 0; x < 120; ++x) dst[x]       = (rowR[119 - x] >= 119) ? colBlack : barCol;
        for (int x = 0; x < 120; ++x) dst[120 + x] = (rowR[x]       >= 119) ? colBlack : barCol;
      }
      int boltY = 120 + (int)((fastRand() % 31) - 15);
      if (y0 <= 165 && y0 + STRIP_HEIGHT >= 75) {
        int prevX = 16, prevY = 120 - y0;
        for (int bx = 40; bx <= 224; bx += 26) {
          int by = boltY + (int)((fastRand() % 76) - 38) - y0;
          spr.drawLine(prevX, prevY, bx, by, 0xFFFF);
          spr.drawLine(prevX, prevY + 1, bx, by + 1, cCyan);
          prevX = bx; prevY = by;
        }
      }
      return;
    }

    // ---- HYPNOTOAD SPIRAL ----
    if (mood == MOOD_HYPNO) {
      int dir = isRight ? -1 : 1;
      int phaseRot = (int)(tSec * 210.0f) * dir;
      int phaseRad = (int)(tSec * 165.0f);

      for (int sy = 0; sy < STRIP_HEIGHT; ++sy) {
        int y = y0 + sy;
        bool yNeg = (y < 120);
        int ay = yNeg ? (119 - y) : (y - 120);
        const uint8_t* rowR = lutR + ay * 120;
        const uint8_t* rowA = lutA + ay * 120;
        uint16_t* dst = buf + sy * EYE_WIDTH;

        for (int x = 0; x < 240; ++x) {
          bool xNeg = (x < 120);
          int ax = xNeg ? (119 - x) : (x - 120);
          uint8_t r = rowR[ax];
          if (r >= 119) { dst[x] = colBlack; continue; }
          uint8_t qa = rowA[ax];
          uint8_t ang = (!xNeg) ? (yNeg ? (uint8_t)(255 - qa) : qa)
                                : (yNeg ? (uint8_t)(128 + qa) : (uint8_t)(127 - qa));
          uint8_t idx = (uint8_t)((r * 5 - phaseRad) + ((int)ang * 3 + phaseRot));
          uint16_t c = hypnoPal[idx];
          if (r > 111) c = darken565(c, (uint8_t)((119 - r) * 30));
          dst[x] = c;
        }
      }
      int hs = (int)(22.0f + sinf(tSec * 12.0f) * 8.0f);
      int pTop = 120 - hs / 2 - y0;
      if (pTop < STRIP_HEIGHT && pTop + hs > 0) spr.fillRoundRect(120 - hs / 2, pTop, hs, hs, 3, colBlack);
      applyEyelidsFixed(buf, y0, topFrac, botFrac, tilt);
      return;
    }

    // ---- MUSIC / EQUALIZER ----
    if (mood == MOOD_EQUALIZER) {
      int eyeIdx = isRight ? 1 : 0;
      uint8_t ringGlow = (uint8_t)(65 + eqBeatPulse * 190);
      uint16_t cRing  = pack565(ringGlow, (uint8_t)(ringGlow * 0.28f), (uint8_t)min(255, (int)ringGlow + 40));
      uint16_t cBgIn  = pack565(10, 12, 22);
      uint16_t cBgOut = pack565(5, 6, 12);

      for (int sy = 0; sy < STRIP_HEIGHT; ++sy) {
        int y = y0 + sy;
        int ay = (y < 120) ? (119 - y) : (y - 120);
        const uint8_t* rowR = lutR + ay * 120;
        uint16_t* dst = buf + sy * EYE_WIDTH;
        for (int x = 0; x < 120; ++x) {
          uint8_t r = rowR[119 - x];
          dst[x] = (r >= 119) ? colBlack : ((r >= 111) ? cRing : ((r > 86) ? cBgOut : cBgIn));
        }
        for (int x = 0; x < 120; ++x) {
          uint8_t r = rowR[x];
          dst[120 + x] = (r >= 119) ? colBlack : ((r >= 111) ? cRing : ((r > 86) ? cBgOut : cBgIn));
        }
      }

      const int baseLineY = 192, maxBarH = 144, startX = 32, pitchX = 18, barW = 13;
      for (int b = 0; b < EQ_BANDS; ++b) {
        int bx = startX + b * pitchX;
        int bh = (int)(eqLevel[eyeIdx][b] * maxBarH);
        int barTopY = baseLineY - bh;

        for (int segY = baseLineY - 6; segY >= barTopY; segY -= 7) {
          int localY = segY - y0;
          if (localY + 5 <= 0 || localY >= STRIP_HEIGHT) continue;
          float norm = (float)(baseLineY - segY) / (float)maxBarH;
          uint8_t rr, gg, bb;
          if (norm < 0.35f)      { float t = norm / 0.35f; rr = 0; gg = (uint8_t)(210 + t * 45); bb = (uint8_t)(240 * (1.0f - t * 0.7f)); }
          else if (norm < 0.70f) { float t = (norm - 0.35f) / 0.35f; rr = (uint8_t)(t * 255); gg = 255; bb = (uint8_t)(60 * (1.0f - t)); }
          else                   { float t = (norm - 0.70f) / 0.30f; rr = 255; gg = (uint8_t)(215 * (1.0f - t * 0.85f)); bb = (uint8_t)(t * 145); }
          spr.fillRect(bx, localY, barW, 5, pack565(rr, gg, bb));
        }

        int localPeakY = baseLineY - (int)(eqPeak[eyeIdx][b] * maxBarH) - 4 - y0;
        if (localPeakY + 4 > 0 && localPeakY < STRIP_HEIGHT) spr.fillRect(bx, localPeakY, barW, 3, 0xFFFF);
      }

      int localBase = (baseLineY + 2) - y0;
      if (localBase >= 0 && localBase < STRIP_HEIGHT) spr.fillRect(30, localBase, 180, 2, pack565(70, 90, 120));

      for (int sy = 0; sy < STRIP_HEIGHT; ++sy) {
        int y = y0 + sy;
        int ay = (y < 120) ? (119 - y) : (y - 120);
        const uint8_t* rowR = lutR + ay * 120;
        uint16_t* dst = buf + sy * EYE_WIDTH;
        for (int x = 0; x < 120; ++x) { uint8_t r = rowR[119 - x]; if (r >= 119) dst[x] = colBlack; else if (r >= 112) dst[x] = cRing; }
        for (int x = 0; x < 120; ++x) { uint8_t r = rowR[x];       if (r >= 119) dst[120 + x] = colBlack; else if (r >= 112) dst[120 + x] = cRing; }
      }
      return;
    }

    // ---- FIRE / CIGAR MODE ----
    if (mood == MOOD_FIRE) {
      int xShift = isRight ? 7 : 0;
      for (int sy = 0; sy < STRIP_HEIGHT; ++sy) {
        int y = y0 + sy;
        int ay = (y < 120) ? (119 - y) : (y - 120);
        const uint8_t* rowR = lutR + ay * 120;
        uint16_t* dst = buf + sy * EYE_WIDTH;
        const uint8_t* fRow = fireGrid + ((y * (FIRE_H - 1)) / 239) * FIRE_W;

        for (int x = 0; x < 240; ++x) {
          int ax = (x < 120) ? (119 - x) : (x - 120);
          uint8_t r = rowR[ax];
          if (r >= 119) { dst[x] = colBlack; continue; }
          uint8_t heat = fRow[((x >> 2) + xShift) % FIRE_W];
          if (heat > 38) {
            uint16_t fc = firePal[heat];
            if (r > 108) fc = darken565(fc, (uint8_t)((119 - r) * 23));
            dst[x] = fc;
          } else {
            dst[x] = darken565(scleraLut[r], 165);
          }
        }
      }

      int half = (int)(pupilSize * 0.5f);
      int pCx = 120 + (int)px, pCy = 120 + (int)py - y0;
      if (pCy + half > 0 && pCy - half < STRIP_HEIGHT) {
        spr.fillRoundRect(pCx - half, pCy - half, (int)pupilSize, (int)pupilSize, 3, colBlack);
        spr.fillCircle(pCx - half / 3, pCy + half / 4, 5 + (int)(fastRand() & 3), pack565(255, 195, 55));
      }
      applyEyelidsFixed(buf, y0, topFrac, botFrac, tilt);
      return;
    }

    // ---- STANDARD FUTURAMA BENDER EYES (Fast symmetric scanlines) ----
    for (int sy = 0; sy < STRIP_HEIGHT; ++sy) {
      int y = y0 + sy;
      int ay = (y < 120) ? (119 - y) : (y - 120);
      const uint8_t* rowR = lutR + ay * 120;
      uint16_t* dst = buf + sy * EYE_WIDTH;
      for (int x = 0; x < 120; ++x) {
        uint16_t c = scleraLut[rowR[x]];
        dst[119 - x] = c;
        dst[120 + x] = c;
      }
    }

    if (mood == MOOD_DRUNK) {
      uint16_t cVein = pack565(205, 36, 36);
      auto drawVein = [&](int x1, int y1, int x2, int y2, int x3, int y3) {
        spr.drawLine(x1, y1 - y0, x2, y2 - y0, cVein);
        spr.drawLine(x2, y2 - y0, x3, y3 - y0, cVein);
        spr.drawLine(x1, y1 - y0 + 1, x2, y2 - y0 + 1, cVein);
      };
      drawVein(16,  86,  45,  97,  64, 108);
      drawVein(26, 166,  54, 154,  74, 146);
      drawVein(224, 92, 195, 104, 174, 111);
      drawVein(212,172, 184, 158, 166, 149);
      drawVein(116,222, 120, 196, 128, 182);
    }

    if (mood == MOOD_TERMINATOR) {
      uint16_t cHud = pack565(255, 185, 175);
      spr.drawCircle(120, 120 - y0, 66, cHud);
      spr.drawFastHLine(28, 120 - y0, 184, cHud);
      spr.drawFastVLine(120, 28 - y0, 184, cHud);
    }

    int pCx = 120 + (int)px, pCy = 120 + (int)py - y0;
    int pSz = (int)pupilSize, half = pSz / 2;

    if (mood == MOOD_MONEY) {
      int sz = (sinf(tSec * 8.0f) > 0.0f) ? 8 : 7;
      int tx = pCx - 3 * sz, ty = pCy - 4 * sz;
      if (ty + 8 * sz > 0 && ty < STRIP_HEIGHT) {
        spr.setTextSize(sz); spr.setTextWrap(false);
        spr.setTextColor(pack565(8, 42, 18));
        spr.setCursor(tx + 3, ty + 3); spr.print("$");
        spr.setCursor(tx - 2, ty - 2); spr.print("$");
        spr.setTextColor(pack565(18, 155, 52));
        spr.setCursor(tx, ty);         spr.print("$");
      }
    } else if (mood == MOOD_TERMINATOR) {
      if (pCy + half + 12 > 0 && pCy - half - 12 < STRIP_HEIGHT) {
        spr.fillRect(pCx - half, pCy - half, pSz, pSz, pack565(26, 4, 4));
        spr.drawRect(pCx - half - 6, pCy - half - 6, pSz + 12, pSz + 12, pack565(255, 240, 140));
        spr.drawRect(pCx - half - 5, pCy - half - 5, pSz + 10, pSz + 10, pack565(255, 240, 140));
        spr.fillRect(pCx - 6, pCy - 6, 12, 12, pack565(255, 35, 35));
      }
    } else {
      if (pCy + half > 0 && pCy - half < STRIP_HEIGHT) {
        spr.fillRoundRect(pCx - half, pCy - half, pSz, pSz, 3, colBlack);
      }
    }

    applyEyelidsFixed(buf, y0, topFrac, botFrac, tilt);

    if (mood == MOOD_SLEEP) {
      int zY = (int)(126.0f - fmodf(tSec * 22.0f, 52.0f)) - y0;
      int zX = 104 + (int)(sinf(tSec * 2.5f) * 14.0f);
      if (zY + 24 > 0 && zY < STRIP_HEIGHT) {
        spr.setTextSize(3);
        spr.setTextColor(pack565(150, 175, 210));
        spr.setCursor(zX, zY);
        spr.print(isRight ? "Z" : "z");
      }
    }
  }

  // Ultra-fast integer fixed-point eyelid + cast shadow + circular bezel (ZERO float per pixel!)
  void applyEyelidsFixed(uint16_t* buf, int y0, float topFrac, float botFrac, float tilt) {
    bool hasTop = (topFrac > 0.01f);
    bool hasBot = (botFrac > 0.01f);

    int32_t topSlope = (int32_t)(tilt * 256.0f);
    int32_t topStart = (int32_t)(topFrac * 240.0f * 256.0f) - 120 * topSlope;
    int32_t botSlope = (int32_t)(-tilt * 0.35f * 256.0f);
    int32_t botStart = (int32_t)((240.0f - botFrac * 240.0f) * 256.0f) - 120 * botSlope;

    for (int sy = 0; sy < STRIP_HEIGHT; ++sy) {
      int y = y0 + sy;
      int32_t y256 = y << 8;
      int ay = (y < 120) ? (119 - y) : (y - 120);
      const uint8_t* rowR = lutR + ay * 120;
      uint16_t* dst = buf + sy * EYE_WIDTH;

      int32_t tEdge = topStart;
      int32_t bEdge = botStart;

      for (int x = 0; x < 240; ++x) {
        int ax = (x < 120) ? (119 - x) : (x - 120);
        uint8_t r = rowR[ax];

        if (r >= 119) {
          dst[x] = colBlack;
        } else {
          if (hasTop) {
            int32_t d = y256 - tEdge;
            if (d < -1536)      dst[x] = colLidFill;     // < -6 px
            else if (d < 0)     dst[x] = colLidBorder;   // -6..0 px
            else if (d < 3328)  dst[x] = darken565(dst[x], (uint8_t)(165 + ((d * 90) / 3328))); // 0..13 px shadow
          }
          if (hasBot) {
            int32_t d = bEdge - y256;
            if (d < -1536)      dst[x] = colLidFill;
            else if (d < 0)     dst[x] = colLidBorder;
          }
          if (r >= 114) {
            dst[x] = darken565(dst[x], (uint8_t)((119 - r) * 44));
          }
        }
        tEdge += topSlope;
        bEdge += botSlope;
      }
    }
  }

  void renderEye(int csPin, bool isRight,
                 BenderMood mood, float shockTimer, float tSec,
                 float px, float py, float pupilSize,
                 float topFrac, float botFrac, float tilt) {
    beginFullFrame(csPin);
    for (int s = 0; s < NUM_STRIPS; ++s) {
      renderStrip(*strip, isRight, s * STRIP_HEIGHT, mood, shockTimer, tSec,
                  px, py, pupilSize, topFrac, botFrac, tilt);
      SPI.writePixels(strip->getBuffer(), (uint32_t)EYE_WIDTH * STRIP_HEIGHT * 2);
    }
    endFullFrame(csPin);
  }

  void renderBothEyes(float dt, uint32_t nowMs) {
    float tSec = nowMs * 0.001f;

    BenderMood mood;
    float shockTimer;
    uint16_t bpm;
    bool swapEyes;
    bool configDirty = false;
    uint8_t rotL, rotR;
    bool inv;

    if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(5)) == pdTRUE) {
      mood       = gState.mood;
      shockTimer = gState.shockTimer;
      bpm        = gState.eqBpm;
      swapEyes   = gState.swapEyes;
      if (gState.displayConfigDirty) {
        configDirty = true;
        rotL = gState.rotLeft;
        rotR = gState.rotRight;
        inv  = gState.invertColors;
        gState.displayConfigDirty = false;
      }
      xSemaphoreGive(gStateMutex);
    } else {
      return;
    }

    if (configDirty) applyDisplaySettings(rotL, rotR, inv);
    if (mood == MOOD_FIRE)      stepFire(nowMs);
    if (mood == MOOD_EQUALIZER) stepEqualizer(dt, tSec, bpm);

    updateScleraPalette(gState.colR, gState.colG, gState.colB);

    const MoodPreset& preset = MOOD_PRESETS[mood];
    float microX = sinf(tSec * 1.3f) * 0.025f;
    float microY = cosf(tSec * 1.7f) * 0.020f;

    auto computeEyeAndDraw = [&](int csPin, bool isRight) {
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
      } else {
        px += isRight ? -4.0f : 4.0f;
      }

      if (preset.jitter > 0.0f) {
        px += ((float)(fastRand() & 255) / 127.5f - 1.0f) * preset.jitter * 2.2f;
        py += ((float)(fastRand() & 255) / 127.5f - 1.0f) * preset.jitter * 2.2f;
      }

      float topF = isRight ? gState.topR : gState.topL;
      float botF = isRight ? gState.botR : gState.botL;
      float tlt  = isRight ? gState.tiltR : gState.tiltL;
      if (mood == MOOD_SLEEP) topF += sinf(tSec * 1.8f) * 0.018f;

      float effTop = min(0.60f, topF + gState.blink * (0.58f - topF));
      float effBot = min(0.52f, botF + gState.blink * (0.48f - botF));

      renderEye(csPin, isRight, mood, shockTimer, tSec,
                px, py, gState.pupil, effTop, effBot, tlt);
    };

    if (!swapEyes) {
      computeEyeAndDraw(PIN_TFT_CS_LEFT,  false);
      computeEyeAndDraw(PIN_TFT_CS_RIGHT, true);
    } else {
      computeEyeAndDraw(PIN_TFT_CS_RIGHT, false);
      computeEyeAndDraw(PIN_TFT_CS_LEFT,  true);
    }
  }
};

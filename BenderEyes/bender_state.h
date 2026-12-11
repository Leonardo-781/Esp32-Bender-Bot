#pragma once
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

enum BenderMood : uint8_t {
  MOOD_NORMAL = 0,      // Entediado classico (Futurama)
  MOOD_SUSPICIOUS,      // Desconfiado (squint assimetrico)
  MOOD_ANGRY,           // Bravo (\ /)
  MOOD_DRUNK,           // Bebado (veias vermelhas, vesgo, palpebras pesadas)
  MOOD_MONEY,           // Dinheiro ($)
  MOOD_HYPNO,           // Hipnotizado (espiral Hypnotoad)
  MOOD_TERMINATOR,      // Kill All Humans (mira scanner vermelha)
  MOOD_FIRE,            // Fogo / Charuto (chamas refletidas + palpebra relaxada)
  MOOD_EQUALIZER,       // Musica / Equalizador (barras de espectro neon + peak hold)
  MOOD_SHOCKED,         // Assustado (arregalado + pupila tremendo)
  MOOD_SLEEP,           // Dormindo (palpebras respirando + Zzz)
  MOOD_COUNT
};

struct MoodPreset {
  const char* id;
  const char* name;
  float topL, topR;       // Upper eyelid fraction [0..0.60]
  float botL, botR;       // Lower eyelid fraction [0..0.52]
  float tiltL, tiltR;     // Eyelid slope (tan of angle, e.g. +0.26 = angry inward)
  float pupilSize;        // Square pupil width in px
  float jitter;           // Micro-shake amplitude in px
  uint8_t r, g, b;        // Base sclera RGB color
};

static const MoodPreset MOOD_PRESETS[MOOD_COUNT] = {
  // id,           name,              topL,  topR,  botL,  botR,  tiltL, tiltR, pupil, jitter,   R,   G,   B
  { "normal",     "Entediado",        0.30f, 0.30f, 0.00f, 0.00f,  0.00f,  0.00f, 44.0f, 0.0f, 247, 236, 138 },
  { "suspicious", "Desconfiado",      0.44f, 0.37f, 0.31f, 0.29f,  0.05f, -0.02f, 34.0f, 0.0f, 247, 236, 138 },
  { "angry",      "Bravo",            0.36f, 0.36f, 0.14f, 0.14f,  0.28f, -0.28f, 32.0f, 2.2f, 252, 206, 130 },
  { "drunk",      "Bebado",           0.50f, 0.33f, 0.13f, 0.06f, -0.15f,  0.09f, 38.0f, 0.6f, 246, 222, 150 },
  { "money",      "Dinheiro $",       0.16f, 0.16f, 0.00f, 0.00f, -0.05f,  0.05f, 48.0f, 0.0f, 250, 240, 145 },
  { "hypno",      "Hipnotizado",      0.06f, 0.06f, 0.00f, 0.00f,  0.00f,  0.00f, 30.0f, 0.0f, 247, 236, 138 },
  { "terminator", "Kill All Humans",  0.31f, 0.31f, 0.12f, 0.12f,  0.15f, -0.15f, 36.0f, 0.8f, 255,  72,  62 },
  { "fire",       "Fogo / Charuto",   0.38f, 0.34f, 0.08f, 0.08f, -0.06f,  0.05f, 38.0f, 0.4f, 255, 196, 108 },
  { "equalizer",  "Musica / EQ",      0.08f, 0.08f, 0.00f, 0.00f,  0.00f,  0.00f, 36.0f, 0.0f,  20,  22,  32 },
  { "shocked",    "Assustado",        0.00f, 0.00f, 0.00f, 0.00f,  0.00f,  0.00f, 20.0f, 3.4f, 255, 248, 180 },
  { "sleep",      "Dormindo",         0.55f, 0.55f, 0.48f, 0.48f,  0.00f,  0.00f, 40.0f, 0.0f, 220, 210, 125 },
};

struct BenderState {
  // User-controlled targets (written by Core 0 Web/Touch/Serial, read by Core 1 Renderer)
  BenderMood mood = MOOD_NORMAL;
  BenderMood prevMoodBeforeShock = MOOD_NORMAL;
  bool autoGaze = true;
  bool autoMood = false;
  float manualGazeX = 0.0f;     // [-1..1]
  float manualGazeY = 0.0f;     // [-1..1]
  bool blinkRequested = false;
  float shockTimer = 0.0f;      // > 0 during antenna shock glitch + angry recovery
  uint16_t eqBpm = 122;         // Equalizer tempo [70..180]

  // Display calibration (persisted in NVS Preferences)
  uint8_t rotLeft = 0;          // 0..3 (0, 90, 180, 270 deg)
  uint8_t rotRight = 0;         // 0..3
  bool invertColors = true;     // GC9A01 IPS default is true
  bool swapEyes = false;        // Swap left/right CS assignment in software
  bool displayConfigDirty = false;

  // Antenna touch telemetry & config
  bool touchEnabled = true;
  uint16_t touchBaseline = 60;
  uint16_t touchLastVal = 60;
  uint8_t touchSensitivity = 35; // % drop below baseline required to trigger (15..60)
  bool touchRecalRequested = false;

  // Runtime telemetry (written by Core 1)
  float currentFps = 0.0f;
  uint32_t frameCount = 0;

  // Internal animated physics state (Core 1 only)
  float gazeX = 0.0f, gazeY = 0.0f;
  float targetX = 0.0f, targetY = 0.0f;
  float velX = 0.0f, velY = 0.0f;
  float topL = 0.30f, topR = 0.30f;
  float botL = 0.00f, botR = 0.00f;
  float tiltL = 0.0f, tiltR = 0.0f;
  float pupil = 44.0f;
  float colR = 247.0f, colG = 236.0f, colB = 138.0f;

  float blink = 0.0f;
  uint8_t blinkPhase = 0;       // 0=idle, 1=closing, 2=opening
  bool doubleBlinkPending = false;
  uint32_t nextBlinkMs = 2600;
  uint32_t nextSaccadeMs = 1400;
  uint32_t nextAutoMoodMs = 12000;
  uint32_t doubleBlinkAtMs = 0;
};

extern BenderState gState;
extern SemaphoreHandle_t gStateMutex;

inline float clampf(float v, float lo, float hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}

inline float lerpf(float a, float b, float t) {
  return a + (b - a) * t;
}

// Audio event hook (ready for DFPlayer Mini / MAX98357A later!)
inline void benderOnAudioEvent(const char* eventName) {
  (void)eventName;
  // When ENABLE_DFPLAYER or ENABLE_I2S_AUDIO is enabled in config.h,
  // map events ("boot", "antenna_shock", "angry", "drunk", "fire", "money", "terminator")
  // to MP3 track numbers here!
}

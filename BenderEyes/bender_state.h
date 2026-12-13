#pragma once
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

enum BenderMood : uint8_t {
  MOOD_NORMAL = 0,      // Entediado classico (Futurama + micro-expressoes vivas)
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
  MOOD_HAPPY,           // Feliz / Rindo (arcos sorridentes ^ ^)
  MOOD_LOVE,            // Apaixonado (coracoes vermelhos batendo)
  MOOD_COOL,            // Deal With It (oculos escuros descendo + reflexo)
  MOOD_WINK,            // Piscadela sarcastica
  MOOD_DIZZY,           // Tonto / Nocaute (X X girando + estrelinhas)
  MOOD_MATRIX,          // Matrix (chuva verde de codigo)
  MOOD_LOADING,         // Carregando / Pensando (anel giratorio ciano)
  MOOD_GLITCH,          // Erro / Glitch RGB
  MOOD_EUREKA,          // Show sincronizado 22s: "Agora eu entendi!"
  MOOD_COUNT
};

// Touch action behavior on GPIO 32
enum TouchActionMode : uint8_t {
  TOUCH_MODE_BOTH = 0,       // Quick tap = Next mood, Long hold (>=0.85s) = Electric shock!
  TOUCH_MODE_NEXT_ONLY = 1,  // Always cycle to next mood
  TOUCH_MODE_SHOCK_ONLY = 2  // Always electric shock + angry
};

struct MoodPreset {
  const char* id;
  const char* name;
  float topL, topR;       // Upper eyelid fraction [0..0.60]
  float botL, botR;       // Lower eyelid fraction [0..0.52]
  float tiltL, tiltR;     // Eyelid slope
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
  { "happy",      "Feliz / Rindo",    0.04f, 0.04f, 0.22f, 0.22f,  0.00f,  0.00f, 42.0f, 0.0f, 252, 242, 152 },
  { "love",       "Apaixonado",       0.12f, 0.12f, 0.04f, 0.04f, -0.04f,  0.04f, 48.0f, 0.0f, 255, 232, 165 },
  { "cool",       "Deal With It",     0.24f, 0.24f, 0.00f, 0.00f,  0.00f,  0.00f, 42.0f, 0.0f, 247, 236, 138 },
  { "wink",       "Piscadela",        0.48f, 0.20f, 0.42f, 0.08f,  0.00f, -0.10f, 42.0f, 0.0f, 250, 238, 142 },
  { "dizzy",      "Tonto / X X",      0.14f, 0.18f, 0.05f, 0.05f, -0.08f,  0.08f, 42.0f, 1.2f, 236, 242, 150 },
  { "matrix",     "Matrix",           0.04f, 0.04f, 0.00f, 0.00f,  0.00f,  0.00f, 36.0f, 0.0f,  10,  26,  14 },
  { "loading",    "Carregando",       0.04f, 0.04f, 0.00f, 0.00f,  0.00f,  0.00f, 36.0f, 0.0f,  12,  18,  28 },
  { "glitch",     "Erro / Glitch",    0.04f, 0.04f, 0.00f, 0.00f,  0.00f,  0.00f, 36.0f, 2.5f,  28,  14,  24 },
  { "eureka",     "Agora Entendi!",   0.00f, 0.00f, 0.00f, 0.00f,  0.00f,  0.00f, 24.0f, 0.0f, 255, 248, 175 },
};

struct BenderState {
  // User-controlled targets (Core 0 -> Core 1)
  BenderMood mood = MOOD_NORMAL;
  BenderMood prevMoodBeforeShock = MOOD_NORMAL;
  BenderMood renderMood = MOOD_NORMAL;  // Effective mood rendered (differs during choreographed Eureka!)
  bool autoGaze = true;
  bool autoMood = false;
  float manualGazeX = 0.0f;
  float manualGazeY = 0.0f;
  bool blinkRequested = false;
  float shockTimer = 0.0f;
  uint16_t eqBpm = 122;

  // Display calibration (persisted in NVS)
  uint8_t rotLeft = 0;
  uint8_t rotRight = 0;
  bool invertColors = true;
  bool swapEyes = false;
  bool fastSpi = true;            // true = 40 MHz Turbo, false = 24 MHz Safe
  bool displayConfigDirty = false;

  // Antenna Touch on GPIO 32 (persisted in NVS - Capacitive Wire OR Digital TTP223)
  bool touchEnabled = true;
  bool touchCapacitive = true;
  bool touchActiveLow = false;
  uint8_t touchActionMode = TOUCH_MODE_BOTH;
  uint8_t touchCapSens = 78;
  bool touchPressedNow = false;
  uint16_t touchCapRaw = 0;
  uint16_t touchCapBase = 0;

  // Audio (MAX98357A I2S + HSPI MicroSD)
  bool audioEnabled = true;
  bool autoTalk = false;
  uint8_t audioVolume = 90;
  bool i2sReady = false;
  bool sdReady = false;
  uint32_t sdSizeMB = 0;
  uint16_t sdWavCount = 0;
  bool audioPlaying = false;
  float audioLiveLevel = 0.0f;    // Real-time audio energy [0..1] for Speech-Reactive Eyes & EQ!

  // Telemetry (Core 1 -> Core 0)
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

  // Natural eye life + choreography state (Core 1)
  float speechEnv = 0.0f;         // Smoothed voice energy for speech-reactive eyelids/pupils
  float focusConv = 0.0f;         // Dynamic convergence when looking near
  float eurekaFlash = 0.0f;       // Realization glow pulse during MOOD_EUREKA
  float moodElapsed = 0.0f;       // Seconds spent in current mood
  BenderMood lastPhysicsMood = MOOD_NORMAL;
  uint8_t microExpr = 0;          // 0=none, 1=eyeRoll, 2=quickSquint, 3=nearFocus, 4=quickWink
  float microExprTimer = 0.0f;
  uint32_t nextMicroExprMs = 9000;

  float blink = 0.0f;
  uint8_t blinkPhase = 0;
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

// Implemented in audio_sd.h / BenderEyes.ino
void benderOnAudioEvent(const char* eventName);

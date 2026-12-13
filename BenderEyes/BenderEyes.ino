// =========================================================================
// BENDER ANIMATED EYES v2.5 TURBO + AUDIO - ESP32 DevKit v1
// Features:
//   - Core 1: Turbo 40MHz Dirty-Strip GC9A01 Dual-Eye Engine (~60 FPS)
//   - Core 0: MAX98357A I2S + HSPI MicroSD WAV Player + Built-in Synth
//   - Core 0: Wi-Fi Offline Control Panel + Dual-Mode Touch on GPIO 32:
//       * Native Capacitive Wire (touchRead 32) OR Digital TTP223 ISR
//       * Quick Tap -> Next Expression | Long Hold (>=0.85s) -> Electric Shock!
// =========================================================================

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <Update.h>
#include "config.h"
#include "bender_state.h"
#include "eye_renderer.h"
#include "audio_sd.h"
#include "web_ui.h"

BenderState gState;
SemaphoreHandle_t gStateMutex = nullptr;
BenderEyeRenderer renderer;
BenderAudioSD audioSys;
WebServer server(80);
DNSServer dnsServer;
Preferences prefs;

static String gStaIp = "";
static bool gApActive = false;

void benderOnAudioEvent(const char* eventName) {
  audioSys.playEvent(eventName);
}

// =========================================================================
// PERSISTENT SETTINGS (NVS FLASH)
// =========================================================================
void loadSettings() {
  prefs.begin("bender", true);
  gState.rotLeft         = prefs.getUChar("rotL", 0) & 3;
  gState.rotRight        = prefs.getUChar("rotR", 0) & 3;
  gState.invertColors    = prefs.getBool("inv", true);
  gState.swapEyes        = prefs.getBool("swap", false);
  gState.fastSpi         = prefs.getBool("fast", true);
  gState.touchEnabled    = prefs.getBool("tEn", true);
  gState.touchCapacitive = prefs.getBool("tCap", true);   // Default: direct copper wire on GPIO 32!
  gState.touchActiveLow  = prefs.getBool("tLow", false);
  gState.touchActionMode = prefs.getUChar("tMode", TOUCH_MODE_BOTH);
  gState.touchCapSens    = (uint8_t)clampf(prefs.getUChar("tSens", 78), 55, 92);
  if (gState.touchActionMode > TOUCH_MODE_SHOCK_ONLY) gState.touchActionMode = TOUCH_MODE_BOTH;
  gState.eqBpm           = (uint16_t)clampf(prefs.getUShort("bpm", 122), 70, 180);
  gState.audioEnabled    = prefs.getBool("aEn", true);
  gState.autoTalk        = prefs.getBool("aTalk", false);
  gState.audioVolume     = (uint8_t)clampf(prefs.getUChar("aVol", 90), 0, 100);
  prefs.end();
}

void saveDisplaySettings() {
  prefs.begin("bender", false);
  prefs.putUChar("rotL", gState.rotLeft);
  prefs.putUChar("rotR", gState.rotRight);
  prefs.putBool("inv", gState.invertColors);
  prefs.putBool("swap", gState.swapEyes);
  prefs.putBool("fast", gState.fastSpi);
  prefs.end();
}

void saveTouchSettings() {
  prefs.begin("bender", false);
  prefs.putBool("tEn", gState.touchEnabled);
  prefs.putBool("tCap", gState.touchCapacitive);
  prefs.putBool("tLow", gState.touchActiveLow);
  prefs.putUChar("tMode", gState.touchActionMode);
  prefs.putUChar("tSens", gState.touchCapSens);
  prefs.end();
}

void saveAudioSettings() {
  prefs.begin("bender", false);
  prefs.putBool("aEn", gState.audioEnabled);
  prefs.putBool("aTalk", gState.autoTalk);
  prefs.putUChar("aVol", gState.audioVolume);
  prefs.end();
}

// =========================================================================
// DUAL-MODE ANTENNA TOUCH ON GPIO 32:
//   Mode A: Native ESP32 Capacitive Wire (touchRead(32) + Auto-Calibration)
//   Mode B: Digital TTP223 Module (IRAM_ATTR Hardware Interrupt)
// Quick Tap (< 850ms) -> Next Mood | Long Hold (>= 850ms) -> Electric Shock!
// =========================================================================
static bool              gIsrAttached    = false;
static volatile bool     gIsrActiveLow   = false;
static volatile bool     gIsrPressed     = false;
static volatile bool     gIsrLongHandled = false;
static volatile uint32_t gIsrPressMs     = 0;
static volatile uint32_t gIsrLastEdgeMs  = 0;
static volatile uint8_t  gIsrTapQueue    = 0;
static volatile uint8_t  gIsrPressQueue  = 0;

// Capacitive filter state
static float    gCapBaseline     = 60.0f;
static bool     gCapPressed      = false;
static bool     gCapLongHandled  = false;
static uint32_t gCapPressMs      = 0;
static uint32_t gCapLastSampleMs = 0;
static uint8_t  gCapHitCount     = 0;
static uint8_t  gCapRelCount     = 0;

void IRAM_ATTR ttp223ISR() {
  uint32_t now = (uint32_t)(esp_timer_get_time() / 1000ULL);
  if (now - gIsrLastEdgeMs < 18) return;
  gIsrLastEdgeMs = now;

  bool rawHigh = (digitalRead(PIN_ANTENNA_TOUCH) == HIGH);
  bool pressed = gIsrActiveLow ? !rawHigh : rawHigh;

  if (pressed && !gIsrPressed) {
    gIsrPressed     = true;
    gIsrPressMs     = now;
    gIsrLongHandled = false;
    if (gIsrPressQueue < 8) gIsrPressQueue++;
  } else if (!pressed && gIsrPressed) {
    gIsrPressed = false;
    uint32_t held = now - gIsrPressMs;
    if (!gIsrLongHandled && held >= 15 && held < TOUCH_LONG_PRESS_MS) {
      if (gIsrTapQueue < 8) gIsrTapQueue++;
    }
  }
}

void calibrateCapacitiveBaseline() {
  uint32_t sum = 0;
  int valid = 0;
  for (int i = 0; i < 24; i++) {
    uint16_t v = touchRead(PIN_ANTENNA_TOUCH);
    if (v > 0 && v < 4095) { sum += v; valid++; }
    delay(6);
  }
  gCapBaseline = (valid > 0) ? ((float)sum / (float)valid) : 60.0f;
  gCapPressed = false;
  gCapLongHandled = false;
  gCapHitCount = 0;
  gCapRelCount = 0;
  if (gStateMutex && xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(15)) == pdTRUE) {
    gState.touchCapBase = (uint16_t)(gCapBaseline + 0.5f);
    gState.touchCapRaw  = gState.touchCapBase;
    gState.touchPressedNow = false;
    xSemaphoreGive(gStateMutex);
  }
  Serial.printf("[TOUCH] Capacitive wire calibrated on GPIO %d: baseline=%.1f (trigger < %.1f)\n",
                PIN_ANTENNA_TOUCH, gCapBaseline, gCapBaseline * (gState.touchCapSens / 100.0f));
}

void setupTouchSensor() {
  if (gIsrAttached) {
    detachInterrupt(digitalPinToInterrupt(PIN_ANTENNA_TOUCH));
    gIsrAttached = false;
  }

  if (gState.touchCapacitive) {
    // Native ESP32 capacitive touch (do NOT set pinMode digital!)
    calibrateCapacitiveBaseline();
  } else {
    gIsrActiveLow = gState.touchActiveLow;
    pinMode(PIN_ANTENNA_TOUCH, gState.touchActiveLow ? INPUT_PULLUP : INPUT_PULLDOWN);
    delay(5);
    bool rawHigh = (digitalRead(PIN_ANTENNA_TOUCH) == HIGH);
    gIsrPressed     = gIsrActiveLow ? !rawHigh : rawHigh;
    gIsrLongHandled = gIsrPressed;
    gIsrTapQueue    = 0;
    gIsrPressQueue  = 0;
    attachInterrupt(digitalPinToInterrupt(PIN_ANTENNA_TOUCH), ttp223ISR, CHANGE);
    gIsrAttached = true;
    Serial.printf("[TOUCH] TTP223 ISR ready on GPIO %d (%s, initial=%s)\n",
                  PIN_ANTENNA_TOUCH, gState.touchActiveLow ? "Active-LOW" : "Active-HIGH",
                  gIsrPressed ? "PRESSED" : "idle");
  }
}

void triggerAntennaShock() {
  if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
    if (gState.shockTimer <= 0.0f) gState.prevMoodBeforeShock = gState.mood;
    gState.shockTimer = 1.80f;
    xSemaphoreGive(gStateMutex);
  }
  benderOnAudioEvent("antenna_shock");
  Serial.println("[TOUCH] ⚡ Segurar -> Choque eletrico + Bravo!");
}

void cycleNextMood() {
  int nextM = 0;
  if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
    nextM = ((int)gState.mood + 1) % MOOD_COUNT;
    gState.mood = (BenderMood)nextM;
    gState.shockTimer = 0.0f;
    gState.autoMood = false;
    xSemaphoreGive(gStateMutex);
  }
  benderOnAudioEvent(MOOD_PRESETS[nextM].id);
  Serial.printf("[TOUCH] 🎭 Toque rapido -> %s (%d/%d)\n",
                MOOD_PRESETS[nextM].name, nextM, MOOD_COUNT - 1);
}

void pollTouchSensor(uint32_t nowMs) {
  bool enabled = true;
  bool useCap  = true;
  uint8_t mode = TOUCH_MODE_BOTH;
  uint8_t sens = 78;

  if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(5)) == pdTRUE) {
    enabled = gState.touchEnabled;
    useCap  = gState.touchCapacitive;
    mode    = gState.touchActionMode;
    sens    = gState.touchCapSens;
    xSemaphoreGive(gStateMutex);
  }

  if (!enabled) return;

  if (useCap) {
    // Sample capacitive antenna every 15 ms (~66 Hz) with median-of-3 spike rejection!
    if (nowMs - gCapLastSampleMs < 15) return;
    gCapLastSampleMs = nowMs;

    uint16_t a = touchRead(PIN_ANTENNA_TOUCH);
    uint16_t b = touchRead(PIN_ANTENNA_TOUCH);
    uint16_t c = touchRead(PIN_ANTENNA_TOUCH);
    uint16_t raw = (a > b) ? ((b > c) ? b : ((a > c) ? c : a))
                           : ((a > c) ? a : ((b > c) ? c : b));

    // Proportional hysteresis (~4% of baseline -> rock-solid on both low and ~1620 ESP-IDF 5.5 baselines!)
    float minDrop = max(5.0f, gCapBaseline * 0.04f);
    float pressTh = gCapBaseline * ((float)sens / 100.0f);
    if (pressTh > gCapBaseline - minDrop) pressTh = gCapBaseline - minDrop;
    if (pressTh < 4.0f) pressTh = 4.0f;
    float hyst  = max(3.5f, gCapBaseline * 0.04f);
    float relTh = pressTh + hyst;
    if (relTh > gCapBaseline - (minDrop * 0.45f)) relTh = gCapBaseline - (minDrop * 0.45f);

    if (!gCapPressed) {
      if ((float)raw < pressTh) {
        if (++gCapHitCount >= 2) {
          gCapPressed = true;
          gCapLongHandled = false;
          gCapPressMs = nowMs;
          gCapHitCount = 0;
          gCapRelCount = 0;
          if (mode == TOUCH_MODE_NEXT_ONLY) {
            gCapLongHandled = true;
            cycleNextMood();
          } else if (mode == TOUCH_MODE_SHOCK_ONLY) {
            gCapLongHandled = true;
            triggerAntennaShock();
          }
        }
      } else {
        gCapHitCount = 0;
        // Slow environmental drift tracking only when safely idle
        float driftLim = max(12.0f, gCapBaseline * 0.03f);
        if (raw > 5 && fabsf((float)raw - gCapBaseline) < driftLim) {
          gCapBaseline = gCapBaseline * 0.994f + (float)raw * 0.006f;
        }
      }
    } else {
      if ((float)raw >= relTh) {
        if (++gCapRelCount >= 2) {
          gCapPressed = false;
          gCapRelCount = 0;
          uint32_t held = nowMs - gCapPressMs;
          if (mode == TOUCH_MODE_BOTH && !gCapLongHandled && held >= 20 && held < TOUCH_LONG_PRESS_MS) {
            cycleNextMood();
          }
        }
      } else {
        gCapRelCount = 0;
        if (mode == TOUCH_MODE_BOTH && !gCapLongHandled && (nowMs - gCapPressMs) >= TOUCH_LONG_PRESS_MS) {
          gCapLongHandled = true;
          triggerAntennaShock();
        }
      }
    }

    if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(5)) == pdTRUE) {
      gState.touchCapRaw     = raw;
      gState.touchCapBase    = (uint16_t)(gCapBaseline + 0.5f);
      gState.touchPressedNow = gCapPressed;
      xSemaphoreGive(gStateMutex);
    }
    return;
  }

  // ---- DIGITAL TTP223 ISR MODE ----
  noInterrupts();
  bool     pressed    = gIsrPressed;
  bool     longDone   = gIsrLongHandled;
  uint32_t pressStart = gIsrPressMs;
  uint8_t  taps       = gIsrTapQueue;   gIsrTapQueue   = 0;
  uint8_t  presses    = gIsrPressQueue; gIsrPressQueue = 0;
  interrupts();

  if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(5)) == pdTRUE) {
    gState.touchPressedNow = pressed;
    xSemaphoreGive(gStateMutex);
  }

  if (mode == TOUCH_MODE_NEXT_ONLY) {
    if (presses > 0) cycleNextMood();
    return;
  }
  if (mode == TOUCH_MODE_SHOCK_ONLY) {
    if (presses > 0) triggerAntennaShock();
    return;
  }
  if (taps > 0) {
    cycleNextMood();
  }
  if (pressed && !longDone) {
    bool rawHigh = (digitalRead(PIN_ANTENNA_TOUCH) == HIGH);
    bool stillPressed = gIsrActiveLow ? !rawHigh : rawHigh;
    if (!stillPressed) {
      noInterrupts();
      gIsrPressed = false;
      interrupts();
      if ((nowMs - pressStart) < TOUCH_LONG_PRESS_MS) cycleNextMood();
    } else if ((nowMs - pressStart) >= TOUCH_LONG_PRESS_MS) {
      noInterrupts();
      gIsrLongHandled = true;
      interrupts();
      triggerAntennaShock();
    }
  }
}

// =========================================================================
// CORE 1 TASK: HIGH-FPS NATURAL EYE PHYSICS + EUREKA CHOREOGRAPHY
// =========================================================================
void updateEyePhysics(float dt, uint32_t nowMs) {
  BenderMood mood;
  bool autoGaze, blinkReq;
  float manX, manY;
  bool audPlaying;
  float audLvl;

  if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(5)) == pdTRUE) {
    if (gState.shockTimer > 0.0f) {
      gState.shockTimer -= dt;
      if (gState.shockTimer <= 1.45f && gState.shockTimer > 0.0f) {
        gState.mood = MOOD_ANGRY;
      } else if (gState.shockTimer <= 0.0f) {
        gState.shockTimer = 0.0f;
        gState.mood = gState.prevMoodBeforeShock;
      }
    }

    if (gState.autoMood && gState.shockTimer <= 0.0f && gState.mood != MOOD_EUREKA && nowMs >= gState.nextAutoMoodMs) {
      static const BenderMood showMoods[] = {
        MOOD_NORMAL, MOOD_SUSPICIOUS, MOOD_HAPPY, MOOD_COOL, MOOD_LOVE,
        MOOD_FIRE, MOOD_DRUNK, MOOD_ANGRY, MOOD_MONEY, MOOD_WINK,
        MOOD_DIZZY, MOOD_MATRIX, MOOD_EQUALIZER, MOOD_NORMAL
      };
      static uint8_t idx = 0;
      idx = (idx + 1) % (sizeof(showMoods) / sizeof(showMoods[0]));
      gState.mood = showMoods[idx];
      gState.nextAutoMoodMs = nowMs + 8500 + (esp_random() % 6500);
    }

    mood       = gState.mood;
    autoGaze   = gState.autoGaze;
    blinkReq   = gState.blinkRequested;
    manX       = gState.manualGazeX;
    manY       = gState.manualGazeY;
    audPlaying = gState.audioPlaying;
    audLvl     = gState.audioLiveLevel;
    gState.blinkRequested = false;
    xSemaphoreGive(gStateMutex);
  } else {
    return;
  }

  // Track mood change & synchronized Eureka show clock
  static float eurekaTime = 0.0f;
  static BenderMood prevRenderMood = MOOD_NORMAL;
  if (mood != gState.lastPhysicsMood) {
    gState.lastPhysicsMood = mood;
    gState.moodElapsed = 0.0f;
    gState.microExpr = 0;
    gState.microExprTimer = 0.0f;
    if (mood == MOOD_EUREKA) eurekaTime = 0.0f;
  }

  // ---- CHOREOGRAPHED 22s SHOW: "AH! AGORA EU ENTENDI!" (dPtTxMZTD5o) ----
  BenderMood effMood = mood;
  bool overrideGaze = false;
  float ovX = 0.0f, ovY = 0.0f;
  float flashTarget = 0.0f;

  if (mood == MOOD_EUREKA) {
    eurekaTime += dt;
    if (eurekaTime < 2.2f) {
      // 00:00-00:02 "AAAH! Agora eu entendi!" -> Eyes pop wide open + golden lightbulb flash!
      effMood = MOOD_SHOCKED;
      overrideGaze = true; ovX = 0.0f; ovY = -0.18f;
      flashTarget = (eurekaTime < 0.7f) ? (1.0f - eurekaTime / 0.7f) : 0.0f;
    } else if (eurekaTime < 4.2f) {
      // 00:02-00:04 "Agora eu saquei!" -> Excited laughing happy arches!
      effMood = MOOD_HAPPY;
      overrideGaze = true; ovX = 0.0f; ovY = 0.0f;
    } else if (eurekaTime < 7.0f) {
      // 00:04-00:07 "Agora todas as pecas se encaixaram!" -> Fast puzzle-solving eye glances!
      effMood = MOOD_NORMAL;
      overrideGaze = true;
      if (eurekaTime < 5.0f)      { ovX = -0.78f; ovY = -0.25f; }
      else if (eurekaTime < 5.9f) { ovX =  0.78f; ovY = -0.20f; }
      else                        { ovX =  0.00f; ovY = -0.45f; }
    } else if (eurekaTime < 9.2f) {
      // 00:07-00:09 "Eu estou entendendo tudo agora!" -> Deal With It sunglasses slide down!
      effMood = MOOD_COOL;
      overrideGaze = true; ovX = 0.0f; ovY = 0.0f;
    } else if (eurekaTime < 11.4f) {
      // 00:09-00:11 "Eu vou ficar de olhos abertos!" -> Wide open alert scan left <-> right!
      effMood = MOOD_SHOCKED;
      overrideGaze = true;
      ovX = sinf((eurekaTime - 9.2f) * 5.2f) * 0.85f;
      ovY = 0.0f;
    } else if (eurekaTime < 13.6f) {
      // 00:11-00:13.6 "Outro caso encerrado..." -> Detective suspicious squint!
      effMood = MOOD_SUSPICIOUS;
      overrideGaze = true; ovX = -0.45f; ovY = 0.08f;
    } else if (eurekaTime < 15.1f) {
      // 00:13.6-00:15.1 "...meu caro Watson!" -> Cheeky detective wink!
      effMood = MOOD_WINK;
      overrideGaze = true; ovX = 0.35f; ovY = -0.10f;
    } else if (eurekaTime < 17.1f) {
      // 00:15.1-00:17.1 "Eu estava cego..." -> Eyes shut completely!
      effMood = MOOD_SLEEP;
      overrideGaze = true; ovX = 0.0f; ovY = 0.25f;
    } else if (eurekaTime < 19.3f) {
      // 00:17.1-00:19.3 "...mas agora eu estou enxergando!" -> SNAP WIDE OPEN + bright flash!
      effMood = MOOD_SHOCKED;
      overrideGaze = true; ovX = 0.0f; ovY = -0.12f;
      float ft = eurekaTime - 17.1f;
      flashTarget = (ft < 0.85f) ? (1.0f - ft / 0.85f) : 0.0f;
    } else if (eurekaTime < 22.4f) {
      // 00:19.3-00:22.4 "Agora tudo vai mudar!" -> Epic fire in his eyes!
      effMood = MOOD_FIRE;
      overrideGaze = true; ovX = 0.0f; ovY = 0.0f;
    } else {
      // Finished! Return smoothly to Normal
      effMood = MOOD_NORMAL;
      if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(5)) == pdTRUE) {
        if (gState.mood == MOOD_EUREKA) gState.mood = MOOD_NORMAL;
        xSemaphoreGive(gStateMutex);
      }
    }
  }

  // Update effective render mood & reset moodElapsed when sub-mood changes (so Deal With It drops smoothly!)
  if (effMood != prevRenderMood) {
    prevRenderMood = effMood;
    gState.moodElapsed = 0.0f;
  } else {
    gState.moodElapsed += dt;
  }
  gState.eurekaFlash = lerpf(gState.eurekaFlash, flashTarget, clampf(dt * 18.0f, 0.0f, 1.0f));

  // ---- 1. SPONTANEOUS PERSONALITY MICRO-EXPRESSIONS (when idle in Normal mode!) ----
  if (mood == MOOD_NORMAL && autoGaze && gState.shockTimer <= 0.0f) {
    if (gState.microExpr == 0 && !audPlaying && nowMs >= gState.nextMicroExprMs) {
      gState.microExpr = 1 + (esp_random() % 4); // 1=EyeRoll, 2=QuickSquint, 3=NearFocus, 4=QuickWink
      gState.microExprTimer = (gState.microExpr == 4) ? 0.58f : ((gState.microExpr == 1) ? 1.15f : 1.55f);
      gState.nextMicroExprMs = nowMs + 7500 + (esp_random() % 7500);
    } else if (gState.microExpr > 0) {
      gState.microExprTimer -= dt;
      if (gState.microExprTimer <= 0.0f) {
        gState.microExpr = 0;
        gState.microExprTimer = 0.0f;
      }
    }
  } else {
    gState.microExpr = 0;
    gState.microExprTimer = 0.0f;
  }

  // Brief cheeky wink micro-expression overrides renderMood briefly!
  if (gState.microExpr == 4) {
    effMood = MOOD_WINK;
  }

  if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(5)) == pdTRUE) {
    gState.renderMood = effMood;
    xSemaphoreGive(gStateMutex);
  }

  const MoodPreset& preset = MOOD_PRESETS[effMood];

  // ---- 2. GAZE TARGET + GAZE-COUPLED BLINK (humans/cartoons blink on big gaze shifts!) ----
  bool canBlink = (effMood != MOOD_SLEEP && effMood != MOOD_HYPNO && effMood != MOOD_EQUALIZER &&
                   effMood != MOOD_MATRIX && effMood != MOOD_LOADING && effMood != MOOD_GLITCH &&
                   effMood != MOOD_HAPPY && effMood != MOOD_WINK);

  if (overrideGaze) {
    gState.targetX = ovX;
    gState.targetY = ovY;
  } else if (gState.microExpr == 1) {
    // Eye Roll! Sweep smoothly along top arc (-0.7 -> 0 -> +0.7)
    float u = 1.0f - clampf(gState.microExprTimer / 1.15f, 0.0f, 1.0f);
    gState.targetX = (u - 0.5f) * 1.45f;
    gState.targetY = -0.68f - sinf(u * 3.14159f) * 0.25f;
  } else if (gState.microExpr == 2) {
    // Quick suspicious side-glance
    gState.targetX = 0.65f;
    gState.targetY = 0.08f;
  } else if (gState.microExpr == 3) {
    // Focus close on the viewer right in front!
    gState.targetX = 0.0f;
    gState.targetY = 0.05f;
  } else if (autoGaze) {
    if (nowMs >= gState.nextSaccadeMs) {
      float newX, newY;
      uint32_t r = esp_random() % 100;
      if (r < 30) {
        newX = 0.0f; newY = 0.0f;
      } else {
        newX = ((float)(esp_random() % 200) / 100.0f - 1.0f) * 0.85f;
        newY = ((float)(esp_random() % 200) / 100.0f - 1.0f) * 0.50f;
      }
      // Natural gaze-coupled blink on large horizontal jump!
      if (canBlink && gState.blinkPhase == 0 && fabsf(newX - gState.gazeX) > 0.72f && (esp_random() % 100) < 65) {
        gState.blinkPhase = 1;
        gState.doubleBlinkPending = false;
      }
      gState.targetX = newX;
      gState.targetY = newY;
      gState.nextSaccadeMs = nowMs + 900 + (esp_random() % 2400);
    }
  } else {
    gState.targetX = manX;
    gState.targetY = manY;
  }

  // Spring-damped saccade physics
  const float stiffness = 148.0f;
  const float damping   = 18.8f;
  gState.velX += ((gState.targetX - gState.gazeX) * stiffness - gState.velX * damping) * dt;
  gState.velY += ((gState.targetY - gState.gazeY) * stiffness - gState.velY * damping) * dt;
  gState.gazeX = clampf(gState.gazeX + gState.velX * dt, -1.15f, 1.15f);
  gState.gazeY = clampf(gState.gazeY + gState.velY * dt, -1.0f,  1.0f);

  // ---- 3. SPEECH-REACTIVE ENVELOPE + DYNAMIC CONVERGENCE + PUPIL BREATHING ----
  float rawSpeech = audPlaying ? clampf(audLvl, 0.0f, 1.0f) : 0.0f;
  float spRate = (rawSpeech > gState.speechEnv) ? 20.0f : 8.5f;
  gState.speechEnv = lerpf(gState.speechEnv, rawSpeech, clampf(dt * spRate, 0.0f, 1.0f));

  float convTarget = (gState.microExpr == 3) ? 10.5f : (audPlaying ? (2.5f + gState.speechEnv * 3.0f) : 0.0f);
  gState.focusConv = lerpf(gState.focusConv, convTarget, clampf(dt * 8.0f, 0.0f, 1.0f));

  float tSec = nowMs * 0.001f;
  float pupilBreath = sinf(tSec * 1.15f) * 1.6f + sinf(tSec * 2.65f) * 0.7f;
  float speechPupil = gState.speechEnv * 3.8f;
  float focusPupil  = (gState.microExpr == 3) ? -5.0f : 0.0f;

  // ---- 4. EYELID GAZE TRACKING + SPEECH MICRO-EXPRESSIONS ----
  bool organicLids = (effMood != MOOD_SLEEP && effMood != MOOD_HYPNO && effMood != MOOD_EQUALIZER &&
                      effMood != MOOD_MATRIX && effMood != MOOD_LOADING && effMood != MOOD_GLITCH);
  float gazeTopOff = organicLids ? (gState.gazeY * 0.14f) : 0.0f;
  float gazeBotOff = organicLids ? (-gState.gazeY * 0.06f) : 0.0f;
  float spTopOff   = organicLids ? (-gState.speechEnv * 0.065f) : 0.0f;
  float spBotOff   = organicLids ? (gState.speechEnv * 0.035f) : 0.0f;

  float tTopL = preset.topL + gazeTopOff + spTopOff;
  float tTopR = preset.topR + gazeTopOff + spTopOff;
  float tBotL = preset.botL + gazeBotOff + spBotOff;
  float tBotR = preset.botR + gazeBotOff + spBotOff;
  float tTiltL = preset.tiltL;
  float tTiltR = preset.tiltR;

  if (gState.microExpr == 2) {
    // Quick suspicious squint micro-expression
    tTopL = 0.43f; tTopR = 0.36f; tBotL = 0.28f; tBotR = 0.26f; tTiltL = 0.06f; tTiltR = -0.03f;
  } else if (gState.microExpr == 1) {
    // Eye roll bored upper lid
    tTopL = 0.22f; tTopR = 0.22f;
  }

  tTopL = clampf(tTopL, 0.0f, 0.58f);
  tTopR = clampf(tTopR, 0.0f, 0.58f);
  tBotL = clampf(tBotL, 0.0f, 0.50f);
  tBotR = clampf(tBotR, 0.0f, 0.50f);

  float k = clampf(dt * 12.5f, 0.0f, 1.0f);
  gState.topL  = lerpf(gState.topL,  tTopL,  k);
  gState.topR  = lerpf(gState.topR,  tTopR,  k);
  gState.botL  = lerpf(gState.botL,  tBotL,  k);
  gState.botR  = lerpf(gState.botR,  tBotR,  k);
  gState.tiltL = lerpf(gState.tiltL, tTiltL, k);
  gState.tiltR = lerpf(gState.tiltR, tTiltR, k);
  gState.pupil = lerpf(gState.pupil, clampf(preset.pupilSize + pupilBreath + speechPupil + focusPupil, 14.0f, 60.0f), k);
  gState.colR  = lerpf(gState.colR,  (float)preset.r, k);
  gState.colG  = lerpf(gState.colG,  (float)preset.g, k);
  gState.colB  = lerpf(gState.colB,  (float)preset.b, k);

  // ---- 5. ASYMMETRIC NATURAL BLINK + OCCASIONAL DOUBLE-BLINK ----
  if (blinkReq && canBlink && gState.blinkPhase == 0) {
    gState.blinkPhase = 1;
    gState.doubleBlinkPending = false;
  } else if (gState.doubleBlinkAtMs > 0 && nowMs >= gState.doubleBlinkAtMs && canBlink) {
    gState.doubleBlinkAtMs = 0;
    gState.blinkPhase = 1;
  } else if (gState.blinkPhase == 0 && canBlink && nowMs >= gState.nextBlinkMs) {
    gState.blinkPhase = 1;
    gState.doubleBlinkPending = ((esp_random() % 100) < 22);
    gState.nextBlinkMs = nowMs + 2200 + (esp_random() % 3800);
  }

  if (gState.blinkPhase == 1) {
    gState.blink += dt * 18.0f;
    if (gState.blink >= 1.0f) { gState.blink = 1.0f; gState.blinkPhase = 2; }
  } else if (gState.blinkPhase == 2) {
    gState.blink -= dt * 7.8f;
    if (gState.blink <= 0.0f) {
      gState.blink = 0.0f;
      gState.blinkPhase = 0;
      if (gState.doubleBlinkPending) {
        gState.doubleBlinkPending = false;
        gState.doubleBlinkAtMs = nowMs + 115;
      }
    }
  } else if (!canBlink) {
    gState.blink = lerpf(gState.blink, 0.0f, k);
  }
}

void renderTask(void* pvParameters) {
  (void)pvParameters;
  uint32_t lastUs = micros();
  uint32_t fpsWindowStart = millis();
  uint32_t fpsFrames = 0;

  for (;;) {
    uint32_t frameStartMs = millis();
    uint32_t nowUs = micros();
    float dt = (nowUs - lastUs) * 1e-6f;
    lastUs = nowUs;
    if (dt > 0.06f) dt = 0.06f;
    if (dt < 0.001f) dt = 0.001f;

    updateEyePhysics(dt, frameStartMs);
    renderer.renderBothEyes(dt, frameStartMs);

    fpsFrames++;
    uint32_t nowMs = millis();
    if (nowMs - fpsWindowStart >= 1000) {
      float fps = fpsFrames * 1000.0f / (float)(nowMs - fpsWindowStart);
      if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(5)) == pdTRUE) {
        gState.currentFps = fps;
        gState.frameCount += fpsFrames;
        xSemaphoreGive(gStateMutex);
      }
      fpsFrames = 0;
      fpsWindowStart = nowMs;
    }

    // Pace cleanly to <= 60 FPS (16 ms) when dirty-strip skipping finishes early
    uint32_t elapsed = millis() - frameStartMs;
    if (elapsed < 16) {
      vTaskDelay(pdMS_TO_TICKS(16 - elapsed));
    } else {
      vTaskDelay(1);
    }
  }
}

// =========================================================================
// WEB SERVER API HANDLERS (CORE 0)
// =========================================================================
String buildStatusJson() {
  BenderState s;
  if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(15)) == pdTRUE) {
    s = gState;
    xSemaphoreGive(gStateMutex);
  }
  String j;
  j.reserve(460);
  j += "{\"mood\":";       j += (int)s.mood;
  j += ",\"moodName\":\""; j += MOOD_PRESETS[s.mood].name;
  j += "\",\"autoGaze\":"; j += s.autoGaze ? 1 : 0;
  j += ",\"autoMood\":";   j += s.autoMood ? 1 : 0;
  j += ",\"bpm\":";        j += s.eqBpm;
  j += ",\"rotL\":";       j += s.rotLeft;
  j += ",\"rotR\":";       j += s.rotRight;
  j += ",\"inv\":";        j += s.invertColors ? 1 : 0;
  j += ",\"swap\":";       j += s.swapEyes ? 1 : 0;
  j += ",\"fast\":";       j += s.fastSpi ? 1 : 0;
  j += ",\"touchEn\":";    j += s.touchEnabled ? 1 : 0;
  j += ",\"touchCap\":";   j += s.touchCapacitive ? 1 : 0;
  j += ",\"touchLow\":";   j += s.touchActiveLow ? 1 : 0;
  j += ",\"touchMode\":";  j += (int)s.touchActionMode;
  j += ",\"touchSens\":";  j += (int)s.touchCapSens;
  j += ",\"touchNow\":";   j += s.touchPressedNow ? 1 : 0;
  j += ",\"capRaw\":";     j += s.touchCapRaw;
  j += ",\"capBase\":";    j += s.touchCapBase;
  j += ",\"audEn\":";      j += s.audioEnabled ? 1 : 0;
  j += ",\"talk\":";       j += s.autoTalk ? 1 : 0;
  j += ",\"vol\":";        j += (int)s.audioVolume;
  j += ",\"i2sOk\":";      j += s.i2sReady ? 1 : 0;
  j += ",\"sdOk\":";       j += s.sdReady ? 1 : 0;
  j += ",\"sdMb\":";       j += (unsigned long)s.sdSizeMB;
  j += ",\"wavCnt\":";     j += s.sdWavCount;
  j += ",\"fps\":";        j += String(s.currentFps, 1);
  j += ",\"heap\":";       j += (ESP.getFreeHeap() / 1024);
  j += ",\"staIp\":\"";    j += gStaIp;
  j += "\"}";
  return j;
}

void setupWebServer() {
  server.on("/", HTTP_GET, []() {
    server.send_P(200, "text/html; charset=utf-8", WEB_UI_HTML);
  });

  server.on("/api/status", HTTP_GET, []() {
    server.send(200, "application/json", buildStatusJson());
  });

  server.on("/api/mood", HTTP_GET, []() {
    if (server.hasArg("m")) {
      int m = server.arg("m").toInt();
      if (m >= 0 && m < MOOD_COUNT) {
        if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(15)) == pdTRUE) {
          gState.mood = (BenderMood)m;
          gState.lastPhysicsMood = MOOD_COUNT; // Force restart of timed moods (Eureka / Cool)
          gState.shockTimer = 0.0f;
          gState.autoMood = false;
          xSemaphoreGive(gStateMutex);
        }
        benderOnAudioEvent(MOOD_PRESETS[m].id);
        Serial.printf("[WEB] Mood -> %s (%d)\n", MOOD_PRESETS[m].name, m);
      }
    }
    server.send(200, "application/json", "{\"ok\":1}");
  });

  server.on("/api/blink", HTTP_GET, []() {
    if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(15)) == pdTRUE) {
      gState.blinkRequested = true;
      xSemaphoreGive(gStateMutex);
    }
    server.send(200, "application/json", "{\"ok\":1}");
  });

  server.on("/api/shock", HTTP_GET, []() {
    triggerAntennaShock();
    server.send(200, "application/json", "{\"ok\":1}");
  });

  server.on("/api/automood", HTTP_GET, []() {
    if (server.hasArg("en")) {
      bool en = server.arg("en").toInt() != 0;
      if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(15)) == pdTRUE) {
        gState.autoMood = en;
        gState.nextAutoMoodMs = millis() + 4000;
        xSemaphoreGive(gStateMutex);
      }
    }
    server.send(200, "application/json", "{\"ok\":1}");
  });

  server.on("/api/gaze", HTTP_GET, []() {
    if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(15)) == pdTRUE) {
      if (server.hasArg("auto")) gState.autoGaze = (server.arg("auto").toInt() != 0);
      if (server.hasArg("x"))    gState.manualGazeX = clampf(server.arg("x").toFloat(), -1.0f, 1.0f);
      if (server.hasArg("y"))    gState.manualGazeY = clampf(server.arg("y").toFloat(), -1.0f, 1.0f);
      xSemaphoreGive(gStateMutex);
    }
    server.send(200, "application/json", "{\"ok\":1}");
  });

  server.on("/api/eq", HTTP_GET, []() {
    if (server.hasArg("bpm")) {
      uint16_t bpm = (uint16_t)clampf(server.arg("bpm").toInt(), 70, 180);
      if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(15)) == pdTRUE) {
        gState.eqBpm = bpm;
        xSemaphoreGive(gStateMutex);
      }
      prefs.begin("bender", false);
      prefs.putUShort("bpm", bpm);
      prefs.end();
    }
    server.send(200, "application/json", "{\"ok\":1}");
  });

  server.on("/api/display", HTTP_GET, []() {
    if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(15)) == pdTRUE) {
      if (server.hasArg("rotL")) gState.rotLeft = server.arg("rotL").toInt() & 3;
      if (server.hasArg("rotR")) gState.rotRight = server.arg("rotR").toInt() & 3;
      if (server.hasArg("inv"))  gState.invertColors = server.arg("inv").toInt() != 0;
      if (server.hasArg("swap")) gState.swapEyes = server.arg("swap").toInt() != 0;
      if (server.hasArg("fast")) gState.fastSpi = server.arg("fast").toInt() != 0;
      gState.displayConfigDirty = true;
      xSemaphoreGive(gStateMutex);
    }
    saveDisplaySettings();
    server.send(200, "application/json", "{\"ok\":1}");
  });

  server.on("/api/touch", HTTP_GET, []() {
    bool reinit = false;
    bool calReq = false;
    if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(15)) == pdTRUE) {
      if (server.hasArg("en"))   gState.touchEnabled = server.arg("en").toInt() != 0;
      if (server.hasArg("cap"))  { gState.touchCapacitive = server.arg("cap").toInt() != 0; reinit = true; }
      if (server.hasArg("low"))  { gState.touchActiveLow = server.arg("low").toInt() != 0; reinit = true; }
      if (server.hasArg("sens")) gState.touchCapSens = (uint8_t)clampf(server.arg("sens").toInt(), 55, 92);
      if (server.hasArg("cal"))  calReq = true;
      if (server.hasArg("mode")) {
        int md = server.arg("mode").toInt();
        if (md >= 0 && md <= TOUCH_MODE_SHOCK_ONLY) gState.touchActionMode = (uint8_t)md;
      }
      xSemaphoreGive(gStateMutex);
    }
    if (reinit) setupTouchSensor();
    else if (calReq && gState.touchCapacitive) calibrateCapacitiveBaseline();
    saveTouchSettings();
    server.send(200, "application/json", "{\"ok\":1}");
  });

  server.on("/api/audio", HTTP_GET, []() {
    bool changed = false;
    if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(15)) == pdTRUE) {
      if (server.hasArg("en"))   { gState.audioEnabled = server.arg("en").toInt() != 0; changed = true; }
      if (server.hasArg("talk")) { gState.autoTalk     = server.arg("talk").toInt() != 0; changed = true; }
      if (server.hasArg("vol"))  { gState.audioVolume  = (uint8_t)clampf(server.arg("vol").toInt(), 0, 100); changed = true; }
      xSemaphoreGive(gStateMutex);
    }
    if (changed) saveAudioSettings();
    if (server.hasArg("stop"))   audioSys.stop();
    if (server.hasArg("test"))   audioSys.playEvent("test");
    if (server.hasArg("rand"))   audioSys.playRandom();
    if (server.hasArg("rescan")) audioSys.mountSD();
    if (server.hasArg("diag"))   audioSys.requestDiagnostic();
    if (server.hasArg("play"))   audioSys.playFile(server.arg("play").c_str());
    server.send(200, "application/json", "{\"ok\":1}");
  });

  server.on("/api/wavs", HTTP_GET, []() {
    bool detail = server.hasArg("detail") && server.arg("detail").toInt() != 0;
    server.send(200, "application/json", audioSys.getWavListJson(detail));
  });

  // Wi-Fi SD Card WAV Upload (streaming directly to /bender/ on MicroSD!)
  static bool     gUpOk    = false;
  static String   gUpPath  = "";
  static String   gUpErr   = "";
  static uint32_t gUpBytes = 0;

  server.on("/api/sd/upload", HTTP_POST,
    []() {
      if (gUpOk) {
        String resp = "{\"ok\":1,\"path\":\"" + gUpPath + "\",\"bytes\":" + String((unsigned long)gUpBytes) + "}";
        server.send(200, "application/json", resp);
        if (server.hasArg("play") && server.arg("play").toInt() != 0 && gUpPath.length() > 0) {
          audioSys.playFile(gUpPath.c_str());
        }
      } else {
        String err = gUpErr.length() > 0 ? gUpErr : String("Falha no upload para o SD");
        err.replace("\"", "'");
        server.send(400, "application/json", "{\"ok\":0,\"err\":\"" + err + "\"}");
      }
    },
    []() {
      HTTPUpload& up = server.upload();
      if (up.status == UPLOAD_FILE_START) {
        gUpOk = false; gUpPath = ""; gUpErr = ""; gUpBytes = 0;
        String mode = server.hasArg("mode") ? server.arg("mode") : String("custom");
        gUpOk = audioSys.uploadBegin(mode.c_str(), up.filename.c_str(), gUpPath, gUpErr);
      } else if (up.status == UPLOAD_FILE_WRITE) {
        if (gUpOk) {
          gUpOk = audioSys.uploadWrite(up.buf, up.currentSize, gUpErr);
        }
      } else if (up.status == UPLOAD_FILE_END) {
        gUpOk = audioSys.uploadEnd(gUpOk, gUpPath, gUpBytes, gUpErr);
      } else if (up.status == UPLOAD_FILE_ABORTED) {
        String tmpP, tmpE; uint32_t tmpB = 0;
        audioSys.uploadEnd(false, tmpP, tmpB, tmpE);
        gUpOk = false;
        gUpErr = "Upload interrompido";
      }
    }
  );

  // Wi-Fi SD Card WAV Delete
  server.on("/api/sd/delete", HTTP_ANY, []() {
    if (!server.hasArg("f")) {
      server.send(400, "application/json", "{\"ok\":0,\"err\":\"Arquivo nao informado\"}");
      return;
    }
    bool ok = audioSys.deleteWavFile(server.arg("f").c_str());
    server.send(ok ? 200 : 400, "application/json", ok ? "{\"ok\":1}" : "{\"ok\":0,\"err\":\"Nao foi possivel apagar\"}");
  });

  // Wi-Fi OTA Firmware Update (.bin) — update ESP32 even with Bender's head sealed!
  static bool   gOtaOk  = false;
  static String gOtaErr = "";

  server.on("/api/ota", HTTP_POST,
    []() {
      if (gOtaOk) {
        server.send(200, "application/json", "{\"ok\":1}");
        delay(500);
        ESP.restart();
      } else {
        String err = gOtaErr.length() > 0 ? gOtaErr : String("Falha na gravacao OTA");
        err.replace("\"", "'");
        server.send(400, "application/json", "{\"ok\":0,\"err\":\"" + err + "\"}");
      }
    },
    []() {
      HTTPUpload& up = server.upload();
      if (up.status == UPLOAD_FILE_START) {
        gOtaOk = false; gOtaErr = "";
        audioSys.stop();
        Serial.printf("[OTA] Starting update: %s\n", up.filename.c_str());
        if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
          gOtaErr = Update.errorString();
        } else {
          gOtaOk = true;
        }
      } else if (up.status == UPLOAD_FILE_WRITE) {
        if (gOtaOk && Update.write(up.buf, up.currentSize) != up.currentSize) {
          gOtaOk = false;
          gOtaErr = Update.errorString();
        }
      } else if (up.status == UPLOAD_FILE_END) {
        if (gOtaOk) {
          if (Update.end(true)) {
            Serial.printf("[OTA] Update OK (%u bytes)! Rebooting...\n", up.totalSize);
          } else {
            gOtaOk = false;
            gOtaErr = Update.errorString();
          }
        }
      } else if (up.status == UPLOAD_FILE_ABORTED) {
        Update.abort();
        gOtaOk = false;
        gOtaErr = "OTA cancelado";
      }
    }
  );

  server.on("/api/wifi", HTTP_GET, []() {
    if (server.hasArg("ssid")) {
      prefs.begin("bender", false);
      prefs.putString("ssid", server.arg("ssid"));
      prefs.putString("pass", server.arg("pass"));
      prefs.end();
      server.send(200, "application/json", "{\"ok\":1}");
      delay(400);
      ESP.restart();
      return;
    }
    server.send(400, "application/json", "{\"ok\":0}");
  });

  server.onNotFound([]() {
    server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString(), true);
    server.send(302, "text/plain", "");
  });

  server.begin();
}

void setupWiFi() {
  prefs.begin("bender", true);
  String savedSsid = prefs.getString("ssid", "");
  String savedPass = prefs.getString("pass", "");
  prefs.end();

  WiFi.mode(savedSsid.length() > 0 ? WIFI_AP_STA : WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  WiFi.setTxPower(WIFI_POWER_15dBm); // Reduces RF/power-rail buzz into MAX98357A while keeping full room range!
  gApActive = true;

  IPAddress apIp = WiFi.softAPIP();
  dnsServer.start(53, "*", apIp);
  Serial.printf("[WIFI] AP active: SSID='%s' PASS='%s' IP=%s\n",
                AP_SSID, AP_PASS, apIp.toString().c_str());

  if (savedSsid.length() > 0) {
    Serial.printf("[WIFI] Connecting to '%s'...\n", savedSsid.c_str());
    WiFi.begin(savedSsid.c_str(), savedPass.c_str());
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 6000) delay(200);
    if (WiFi.status() == WL_CONNECTED) {
      gStaIp = WiFi.localIP().toString();
      Serial.printf("[WIFI] Home IP: http://%s\n", gStaIp.c_str());
    }
  }

  if (MDNS.begin(MDNS_HOSTNAME)) {
    MDNS.addService("http", "tcp", 80);
    Serial.printf("[WIFI] mDNS ready: http://%s.local\n", MDNS_HOSTNAME);
  }
}

void handleSerialCommands() {
  if (!Serial.available()) return;
  String cmd = Serial.readStringUntil('\n');
  cmd.trim();
  if (cmd.length() == 0) return;

  if (cmd == "b") {
    if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(10)) == pdTRUE) { gState.blinkRequested = true; xSemaphoreGive(gStateMutex); }
  } else if (cmd == "n") {
    cycleNextMood();
  } else if (cmd == "s") {
    triggerAntennaShock();
  } else if (cmd == "i") {
    Serial.println(buildStatusJson());
  } else if (cmd == "c") {
    if (gState.touchCapacitive) calibrateCapacitiveBaseline();
    else Serial.println("[TOUCH] Modo TTP223 digital ativo (calibracao e apenas para modo capacitivo)");
  } else if (cmd == "t") {
    Serial.printf("[TOUCH] mode=%s | raw=%u | base=%u | sens=%u%% | pressed=%d\n",
                  gState.touchCapacitive ? "CAPACITIVO" : "TTP223",
                  gState.touchCapRaw, gState.touchCapBase, gState.touchCapSens,
                  gState.touchPressedNow ? 1 : 0);
  } else if (cmd == "a") {
    audioSys.playEvent("test");
  } else if (cmd == "r") {
    audioSys.playRandom();
  } else if (cmd == "d") {
    audioSys.requestDiagnostic();
  } else if (cmd == "sd") {
    audioSys.mountSD();
    Serial.printf("[SD] WAVs: %s\n", audioSys.getWavListJson().c_str());
  } else if (cmd.startsWith("p ")) {
    String path = cmd.substring(2);
    path.trim();
    audioSys.playFile(path.c_str());
  } else if (cmd.startsWith("v")) {
    uint8_t v = (uint8_t)clampf(cmd.substring(1).toInt(), 0, 100);
    gState.audioVolume = v;
    saveAudioSettings();
    Serial.printf("[AUDIO] Volume = %u%%\n", v);
  } else if (cmd == "FAST") {
    Serial.println("FAST_OK");
    Serial.flush();
    delay(30);
    Serial.updateBaudRate(921600);
  } else if (cmd == "SLOW") {
    Serial.println("SLOW_OK");
    Serial.flush();
    delay(30);
    Serial.updateBaudRate(115200);
  } else if (cmd.startsWith("UP ")) {
    // Fast USB Serial binary SD upload: "UP /bender/file.wav <bytes>"
    int sp = cmd.lastIndexOf(' ');
    if (sp > 3) {
      String dest = cmd.substring(3, sp); dest.trim();
      uint32_t total = (uint32_t)cmd.substring(sp + 1).toInt();
      String err;
      if (total < 44 || total > 6UL * 1024UL * 1024UL || !audioSys.uploadBeginExact(dest.c_str(), err)) {
        Serial.printf("ERR %s\n", err.length() ? err.c_str() : "invalid");
        return;
      }
      Serial.println("OK");
      Serial.flush();
      uint8_t buf[2048];
      uint32_t rem = total;
      bool ok = true;
      while (rem > 0 && ok) {
        uint32_t want = rem > sizeof(buf) ? sizeof(buf) : rem;
        uint32_t got = 0;
        uint32_t t0 = millis();
        while (got < want) {
          int av = Serial.available();
          if (av > 0) {
            int n = Serial.readBytes(buf + got, min((uint32_t)av, want - got));
            got += n;
            t0 = millis();
          } else {
            if (millis() - t0 > 5000) { ok = false; err = "serial timeout"; break; }
            delay(1);
          }
        }
        if (ok) {
          ok = audioSys.uploadWrite(buf, want, err);
          rem -= want;
          Serial.write(ok ? 'K' : 'E');
          Serial.flush();
        }
      }
      String savedP; uint32_t savedB = 0;
      ok = audioSys.uploadEnd(ok, savedP, savedB, err);
      if (ok) Serial.printf("DONE %s %lu\n", savedP.c_str(), (unsigned long)savedB);
      else    Serial.printf("FAIL %s\n", err.c_str());
    }
  } else if (cmd.startsWith("DEL ")) {
    String path = cmd.substring(4); path.trim();
    bool ok = audioSys.deleteWavFile(path.c_str());
    Serial.println(ok ? "DEL_OK" : "DEL_FAIL");
  } else if (cmd.startsWith("m")) {
    int m = cmd.substring(1).toInt();
    if (m >= 0 && m < MOOD_COUNT) {
      if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        gState.mood = (BenderMood)m;
        gState.lastPhysicsMood = MOOD_COUNT;
        gState.shockTimer = 0.0f;
        xSemaphoreGive(gStateMutex);
      }
      benderOnAudioEvent(MOOD_PRESETS[m].id);
      Serial.printf("[SERIAL] Mood -> %s (%d)\n", MOOD_PRESETS[m].name, m);
    }
  }
}

void setup() {
  Serial.setRxBufferSize(4096);
  Serial.begin(115200);
  delay(200);
  Serial.println("\n=============================================");
  Serial.println("  BENDER EYES v3.0 VIVO + 20 MODOS + SD/OTA");
  Serial.println("=============================================");

  gStateMutex = xSemaphoreCreateMutex();
  loadSettings();
  setupTouchSensor();

  if (!renderer.begin()) {
    Serial.println("[FATAL] Display renderer init failed!");
  } else {
    Serial.printf("[EYE] Turbo GC9A01 ready (SCLK=%d MOSI=%d DC=%d RST=%d CS_L=%d CS_R=%d @ %d MHz)\n",
                  PIN_TFT_SCLK, PIN_TFT_MOSI, PIN_TFT_DC, PIN_TFT_RST,
                  PIN_TFT_CS_LEFT, PIN_TFT_CS_RIGHT,
                  (gState.fastSpi ? TFT_SPI_FAST_HZ : TFT_SPI_SAFE_HZ) / 1000000);
  }

  audioSys.begin();
  setupWiFi();
  setupWebServer();

  xTaskCreatePinnedToCore(renderTask, "BenderRender", 8192, nullptr, 2, nullptr, 1);

  benderOnAudioEvent("boot");
  Serial.printf("[SYS] Ready! Free Heap: %u KB\n", ESP.getFreeHeap() / 1024);
  Serial.println("[SYS] Serial cmds: m0..m10, n, b, s, i, t (touch), c (cal), a (test audio), d (diag SD+I2S), sd, v0..100");
}

void loop() {
  uint32_t nowMs = millis();
  if (gApActive) dnsServer.processNextRequest();
  server.handleClient();
  audioSys.checkUploadWatchdog();
  pollTouchSensor(nowMs);
  handleSerialCommands();

  // Optional "Bender Tagarela" (Auto-Talk): plays a random SD phrase every 20..38s when idle!
  static uint32_t nextAutoTalkMs = 22000;
  if (gState.autoTalk && gState.audioEnabled && !gState.audioPlaying && !audioSys.isUploading() && nowMs >= nextAutoTalkMs) {
    nextAutoTalkMs = nowMs + 20000 + (esp_random() % 18000);
    audioSys.playRandom();
  }

  static uint32_t lastLogMs = 0;
  if (nowMs - lastLogMs >= 10000) {
    lastLogMs = nowMs;
    Serial.printf("[STAT] FPS=%.1f | Mood=%s | Touch=%s(%u/%u) | SD=%s | Heap=%u KB\n",
                  gState.currentFps, MOOD_PRESETS[gState.mood].name,
                  gState.touchPressedNow ? "TOUCHED" : "idle",
                  gState.touchCapRaw, gState.touchCapBase,
                  gState.sdReady ? "OK" : "OFF",
                  ESP.getFreeHeap() / 1024);
  }
  delay(2);
}

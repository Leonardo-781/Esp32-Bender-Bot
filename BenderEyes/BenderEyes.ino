// =========================================================================
// BENDER ANIMATED EYES v2.0 TURBO - ESP32 DevKit v1 + 2x GC9A01 1.28" 240x240
// Features:
//   - Dual-Core FreeRTOS (Core 1: Turbo 40MHz Dirty-Strip Engine | Core 0: Wi-Fi + TTP223)
//   - 11 Authentic Futurama Bender Expressions (including Fire/Cigar & Music Equalizer)
//   - TTP223 Digital Touch Sensor on GPIO 32:
//       * Quick Tap  -> Cycle to Next Expression (all 11 moods!)
//       * Long Hold (>= 0.7s) -> Electric Shock Glitch + Angry!
//   - Built-in offline Mobile Web Control Panel (AP "Bender-WiFi" + optional Home Wi-Fi)
//   - Persistent NVS calibration (L/R rotation, color invert, eye swap, 40/24 MHz SPI, TTP223)
// =========================================================================

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include "config.h"
#include "bender_state.h"
#include "eye_renderer.h"
#include "web_ui.h"

BenderState gState;
SemaphoreHandle_t gStateMutex = nullptr;
BenderEyeRenderer renderer;
WebServer server(80);
DNSServer dnsServer;
Preferences prefs;

static String gStaIp = "";
static bool gApActive = false;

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
  gState.touchActiveLow  = prefs.getBool("tLow", false);
  gState.touchActionMode = prefs.getUChar("tMode", TOUCH_MODE_BOTH);
  if (gState.touchActionMode > TOUCH_MODE_SHOCK_ONLY) gState.touchActionMode = TOUCH_MODE_BOTH;
  gState.eqBpm           = (uint16_t)clampf(prefs.getUShort("bpm", 122), 70, 180);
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
  prefs.putBool("tLow", gState.touchActiveLow);
  prefs.putUChar("tMode", gState.touchActionMode);
  prefs.end();
}

// =========================================================================
// TTP223 DIGITAL TOUCH SENSOR (GPIO 32) - HARDWARE INTERRUPT (NEVER MISSES A TAP!)
// Quick Tap (< 850ms) -> Next Mood | Long Hold (>= 850ms) -> Electric Shock!
// =========================================================================
static volatile bool     gIsrActiveLow   = false;
static volatile bool     gIsrPressed     = false;
static volatile bool     gIsrLongHandled = false;
static volatile uint32_t gIsrPressMs     = 0;
static volatile uint32_t gIsrLastEdgeMs  = 0;
static volatile uint8_t  gIsrTapQueue    = 0;
static volatile uint8_t  gIsrPressQueue  = 0;

void IRAM_ATTR ttp223ISR() {
  uint32_t now = (uint32_t)(esp_timer_get_time() / 1000ULL);
  if (now - gIsrLastEdgeMs < 18) return; // fast hardware glitch filter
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

void setupTouchSensor() {
  detachInterrupt(digitalPinToInterrupt(PIN_ANTENNA_TOUCH));
  gIsrActiveLow = gState.touchActiveLow;
  pinMode(PIN_ANTENNA_TOUCH, gState.touchActiveLow ? INPUT_PULLUP : INPUT_PULLDOWN);
  delay(5);
  bool rawHigh = (digitalRead(PIN_ANTENNA_TOUCH) == HIGH);
  gIsrPressed     = gIsrActiveLow ? !rawHigh : rawHigh;
  gIsrLongHandled = gIsrPressed;
  gIsrTapQueue    = 0;
  gIsrPressQueue  = 0;
  attachInterrupt(digitalPinToInterrupt(PIN_ANTENNA_TOUCH), ttp223ISR, CHANGE);
  Serial.printf("[TOUCH] TTP223 ISR ready on GPIO %d (%s, initial=%s)\n",
                PIN_ANTENNA_TOUCH, gState.touchActiveLow ? "Active-LOW" : "Active-HIGH",
                gIsrPressed ? "PRESSED" : "idle");
}

void triggerAntennaShock() {
  if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
    if (gState.shockTimer <= 0.0f) gState.prevMoodBeforeShock = gState.mood;
    gState.shockTimer = 1.80f; // 0.35s electric glitch + 1.45s angry glare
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

void pollTTP223(uint32_t nowMs) {
  bool enabled = true;
  uint8_t mode = TOUCH_MODE_BOTH;

  // Snapshot ISR flags atomically
  noInterrupts();
  bool     pressed    = gIsrPressed;
  bool     longDone   = gIsrLongHandled;
  uint32_t pressStart = gIsrPressMs;
  uint8_t  taps       = gIsrTapQueue;   gIsrTapQueue   = 0;
  uint8_t  presses    = gIsrPressQueue; gIsrPressQueue = 0;
  interrupts();

  if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(5)) == pdTRUE) {
    enabled = gState.touchEnabled;
    mode    = gState.touchActionMode;
    gState.touchPressedNow = pressed;
    xSemaphoreGive(gStateMutex);
  }

  if (!enabled) return;

  if (mode == TOUCH_MODE_NEXT_ONLY) {
    if (presses > 0) cycleNextMood();
    return;
  }

  if (mode == TOUCH_MODE_SHOCK_ONLY) {
    if (presses > 0) triggerAntennaShock();
    return;
  }

  // TOUCH_MODE_BOTH: Quick tap -> Next Mood | Hold >= 850ms -> Electric Shock!
  if (taps > 0) {
    cycleNextMood();
  }

  // Also check if held continuously >= TOUCH_LONG_PRESS_MS (sync with real pin level)
  if (pressed && !longDone) {
    bool rawHigh = (digitalRead(PIN_ANTENNA_TOUCH) == HIGH);
    bool stillPressed = gIsrActiveLow ? !rawHigh : rawHigh;
    if (!stillPressed) {
      // Missed falling edge recovery: treat as quick tap!
      noInterrupts();
      gIsrPressed = false;
      interrupts();
      if ((nowMs - pressStart) < TOUCH_LONG_PRESS_MS) {
        cycleNextMood();
      }
    } else if ((nowMs - pressStart) >= TOUCH_LONG_PRESS_MS) {
      noInterrupts();
      gIsrLongHandled = true;
      interrupts();
      triggerAntennaShock();
    }
  }
}

// =========================================================================
// CORE 1 TASK: HIGH-FPS EYE PHYSICS + TURBO DIRTY-STRIP RENDERING
// =========================================================================
void updateEyePhysics(float dt, uint32_t nowMs) {
  BenderMood mood;
  bool autoGaze, blinkReq;
  float manX, manY;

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

    if (gState.autoMood && gState.shockTimer <= 0.0f && nowMs >= gState.nextAutoMoodMs) {
      static const BenderMood showMoods[] = {
        MOOD_NORMAL, MOOD_SUSPICIOUS, MOOD_FIRE, MOOD_DRUNK,
        MOOD_ANGRY, MOOD_MONEY, MOOD_EQUALIZER, MOOD_NORMAL
      };
      static uint8_t idx = 0;
      idx = (idx + 1) % (sizeof(showMoods) / sizeof(showMoods[0]));
      gState.mood = showMoods[idx];
      gState.nextAutoMoodMs = nowMs + 8500 + (esp_random() % 6500);
    }

    mood     = gState.mood;
    autoGaze = gState.autoGaze;
    blinkReq = gState.blinkRequested;
    manX     = gState.manualGazeX;
    manY     = gState.manualGazeY;
    gState.blinkRequested = false;
    xSemaphoreGive(gStateMutex);
  } else {
    return;
  }

  const MoodPreset& preset = MOOD_PRESETS[mood];

  if (autoGaze) {
    if (nowMs >= gState.nextSaccadeMs) {
      uint32_t r = esp_random() % 100;
      if (r < 28) {
        gState.targetX = 0.0f; gState.targetY = 0.0f;
      } else {
        gState.targetX = ((float)(esp_random() % 200) / 100.0f - 1.0f) * 0.85f;
        gState.targetY = ((float)(esp_random() % 200) / 100.0f - 1.0f) * 0.50f;
      }
      gState.nextSaccadeMs = nowMs + 900 + (esp_random() % 2400);
    }
  } else {
    gState.targetX = manX;
    gState.targetY = manY;
  }

  // Spring-damped saccade physics
  const float stiffness = 145.0f;
  const float damping   = 18.5f;
  gState.velX += ((gState.targetX - gState.gazeX) * stiffness - gState.velX * damping) * dt;
  gState.velY += ((gState.targetY - gState.gazeY) * stiffness - gState.velY * damping) * dt;
  gState.gazeX = clampf(gState.gazeX + gState.velX * dt, -1.15f, 1.15f);
  gState.gazeY = clampf(gState.gazeY + gState.velY * dt, -1.0f,  1.0f);

  // Smooth expression transitions
  float k = clampf(dt * 12.0f, 0.0f, 1.0f);
  gState.topL  = lerpf(gState.topL,  preset.topL,      k);
  gState.topR  = lerpf(gState.topR,  preset.topR,      k);
  gState.botL  = lerpf(gState.botL,  preset.botL,      k);
  gState.botR  = lerpf(gState.botR,  preset.botR,      k);
  gState.tiltL = lerpf(gState.tiltL, preset.tiltL,     k);
  gState.tiltR = lerpf(gState.tiltR, preset.tiltR,     k);
  gState.pupil = lerpf(gState.pupil, preset.pupilSize, k);
  gState.colR  = lerpf(gState.colR,  (float)preset.r,  k);
  gState.colG  = lerpf(gState.colG,  (float)preset.g,  k);
  gState.colB  = lerpf(gState.colB,  (float)preset.b,  k);

  // Asymmetric natural blink
  bool canBlink = (mood != MOOD_SLEEP && mood != MOOD_HYPNO && mood != MOOD_EQUALIZER);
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
  j.reserve(300);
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
  j += ",\"touchLow\":";   j += s.touchActiveLow ? 1 : 0;
  j += ",\"touchMode\":";  j += (int)s.touchActionMode;
  j += ",\"touchNow\":";   j += s.touchPressedNow ? 1 : 0;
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
    bool lowChanged = false;
    if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(15)) == pdTRUE) {
      if (server.hasArg("en"))   gState.touchEnabled = server.arg("en").toInt() != 0;
      if (server.hasArg("low"))  { gState.touchActiveLow = server.arg("low").toInt() != 0; lowChanged = true; }
      if (server.hasArg("mode")) {
        int md = server.arg("mode").toInt();
        if (md >= 0 && md <= TOUCH_MODE_SHOCK_ONLY) gState.touchActionMode = (uint8_t)md;
      }
      xSemaphoreGive(gStateMutex);
    }
    if (lowChanged) setupTouchSensor();
    saveTouchSettings();
    server.send(200, "application/json", "{\"ok\":1}");
  });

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
  } else if (cmd.startsWith("m")) {
    int m = cmd.substring(1).toInt();
    if (m >= 0 && m < MOOD_COUNT) {
      if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        gState.mood = (BenderMood)m;
        gState.shockTimer = 0.0f;
        xSemaphoreGive(gStateMutex);
      }
      Serial.printf("[SERIAL] Mood -> %s (%d)\n", MOOD_PRESETS[m].name, m);
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\n=============================================");
  Serial.println("  BENDER EYES v2.0 TURBO - ESP32 DevKit v1");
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

  setupWiFi();
  setupWebServer();

  xTaskCreatePinnedToCore(renderTask, "BenderRender", 8192, nullptr, 2, nullptr, 1);

  benderOnAudioEvent("boot");
  Serial.printf("[SYS] Ready! Free Heap: %u KB\n", ESP.getFreeHeap() / 1024);
  Serial.println("[SYS] Serial cmds: m0..m10 (mood), n (next), b (blink), s (shock), i (info)");
}

void loop() {
  uint32_t nowMs = millis();
  if (gApActive) dnsServer.processNextRequest();
  server.handleClient();
  pollTTP223(nowMs);
  handleSerialCommands();

  static uint32_t lastLogMs = 0;
  if (nowMs - lastLogMs >= 10000) {
    lastLogMs = nowMs;
    Serial.printf("[STAT] FPS=%.1f | Mood=%s | TTP223=%s | FreeHeap=%u KB\n",
                  gState.currentFps, MOOD_PRESETS[gState.mood].name,
                  gState.touchPressedNow ? "TOUCHED" : "idle",
                  ESP.getFreeHeap() / 1024);
  }
  delay(2);
}

// =========================================================================
// BENDER ANIMATED EYES - ESP32 DevKit v1 + 2x GC9A01 1.28" 240x240 TFT
// Features:
//   - Dual-Core FreeRTOS (Core 1: Zero-Flicker Strip-DMA Renderer | Core 0: Wi-Fi + Touch)
//   - 11 Authentic Futurama Bender Expressions (including Fire/Cigar & Music Equalizer)
//   - Spring-damped saccade gaze physics, asymmetric blink, independent L/R eyes
//   - Auto-calibrated capacitive touch antenna (GPIO 32) with shock glitch reaction
//   - Built-in offline Mobile Web Control Panel (AP "Bender-WiFi" + optional Home Wi-Fi)
//   - Persistent NVS calibration (L/R rotation, color invert, eye swap, touch sensitivity)
//   - Ready-to-plug audio hooks for DFPlayer Mini or I2S MAX98357A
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
  gState.rotLeft          = prefs.getUChar("rotL", 0) & 3;
  gState.rotRight         = prefs.getUChar("rotR", 0) & 3;
  gState.invertColors     = prefs.getBool("inv", true);
  gState.swapEyes         = prefs.getBool("swap", false);
  gState.touchEnabled     = prefs.getBool("tEn", true);
  gState.touchSensitivity = clampf(prefs.getUChar("tSens", 35), 15, 60);
  gState.eqBpm            = clampf(prefs.getUShort("bpm", 122), 70, 180);
  prefs.end();
}

void saveDisplaySettings() {
  prefs.begin("bender", false);
  prefs.putUChar("rotL", gState.rotLeft);
  prefs.putUChar("rotR", gState.rotRight);
  prefs.putBool("inv", gState.invertColors);
  prefs.putBool("swap", gState.swapEyes);
  prefs.end();
}

void saveTouchSettings() {
  prefs.begin("bender", false);
  prefs.putBool("tEn", gState.touchEnabled);
  prefs.putUChar("tSens", gState.touchSensitivity);
  prefs.end();
}

// =========================================================================
// CAPACITIVE TOUCH ANTENNA (AUTO-CALIBRATED ON BOOT)
// =========================================================================
void calibrateTouchAntenna() {
  uint32_t sum = 0;
  for (int i = 0; i < 20; ++i) {
    sum += touchRead(PIN_ANTENNA_TOUCH);
    delay(8);
  }
  uint16_t base = (uint16_t)(sum / 20);
  if (base < 10) base = 40; // guard against grounded pin
  if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
    gState.touchBaseline = base;
    gState.touchLastVal  = base;
    xSemaphoreGive(gStateMutex);
  }
  Serial.printf("[TOUCH] Antenna GPIO %d calibrated -> baseline = %u\n", PIN_ANTENNA_TOUCH, base);
}

void triggerAntennaShock() {
  if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
    if (gState.shockTimer <= 0.0f) {
      gState.prevMoodBeforeShock = gState.mood;
    }
    gState.shockTimer = 1.80f; // 0.35s electric glitch + 1.45s angry glare
    xSemaphoreGive(gStateMutex);
  }
  benderOnAudioEvent("antenna_shock");
  Serial.println("[TOUCH] ⚡ Antenna touched! Triggering electric shock + Angry!");
}

void pollAntennaTouch(uint32_t nowMs) {
  static uint32_t lastPollMs = 0;
  static uint32_t lastTriggerMs = 0;
  static uint8_t hitStreak = 0;

  if (nowMs - lastPollMs < 40) return;
  lastPollMs = nowMs;

  bool enabled = true;
  bool recal = false;
  uint16_t base = 60;
  uint8_t sens = 35;

  if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(5)) == pdTRUE) {
    enabled = gState.touchEnabled;
    recal   = gState.touchRecalRequested;
    base    = gState.touchBaseline;
    sens    = gState.touchSensitivity;
    gState.touchRecalRequested = false;
    xSemaphoreGive(gStateMutex);
  }

  if (recal) {
    calibrateTouchAntenna();
    return;
  }

  // Average 3 samples to filter electrical noise
  uint16_t val = (uint16_t)((touchRead(PIN_ANTENNA_TOUCH) + touchRead(PIN_ANTENNA_TOUCH) + touchRead(PIN_ANTENNA_TOUCH)) / 3);

  if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(5)) == pdTRUE) {
    gState.touchLastVal = val;
    xSemaphoreGive(gStateMutex);
  }

  if (!enabled || base < 12) return;

  // ESP32 capacitive touch drops BELOW baseline when touched
  uint16_t threshold = (uint16_t)((uint32_t)base * (100 - sens) / 100);
  if (val < threshold && val > 2) {
    if (++hitStreak >= 2 && (nowMs - lastTriggerMs > 2200)) {
      lastTriggerMs = nowMs;
      hitStreak = 0;
      triggerAntennaShock();
    }
  } else {
    hitStreak = 0;
    // Slowly track ambient temperature/humidity drift when untouched
    if (abs((int)val - (int)base) < 6 && (nowMs % 5000 < 45)) {
      if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(5)) == pdTRUE) {
        gState.touchBaseline = (uint16_t)((gState.touchBaseline * 7 + val) / 8);
        xSemaphoreGive(gStateMutex);
      }
    }
  }
}

// =========================================================================
// CORE 1 TASK: HIGH-FPS EYE PHYSICS + DOUBLE-BUFFERED DMA RENDERING
// =========================================================================
void updateEyePhysics(float dt, uint32_t nowMs) {
  BenderMood mood;
  bool autoGaze, autoMood, blinkReq;
  float manX, manY;
  float shockTimer;

  if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(5)) == pdTRUE) {
    // Handle antenna shock timer transition
    if (gState.shockTimer > 0.0f) {
      gState.shockTimer -= dt;
      if (gState.shockTimer <= 1.45f && gState.shockTimer > 0.0f) {
        gState.mood = MOOD_ANGRY;
      } else if (gState.shockTimer <= 0.0f) {
        gState.shockTimer = 0.0f;
        gState.mood = gState.prevMoodBeforeShock;
      }
    }

    // Optional autonomous mood cycling ("Auto-Humor")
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

    mood       = gState.mood;
    autoGaze   = gState.autoGaze;
    autoMood   = gState.autoMood;
    blinkReq   = gState.blinkRequested;
    manX       = gState.manualGazeX;
    manY       = gState.manualGazeY;
    shockTimer = gState.shockTimer;
    gState.blinkRequested = false;
    xSemaphoreGive(gStateMutex);
  } else {
    return;
  }

  (void)autoMood;
  (void)shockTimer;

  const MoodPreset& preset = MOOD_PRESETS[mood];

  // 1. Saccade gaze target selection
  if (autoGaze) {
    if (nowMs >= gState.nextSaccadeMs) {
      uint32_t r = esp_random() % 100;
      if (r < 28) {
        gState.targetX = 0.0f;
        gState.targetY = 0.0f;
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

  // 2. Spring-damped saccade physics (fast organic snap, natural settle!)
  const float stiffness = 135.0f;
  const float damping   = 18.0f;
  float ax = (gState.targetX - gState.gazeX) * stiffness - gState.velX * damping;
  float ay = (gState.targetY - gState.gazeY) * stiffness - gState.velY * damping;
  gState.velX  += ax * dt;
  gState.velY  += ay * dt;
  gState.gazeX  = clampf(gState.gazeX + gState.velX * dt, -1.15f, 1.15f);
  gState.gazeY  = clampf(gState.gazeY + gState.velY * dt, -1.0f,  1.0f);

  // 3. Smooth eyelid, tilt, pupil & sclera color interpolation
  float k = clampf(dt * 11.0f, 0.0f, 1.0f);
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

  // 4. Asymmetric blink state machine (fast close ~55ms, smooth open ~130ms)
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
    if (gState.blink >= 1.0f) {
      gState.blink = 1.0f;
      gState.blinkPhase = 2;
    }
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
    uint32_t nowUs = micros();
    float dt = (nowUs - lastUs) * 1e-6f;
    lastUs = nowUs;
    if (dt > 0.06f) dt = 0.06f;
    if (dt < 0.001f) dt = 0.001f;

    uint32_t nowMs = millis();
    updateEyePhysics(dt, nowMs);
    renderer.renderBothEyes(dt, nowMs);

    fpsFrames++;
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

    // Brief yield to keep Core 1 IDLE watchdog happy
    vTaskDelay(1);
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
  j.reserve(280);
  j += "{\"mood\":";      j += (int)s.mood;
  j += ",\"moodName\":\""; j += MOOD_PRESETS[s.mood].name;
  j += "\",\"autoGaze\":"; j += s.autoGaze ? 1 : 0;
  j += ",\"autoMood\":";  j += s.autoMood ? 1 : 0;
  j += ",\"bpm\":";       j += s.eqBpm;
  j += ",\"rotL\":";      j += s.rotLeft;
  j += ",\"rotR\":";      j += s.rotRight;
  j += ",\"inv\":";       j += s.invertColors ? 1 : 0;
  j += ",\"swap\":";      j += s.swapEyes ? 1 : 0;
  j += ",\"touchEn\":";   j += s.touchEnabled ? 1 : 0;
  j += ",\"touchSens\":"; j += s.touchSensitivity;
  j += ",\"touchVal\":";  j += s.touchLastVal;
  j += ",\"touchBase\":"; j += s.touchBaseline;
  j += ",\"fps\":";       j += String(s.currentFps, 1);
  j += ",\"heap\":";      j += (ESP.getFreeHeap() / 1024);
  j += ",\"staIp\":\"";   j += gStaIp;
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
      gState.displayConfigDirty = true;
      xSemaphoreGive(gStateMutex);
    }
    saveDisplaySettings();
    server.send(200, "application/json", "{\"ok\":1}");
  });

  server.on("/api/touch", HTTP_GET, []() {
    if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(15)) == pdTRUE) {
      if (server.hasArg("en"))    gState.touchEnabled = server.arg("en").toInt() != 0;
      if (server.hasArg("sens"))  gState.touchSensitivity = (uint8_t)clampf(server.arg("sens").toInt(), 15, 60);
      if (server.hasArg("recal")) gState.touchRecalRequested = true;
      xSemaphoreGive(gStateMutex);
    }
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

  // Captive portal redirect for Android/iOS when connected to Bender-WiFi AP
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
    Serial.printf("[WIFI] Connecting to saved Wi-Fi '%s'...\n", savedSsid.c_str());
    WiFi.begin(savedSsid.c_str(), savedPass.c_str());
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 6000) {
      delay(200);
    }
    if (WiFi.status() == WL_CONNECTED) {
      gStaIp = WiFi.localIP().toString();
      Serial.printf("[WIFI] Connected! Home IP: http://%s\n", gStaIp.c_str());
    } else {
      Serial.println("[WIFI] Saved Wi-Fi not found; using Bender-WiFi AP.");
    }
  }

  if (MDNS.begin(MDNS_HOSTNAME)) {
    MDNS.addService("http", "tcp", 80);
    Serial.printf("[WIFI] mDNS ready: http://%s.local\n", MDNS_HOSTNAME);
  }
}

// =========================================================================
// SERIAL DEBUG COMMANDS (115200 baud)
// =========================================================================
void handleSerialCommands() {
  if (!Serial.available()) return;
  String cmd = Serial.readStringUntil('\n');
  cmd.trim();
  if (cmd.length() == 0) return;

  if (cmd == "b") {
    if (xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
      gState.blinkRequested = true;
      xSemaphoreGive(gStateMutex);
    }
  } else if (cmd == "s") {
    triggerAntennaShock();
  } else if (cmd == "c") {
    calibrateTouchAntenna();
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

// =========================================================================
// SETUP & LOOP (CORE 0)
// =========================================================================
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\n==========================================");
  Serial.println("  BENDER ANIMATED EYES - ESP32 DevKit v1");
  Serial.println("==========================================");

  gStateMutex = xSemaphoreCreateMutex();
  loadSettings();

  if (!renderer.begin()) {
    Serial.println("[FATAL] Display renderer init failed!");
  } else {
    Serial.printf("[EYE] Dual GC9A01 ready (SCLK=%d MOSI=%d DC=%d RST=%d CS_L=%d CS_R=%d @ %d MHz)\n",
                  PIN_TFT_SCLK, PIN_TFT_MOSI, PIN_TFT_DC, PIN_TFT_RST,
                  PIN_TFT_CS_LEFT, PIN_TFT_CS_RIGHT, TFT_SPI_FREQ_HZ / 1000000);
  }

  calibrateTouchAntenna();
  setupWiFi();
  setupWebServer();

  // Launch dedicated high-priority render loop on Core 1
  xTaskCreatePinnedToCore(
    renderTask,
    "BenderRender",
    8192,
    nullptr,
    2,
    nullptr,
    1
  );

  benderOnAudioEvent("boot");
  Serial.printf("[SYS] Ready! Free Heap: %u KB\n", ESP.getFreeHeap() / 1024);
  Serial.println("[SYS] Serial cmds: m0..m10 (mood), b (blink), s (antenna shock), c (cal touch), i (info)");
}

void loop() {
  uint32_t nowMs = millis();
  if (gApActive) dnsServer.processNextRequest();
  server.handleClient();
  pollAntennaTouch(nowMs);
  handleSerialCommands();

  // Periodic health telemetry every 10s
  static uint32_t lastLogMs = 0;
  if (nowMs - lastLogMs >= 10000) {
    lastLogMs = nowMs;
    Serial.printf("[STAT] FPS=%.1f | Mood=%s | Touch=%u/%u | FreeHeap=%u KB\n",
                  gState.currentFps, MOOD_PRESETS[gState.mood].name,
                  gState.touchLastVal, gState.touchBaseline, ESP.getFreeHeap() / 1024);
  }
  delay(2);
}

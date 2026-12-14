#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <ESP_I2S.h>
#include <math.h>
#include "config.h"
#include "bender_state.h"

// =========================================================================
// BENDER AUDIO & MICROSD ENGINE (Core 0 FreeRTOS Task)
//   - MAX98357A I2S Amplifier (BCLK=26, LRC=25, DIN=27) via native ESP_I2S
//   - MicroSD Reader on separate HSPI bus (SCK=14, MOSI=13, MISO=16, CS=17)
//   - Streams 8/16-bit Mono/Stereo PCM .wav files at any rate (8..48 kHz)
//   - Built-in procedural Bender synth fallback if .wav not present on SD!
// =========================================================================

class BenderAudioSD {
public:
  static constexpr uint8_t MAX_WAV_LIST = 96;

  struct AudioCmd {
    uint8_t type;    // 0=none, 1=event, 2=file, 3=stop, 4=sd_diag, 5=random
    char arg[64];
  };

  bool begin() {
    _cmdMutex = xSemaphoreCreateMutex();
    _sdMutex  = xSemaphoreCreateMutex();

    // 1. Initialize MAX98357A I2S Amplifier
#if ENABLE_I2S_AUDIO
    _i2s.setPins(PIN_I2S_BCLK, PIN_I2S_LRC, PIN_I2S_DIN);
    _i2sOk = _i2s.begin(I2S_MODE_STD, _curRate, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
    if (_i2sOk) {
      _i2sActive = true;
      sleepI2s(); // Put MAX98357A into dead-silent shutdown until audio plays!
      Serial.printf("[AUDIO] MAX98357A I2S ready (BCLK=%d LRC=%d DIN=%d @ %lu Hz, Auto-Mute ON)\n",
                    PIN_I2S_BCLK, PIN_I2S_LRC, PIN_I2S_DIN, (unsigned long)_curRate);
    } else {
      Serial.printf("[AUDIO] MAX98357A I2S init FAILED (err=%d)!\n", _i2s.lastError());
    }
#endif

    // 2. Initialize MicroSD on separate HSPI bus (avoids VSPI displays & GPIO 12 boot-strap!)
#if ENABLE_SD_AUDIO
    mountSD();
#endif

    syncStateTelemetry();

    // Launch non-blocking Audio Task on Core 0 (never blocks Eye Render on Core 1!)
    xTaskCreatePinnedToCore(audioTaskThunk, "BenderAudio", 6144, this, 2, &_taskHandle, 0);
    return _i2sOk || _sdOk;
  }

  bool mountSD() {
    if (_sdMutex) xSemaphoreTake(_sdMutex, pdMS_TO_TICKS(500));
    if (_sdOk) {
      SD.end();
      _sdOk = false;
    }
    _wavCount = 0;
    _sdSizeMB = 0;

    pinMode(PIN_SD_CS, OUTPUT);
    digitalWrite(PIN_SD_CS, HIGH);
    _sdSpi.begin(PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);

    bool ok = SD.begin(PIN_SD_CS, _sdSpi, SD_SPI_HZ);
    uint32_t usedHz = SD_SPI_HZ;
    if (!ok) {
      delay(40);
      ok = SD.begin(PIN_SD_CS, _sdSpi, SD_SPI_SAFE_HZ);
      usedHz = SD_SPI_SAFE_HZ;
    }

    if (ok && SD.cardType() != CARD_NONE) {
      _sdOk = true;
      _sdCardType = SD.cardType();
      _sdSizeMB = (uint32_t)(SD.cardSize() / (1024ULL * 1024ULL));
      scanWavFilesLocked();
      Serial.printf("[SD] MicroSD mounted! Type=%s | Size=%lu MB | WAVs=%u | SPI=%lu MHz (SCK=%d MISO=%d MOSI=%d CS=%d)\n",
                    cardTypeName(_sdCardType), (unsigned long)_sdSizeMB, _wavCount,
                    (unsigned long)(usedHz / 1000000UL),
                    PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
    } else {
      _sdOk = false;
      _sdCardType = CARD_NONE;
      Serial.printf("[SD] MicroSD NOT detected (SCK=%d MISO=%d MOSI=%d CS=%d) - check wiring/VCC 5V/FAT32 card\n",
                    PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
    }

    if (_sdMutex) xSemaphoreGive(_sdMutex);
    syncStateTelemetry();
    return _sdOk;
  }

  // Trigger an event sound (plays /bender/<ev>.wav or /<ev>.wav if on SD, else built-in synth!)
  void playEvent(const char* eventName) {
    if (!eventName || !eventName[0]) return;
    if (!_i2sOk) return;
    if (!gState.audioEnabled) return;
    enqueueCmd(1, eventName);
  }

  // Trigger a specific WAV file path from MicroSD
  void playFile(const char* path) {
    if (!path || !path[0] || !_i2sOk || !_sdOk) return;
    enqueueCmd(2, path);
  }

  void stop() {
    enqueueCmd(3, "");
  }

  // Trigger a random WAV file from MicroSD (for "Falar Aleatorio" / "Bender Tagarela"!)
  void playRandom() {
    if (!_i2sOk || !gState.audioEnabled) return;
    enqueueCmd(5, "");
  }

  // Run full hardware diagnostic: remount SD, read/write verify, write real WAV to SD & play it via MAX98357A!
  void requestDiagnostic() {
    enqueueCmd(4, "");
  }

  String getWavListJson(bool detailed = false) {
    String j = "[";
    if (_sdMutex && xSemaphoreTake(_sdMutex, pdMS_TO_TICKS(200)) == pdTRUE) {
      for (uint8_t i = 0; i < _wavCount; i++) {
        if (i > 0) j += ",";
        if (detailed) {
          j += "{\"p\":\"";
          j += _wavPaths[i];
          j += "\",\"kb\":";
          j += (unsigned long)((_wavSizes[i] + 512) / 1024);
          j += "}";
        } else {
          j += "\"";
          j += _wavPaths[i];
          j += "\"";
        }
      }
      xSemaphoreGive(_sdMutex);
    }
    j += "]";
    return j;
  }

  // ---- Wi-Fi SD Card File Manager (Thread-Safe Upload & Delete) ----
  bool uploadBegin(const char* modeArg, const char* rawFilename, String& outSavedPath, String& outErr) {
    outSavedPath = "";
    outErr = "";
    if (!_sdOk) mountSD();
    if (!_sdOk) {
      outErr = "Cartao MicroSD nao detectado";
      return false;
    }

    _uploadActive = true;
    _stopReq = true;
    for (int i = 0; i < 60 && _playing; i++) delay(10);

    if (!_sdMutex || xSemaphoreTake(_sdMutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
      _uploadActive = false;
      outErr = "Cartao SD ocupado";
      return false;
    }

    if (_uploadFile) {
      _uploadFile.close();
    }

    if (!SD.exists("/bender")) {
      SD.mkdir("/bender");
    }

    String mode = modeArg ? String(modeArg) : String("");
    mode.trim();
    mode.toLowerCase();

    String dest = "";
    if (isKnownEventMode(mode)) {
      String candidate = "/bender/" + mode + ".wav";
      if (!SD.exists(candidate)) {
        dest = candidate;
      } else {
        for (int n = 1; n <= 40; n++) {
          candidate = "/bender/" + mode + "_" + String(n) + ".wav";
          if (!SD.exists(candidate)) {
            dest = candidate;
            break;
          }
        }
        if (dest.length() == 0) dest = "/bender/" + mode + "_extra.wav";
      }
    } else {
      String stem = sanitizeStem(rawFilename);
      dest = "/bender/" + stem + ".wav";
    }

    _uploadFile = SD.open(dest, FILE_WRITE);
    if (!_uploadFile) {
      xSemaphoreGive(_sdMutex);
      _uploadActive = false;
      outErr = "Falha ao criar arquivo no SD";
      return false;
    }

    _uploadPath   = dest;
    _uploadBytes  = 0;
    _uploadLastMs = millis();
    outSavedPath  = dest;
    xSemaphoreGive(_sdMutex);

    Serial.printf("[SD-UP] Starting upload -> %s\n", dest.c_str());
    return true;
  }

  bool uploadWrite(const uint8_t* data, size_t len, String& outErr) {
    if (len == 0) return true;
    if (!_uploadActive || !_uploadFile) {
      outErr = "Upload nao iniciado";
      return false;
    }
    if (_uploadBytes + len > MAX_UPLOAD_BYTES) {
      outErr = "Arquivo excede o limite de 6 MB";
      return false;
    }
    if (!_sdMutex || xSemaphoreTake(_sdMutex, pdMS_TO_TICKS(800)) != pdTRUE) {
      outErr = "Timeout de acesso ao SD";
      return false;
    }
    size_t written = _uploadFile.write(data, len);
    _uploadBytes += written;
    _uploadLastMs = millis();
    xSemaphoreGive(_sdMutex);

    if (written != len) {
      outErr = "Erro ao gravar no SD (espaco insuficiente?)";
      return false;
    }
    return true;
  }

  bool uploadEnd(bool ok, String& outSavedPath, uint32_t& outBytes, String& outErr) {
    outSavedPath = _uploadPath;
    outBytes = _uploadBytes;

    if (!_sdMutex || xSemaphoreTake(_sdMutex, pdMS_TO_TICKS(1200)) != pdTRUE) {
      _uploadActive = false;
      outErr = "Timeout ao finalizar SD";
      return false;
    }

    if (_uploadFile) {
      _uploadFile.flush();
      _uploadFile.close();
    }

    if (ok && _uploadBytes >= 44 && _uploadPath.length() > 0) {
      File chk = SD.open(_uploadPath, FILE_READ);
      uint8_t hdr[12] = { 0 };
      bool validHdr = (chk && chk.read(hdr, 12) == 12 &&
                       memcmp(hdr, "RIFF", 4) == 0 && memcmp(hdr + 8, "WAVE", 4) == 0);
      if (chk) chk.close();
      if (!validHdr) {
        ok = false;
        outErr = "Arquivo nao e um WAV PCM valido";
      }
    } else if (ok) {
      ok = false;
      outErr = "Arquivo WAV vazio ou incompleto";
    }

    if (!ok && _uploadPath.length() > 0 && SD.exists(_uploadPath)) {
      SD.remove(_uploadPath);
    }

    if (ok) {
      scanWavFilesLocked();
      Serial.printf("[SD-UP] Saved OK: %s (%lu bytes, total WAVs=%u)\n",
                    _uploadPath.c_str(), (unsigned long)_uploadBytes, _wavCount);
    } else {
      Serial.printf("[SD-UP] Aborted/Failed: %s (%s)\n", _uploadPath.c_str(), outErr.c_str());
    }

    _uploadPath   = "";
    _uploadBytes  = 0;
    _uploadActive = false;
    xSemaphoreGive(_sdMutex);

    syncStateTelemetry();
    return ok;
  }

  void checkUploadWatchdog() {
    if (_uploadActive && (millis() - _uploadLastMs > 15000UL)) {
      String p, e; uint32_t b = 0;
      uploadEnd(false, p, b, e);
      Serial.println("[SD-UP] Watchdog cleaned up stalled upload");
    }
  }

  bool deleteWavFile(const char* path) {
    if (!path || path[0] != '/' || !_sdOk || _uploadActive) return false;
    String p(path);
    if (p.indexOf("..") >= 0) return false;
    String low = p; low.toLowerCase();
    if (!low.endsWith(".wav")) return false;

    _stopReq = true;
    for (int i = 0; i < 40 && _playing; i++) delay(10);

    bool removed = false;
    if (_sdMutex && xSemaphoreTake(_sdMutex, pdMS_TO_TICKS(800)) == pdTRUE) {
      if (SD.exists(p)) {
        removed = SD.remove(p);
        if (removed) {
          scanWavFilesLocked();
          Serial.printf("[SD] Deleted WAV: %s (remaining=%u)\n", p.c_str(), _wavCount);
        }
      }
      xSemaphoreGive(_sdMutex);
    }
    syncStateTelemetry();
    return removed;
  }

  // Exact-path upload begin (used by USB Serial fast SD uploader)
  bool uploadBeginExact(const char* destPath, String& outErr) {
    outErr = "";
    if (!destPath || destPath[0] != '/') { outErr = "Caminho invalido"; return false; }
    if (!_sdOk) mountSD();
    if (!_sdOk) { outErr = "Cartao SD nao detectado"; return false; }
    _uploadActive = true;
    _stopReq = true;
    for (int i = 0; i < 60 && _playing; i++) delay(10);
    if (!_sdMutex || xSemaphoreTake(_sdMutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
      _uploadActive = false; outErr = "SD ocupado"; return false;
    }
    if (_uploadFile) _uploadFile.close();
    if (!SD.exists("/bender")) SD.mkdir("/bender");
    _uploadFile = SD.open(destPath, FILE_WRITE);
    if (!_uploadFile) {
      xSemaphoreGive(_sdMutex); _uploadActive = false;
      outErr = "Falha ao abrir arquivo"; return false;
    }
    _uploadPath = destPath;
    _uploadBytes = 0;
    _uploadLastMs = millis();
    xSemaphoreGive(_sdMutex);
    return true;
  }

  bool isI2sReady() const { return _i2sOk; }
  bool isSdReady()  const { return _sdOk;  }
  bool isUploading() const { return _uploadActive; }
  const char* getCardTypeStr() const { return cardTypeName(_sdCardType); }

private:
  static constexpr uint32_t MAX_UPLOAD_BYTES = 6UL * 1024UL * 1024UL;

  I2SClass _i2s;
  SPIClass _sdSpi = SPIClass(HSPI);
  TaskHandle_t _taskHandle = nullptr;
  SemaphoreHandle_t _cmdMutex = nullptr;
  SemaphoreHandle_t _sdMutex = nullptr;

  bool _i2sOk = false;
  bool _i2sActive = false;
  bool _sdOk = false;
  uint8_t _sdCardType = CARD_NONE;
  uint32_t _sdSizeMB = 0;
  uint32_t _curRate = 22050;
  volatile bool _stopReq = false;
  volatile bool _playing = false;
  volatile bool _uploadActive = false;

  File _uploadFile;
  String _uploadPath = "";
  uint32_t _uploadBytes = 0;
  uint32_t _uploadLastMs = 0;

  AudioCmd _pendingCmd = { 0, "" };
  String _wavPaths[MAX_WAV_LIST];
  uint32_t _wavSizes[MAX_WAV_LIST] = { 0 };
  uint8_t _wavCount = 0;
  String _lastPlayedPath = "";

  static bool isKnownEventMode(const String& m) {
    static const char* const MODES[] = {
      "boot", "antenna_shock", "normal", "suspicious", "angry", "drunk",
      "money", "hypno", "terminator", "fire", "equalizer", "shocked", "sleep",
      "happy", "love", "cool", "wink", "dizzy", "matrix", "loading", "glitch", "eureka"
    };
    for (size_t i = 0; i < sizeof(MODES) / sizeof(MODES[0]); i++) {
      if (m == MODES[i]) return true;
    }
    return false;
  }

  static String sanitizeStem(const char* raw) {
    String s = raw ? String(raw) : String("clip");
    int sl = s.lastIndexOf('/');
    int bs = s.lastIndexOf('\\');
    int cut = (sl > bs) ? sl : bs;
    if (cut >= 0) s = s.substring(cut + 1);
    int dot = s.lastIndexOf('.');
    if (dot > 0) s = s.substring(0, dot);
    s.toLowerCase();
    String out;
    out.reserve(28);
    bool prevUs = false;
    for (size_t i = 0; i < s.length() && out.length() < 26; i++) {
      char c = s.charAt(i);
      if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-') {
        out += c;
        prevUs = false;
      } else if (c == '_' || c == ' ' || c == '.') {
        if (!prevUs && out.length() > 0) {
          out += '_';
          prevUs = true;
        }
      }
    }
    while (out.endsWith("_")) out.remove(out.length() - 1);
    if (out.length() == 0) out = "clip_" + String((unsigned long)(millis() % 10000));
    return out;
  }

  static const char* cardTypeName(uint8_t t) {
    switch (t) {
      case CARD_MMC:  return "MMC";
      case CARD_SD:   return "SDSC";
      case CARD_SDHC: return "SDHC";
      default:        return "NONE";
    }
  }

  void syncStateTelemetry() {
    if (gStateMutex && xSemaphoreTake(gStateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
      gState.i2sReady     = _i2sOk;
      gState.sdReady      = _sdOk;
      gState.sdSizeMB     = _sdSizeMB;
      gState.sdWavCount   = _wavCount;
      gState.audioPlaying = _playing;
      xSemaphoreGive(gStateMutex);
    }
  }

  void enqueueCmd(uint8_t type, const char* arg) {
    if (!_cmdMutex) return;
    if (xSemaphoreTake(_cmdMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
      _pendingCmd.type = type;
      strncpy(_pendingCmd.arg, arg ? arg : "", sizeof(_pendingCmd.arg) - 1);
      _pendingCmd.arg[sizeof(_pendingCmd.arg) - 1] = '\0';
      _stopReq = true; // Preempt any currently playing sound immediately!
      xSemaphoreGive(_cmdMutex);
    }
    if (_taskHandle) xTaskNotifyGive(_taskHandle);
  }

  // Boosted perceptual gain (0..100% -> 0.0x .. 2.4x) paired with soft-knee limiter (loud & crisp!)
  float getVolumeGain() const {
    uint8_t vol = gState.audioVolume;
    if (!gState.audioEnabled || vol == 0) return 0.0f;
    if (vol > 100) vol = 100;
    float f = (float)vol / 100.0f;
    return (0.35f * f + 2.05f * f * f); // 50%->0.69x, 75%->1.42x, 90%->1.98x, 100%->2.40x
  }

  static inline int16_t applyGainSoftClip(int16_t sample, int32_t gainQ8) {
    int32_t v = ((int32_t)sample * gainQ8) >> 8;
    // Soft-knee broadcast limiter above +-22000: big loudness boost with zero harsh digital clipping!
    if (v > 22000) {
      int32_t over = v - 22000;
      v = 22000 + (over * 10000) / (over + 10000);
    } else if (v < -22000) {
      int32_t over = -v - 22000;
      v = -(22000 + (over * 10000) / (over + 10000));
    }
    if (v > 32000) v = 32000;
    if (v < -32000) v = -32000;
    return (int16_t)v;
  }

  void wakeI2s() {
    if (!_i2sOk || _i2sActive) return;
    if (_i2s.txChan()) {
      i2s_channel_enable(_i2s.txChan());
      _i2sActive = true;
      // ~55 ms silence so MAX98357A fully unmutes (t_ON ~25-30ms) BEFORE first syllable!
      uint16_t preFrames = (uint16_t)((_curRate * 55UL) / 1000UL);
      flushSilence(preFrames < 512 ? 512 : preFrames);
    }
  }

  void sleepI2s() {
    if (!_i2sOk || !_i2sActive) return;
    // Drain full ESP32 I2S DMA ring (~260 ms) BEFORE stopping clocks -> ZERO clipped phrase endings!
    uint16_t drainFrames = (uint16_t)((_curRate * 260UL) / 1000UL);
    flushSilence(drainFrames < 2048 ? 2048 : drainFrames);
    if (_i2s.txChan()) {
      i2s_channel_disable(_i2s.txChan()); // Stops BCLK/LRC -> MAX98357A enters dead-silent hardware sleep!
      _i2sActive = false;
    }
  }

  bool ensureRate(uint32_t rate) {
    if (!_i2sOk) return false;
    if (rate < 8000 || rate > 48000) return false;
    wakeI2s();
    if (rate == _curRate) return true;
    if (_i2s.configureTX(rate, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO)) {
      _curRate = rate;
      _i2sActive = true;
      return true;
    }
    return false;
  }

  void flushSilence(uint16_t frames = 128) {
    if (!_i2sOk || !_i2sActive) return;
    int16_t zeros[128] = { 0 };
    uint16_t rem = frames;
    while (rem > 0) {
      uint16_t n = rem > 64 ? 64 : rem;
      _i2s.write((const uint8_t*)zeros, n * 4);
      rem -= n;
    }
  }

  void scanDirLocked(const char* dirPath) {
    File dir = SD.open(dirPath);
    if (!dir || !dir.isDirectory()) return;
    File entry = dir.openNextFile();
    while (entry && _wavCount < MAX_WAV_LIST) {
      if (!entry.isDirectory()) {
        String name = String(entry.name());
        String lower = name;
        lower.toLowerCase();
        if (lower.endsWith(".wav") && !lower.startsWith("/_")) {
          if (!name.startsWith("/")) {
            if (strcmp(dirPath, "/") == 0) name = "/" + name;
            else name = String(dirPath) + "/" + name;
          }
          _wavPaths[_wavCount] = name;
          _wavSizes[_wavCount] = (uint32_t)entry.size();
          _wavCount++;
        }
      }
      entry.close();
      entry = dir.openNextFile();
    }
    dir.close();
  }

  void scanWavFilesLocked() {
    _wavCount = 0;
    scanDirLocked("/");
    if (SD.exists("/bender")) scanDirLocked("/bender");
    if (SD.exists("/wav"))    scanDirLocked("/wav");
    // Simple alphabetical sort so files are nicely grouped in the Web UI
    for (uint8_t i = 0; i + 1 < _wavCount; i++) {
      for (uint8_t j = i + 1; j < _wavCount; j++) {
        if (_wavPaths[j].compareTo(_wavPaths[i]) < 0) {
          String tp = _wavPaths[i]; _wavPaths[i] = _wavPaths[j]; _wavPaths[j] = tp;
          uint32_t ts = _wavSizes[i]; _wavSizes[i] = _wavSizes[j]; _wavSizes[j] = ts;
        }
      }
    }
  }

  // Stream any 8-bit or 16-bit, Mono or Stereo PCM WAV file from MicroSD
  bool streamWavFile(const char* path) {
    if (!_i2sOk || !_sdOk || !path || _uploadActive) return false;
    if (!_sdMutex || xSemaphoreTake(_sdMutex, pdMS_TO_TICKS(300)) != pdTRUE) return false;

    File f = SD.open(path, FILE_READ);
    if (!f || f.isDirectory()) {
      if (f) f.close();
      xSemaphoreGive(_sdMutex);
      return false;
    }

    // Parse RIFF/WAVE header cleanly (handles extra JUNK/LIST/INFO chunks!)
    uint8_t hdr[12];
    if (f.read(hdr, 12) != 12 || memcmp(hdr, "RIFF", 4) != 0 || memcmp(hdr + 8, "WAVE", 4) != 0) {
      Serial.printf("[AUDIO] Invalid WAV header: %s\n", path);
      f.close();
      xSemaphoreGive(_sdMutex);
      return false;
    }

    uint16_t audioFmt = 0, numCh = 0, bitsPerSample = 0;
    uint32_t sampleRate = 0, dataBytes = 0;
    bool foundFmt = false, foundData = false;

    while (f.available() >= 8) {
      uint8_t chdr[8];
      if (f.read(chdr, 8) != 8) break;
      uint32_t chunkSz = (uint32_t)chdr[4] | ((uint32_t)chdr[5] << 8) |
                         ((uint32_t)chdr[6] << 16) | ((uint32_t)chdr[7] << 24);
      if (memcmp(chdr, "fmt ", 4) == 0 && chunkSz >= 16) {
        uint8_t fmt[16];
        if (f.read(fmt, 16) != 16) break;
        audioFmt      = fmt[0] | (fmt[1] << 8);
        numCh         = fmt[2] | (fmt[3] << 8);
        sampleRate    = (uint32_t)fmt[4] | ((uint32_t)fmt[5] << 8) |
                        ((uint32_t)fmt[6] << 16) | ((uint32_t)fmt[7] << 24);
        bitsPerSample = fmt[14] | (fmt[15] << 8);
        if (chunkSz > 16) f.seek(f.position() + (chunkSz - 16));
        foundFmt = true;
      } else if (memcmp(chdr, "data", 4) == 0) {
        dataBytes = chunkSz;
        foundData = true;
        break;
      } else {
        // Skip unknown chunk (pad odd sizes to word boundary)
        f.seek(f.position() + chunkSz + (chunkSz & 1));
      }
    }

    if (!foundFmt || !foundData || audioFmt != 1 || (numCh != 1 && numCh != 2) ||
        (bitsPerSample != 8 && bitsPerSample != 16) || sampleRate < 8000 || sampleRate > 48000) {
      Serial.printf("[AUDIO] Unsupported WAV '%s' (fmt=%u ch=%u bits=%u rate=%lu)\n",
                    path, audioFmt, numCh, bitsPerSample, (unsigned long)sampleRate);
      f.close();
      xSemaphoreGive(_sdMutex);
      return false;
    }

    if (!ensureRate(sampleRate)) {
      f.close();
      xSemaphoreGive(_sdMutex);
      return false;
    }

    Serial.printf("[AUDIO] Playing WAV: %s (%lu Hz, %u-bit, %s, %lu B)\n",
                  path, (unsigned long)sampleRate, bitsPerSample,
                  numCh == 1 ? "mono" : "stereo", (unsigned long)dataBytes);

    _playing = true;
    syncStateTelemetry();

    uint8_t  rawBuf[512];
    int16_t  outBuf[512]; // 256 stereo frames = 1024 bytes
    uint32_t remaining = dataBytes;
    uint16_t bytesPerFrame = numCh * (bitsPerSample / 8);

    while (remaining > 0 && !_stopReq && f.available()) {
      int32_t gainQ8 = (int32_t)(getVolumeGain() * 256.0f + 0.5f);
      uint32_t maxFrames = 256;
      uint32_t toRead = maxFrames * bytesPerFrame;
      if (toRead > sizeof(rawBuf)) toRead = (sizeof(rawBuf) / bytesPerFrame) * bytesPerFrame;
      if (toRead > remaining) toRead = remaining;

      size_t got = f.read(rawBuf, toRead);
      if (got == 0) break;
      remaining -= got;

      size_t frames = got / bytesPerFrame;
      uint32_t peakChunk = 0;
      if (bitsPerSample == 16 && numCh == 1) {
        const int16_t* s = (const int16_t*)rawBuf;
        for (size_t i = 0; i < frames; i++) {
          int16_t v = applyGainSoftClip(s[i], gainQ8);
          uint32_t av = (v < 0) ? (uint32_t)(-v) : (uint32_t)v;
          if (av > peakChunk) peakChunk = av;
          outBuf[i * 2]     = v;
          outBuf[i * 2 + 1] = v;
        }
      } else if (bitsPerSample == 16 && numCh == 2) {
        const int16_t* s = (const int16_t*)rawBuf;
        for (size_t i = 0; i < frames; i++) {
          int16_t vl = applyGainSoftClip(s[i * 2],     gainQ8);
          int16_t vr = applyGainSoftClip(s[i * 2 + 1], gainQ8);
          uint32_t av = (vl < 0) ? (uint32_t)(-vl) : (uint32_t)vl;
          if (av > peakChunk) peakChunk = av;
          outBuf[i * 2]     = vl;
          outBuf[i * 2 + 1] = vr;
        }
      } else if (bitsPerSample == 8 && numCh == 1) {
        for (size_t i = 0; i < frames; i++) {
          int16_t s16 = (int16_t)(((int16_t)rawBuf[i] - 128) * 256);
          int16_t v = applyGainSoftClip(s16, gainQ8);
          uint32_t av = (v < 0) ? (uint32_t)(-v) : (uint32_t)v;
          if (av > peakChunk) peakChunk = av;
          outBuf[i * 2]     = v;
          outBuf[i * 2 + 1] = v;
        }
      } else { // 8-bit stereo
        for (size_t i = 0; i < frames; i++) {
          int16_t vl = applyGainSoftClip((int16_t)(((int16_t)rawBuf[i * 2]     - 128) * 256), gainQ8);
          int16_t vr = applyGainSoftClip((int16_t)(((int16_t)rawBuf[i * 2 + 1] - 128) * 256), gainQ8);
          uint32_t av = (vl < 0) ? (uint32_t)(-vl) : (uint32_t)vl;
          if (av > peakChunk) peakChunk = av;
          outBuf[i * 2]     = vl;
          outBuf[i * 2 + 1] = vr;
        }
      }

      // Feed live audio energy [0..1] to the Audio-Reactive Equalizer!
      float lvl = (float)peakChunk / 28000.0f;
      if (lvl > 1.0f) lvl = 1.0f;
      gState.audioLiveLevel = gState.audioLiveLevel * 0.35f + lvl * 0.65f;

      _i2s.write((const uint8_t*)outBuf, frames * 4);
    }

    f.close();
    xSemaphoreGive(_sdMutex);
    gState.audioLiveLevel = 0.0f;
    if (!_stopReq) {
      sleepI2s();
    }
    _playing = false;
    syncStateTelemetry();
    return true;
  }

  // Synthesize a clean tone/sweep/noise burst directly to MAX98357A I2S
  void synthSegment(float fStart, float fEnd, uint16_t durMs, uint8_t wave, float amp = 0.7f) {
    if (!_i2sOk || _stopReq || durMs == 0) return;
    ensureRate(22050);
    const uint32_t sr = 22050;
    const uint32_t total = (uint32_t)durMs * sr / 1000UL;
    int16_t buf[256]; // 128 stereo frames
    float phase = 0.0f;
    uint32_t rng = esp_random() | 1U;
    uint32_t idx = 0;

    while (idx < total && !_stopReq) {
      float gain = getVolumeGain() * amp;
      uint32_t chunk = total - idx;
      if (chunk > 128) chunk = 128;

      for (uint32_t i = 0; i < chunk; i++) {
        float t = (float)(idx + i) / (float)total;
        float freq = fStart + (fEnd - fStart) * t;
        // Smooth anti-click attack/release envelope
        float env = 1.0f;
        if (t < 0.06f) env = t / 0.06f;
        else if (t > 0.85f) env = (1.0f - t) / 0.15f;

        phase += 2.0f * 3.14159265f * freq / (float)sr;
        if (phase > 6.2831853f) phase -= 6.2831853f;

        float s = 0.0f;
        if (wave == 0) {          // Sine
          s = sinf(phase);
        } else if (wave == 1) {   // Soft square / robot metallic
          s = (sinf(phase) >= 0.0f ? 0.7f : -0.7f) + 0.3f * sinf(phase * 2.0f);
        } else if (wave == 2) {   // Sawtooth / buzzer
          s = (phase / 3.14159265f) - 1.0f;
        } else {                  // Electric zap / crackle noise + buzz
          rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
          float n = ((int32_t)(rng & 0xFFFF) - 32768) / 32768.0f;
          s = 0.55f * n + 0.45f * (sinf(phase) >= 0.0f ? 1.0f : -1.0f);
        }

        float outS = tanhf(s * env * gain * 0.85f);
        int16_t v = (int16_t)(outS * 31000.0f);
        buf[i * 2]     = v;
        buf[i * 2 + 1] = v;
      }
      _i2s.write((const uint8_t*)buf, chunk * 4);
      idx += chunk;
    }
  }

  void synthPause(uint16_t durMs) {
    if (!_i2sOk || _stopReq || durMs == 0) return;
    uint32_t frames = (uint32_t)durMs * _curRate / 1000UL;
    flushSilence((uint16_t)(frames > 20000 ? 20000 : frames));
  }

  void playBuiltInSynth(const char* ev) {
    if (!_i2sOk || getVolumeGain() <= 0.001f) return;
    _playing = true;
    syncStateTelemetry();

    if (strcmp(ev, "boot") == 0) {
      // Futurama-style metallic startup chime
      synthSegment(523.25f, 523.25f, 95, 1, 0.55f);
      synthPause(25);
      synthSegment(659.25f, 659.25f, 95, 1, 0.60f);
      synthPause(25);
      synthSegment(783.99f, 1046.5f, 190, 0, 0.70f);
    } else if (strcmp(ev, "test") == 0) {
      // Speaker diagnostic melody (C5-E5-G5-C6)
      Serial.println("[AUDIO] Playing MAX98357A speaker test melody...");
      synthSegment(523.25f, 523.25f, 130, 0, 0.70f);
      synthPause(30);
      synthSegment(659.25f, 659.25f, 130, 0, 0.70f);
      synthPause(30);
      synthSegment(783.99f, 783.99f, 130, 0, 0.70f);
      synthPause(30);
      synthSegment(1046.50f, 1046.50f, 260, 0, 0.75f);
    } else if (strcmp(ev, "antenna_shock") == 0) {
      // Electric shock zap + angry metallic drop!
      synthSegment(140.0f, 90.0f, 140, 3, 0.85f);
      synthPause(30);
      synthSegment(220.0f, 75.0f, 210, 3, 0.85f);
      synthPause(40);
      synthSegment(190.0f, 95.0f, 220, 2, 0.65f);
    } else if (strcmp(ev, "terminator") == 0) {
      synthSegment(1200.0f, 1200.0f, 70, 0, 0.55f);
      synthPause(55);
      synthSegment(1600.0f, 1600.0f, 110, 0, 0.60f);
    } else if (strcmp(ev, "money") == 0) {
      synthSegment(1318.5f, 1318.5f, 80, 0, 0.65f);
      synthPause(20);
      synthSegment(2093.0f, 2093.0f, 220, 0, 0.70f);
    } else if (strcmp(ev, "angry") == 0) {
      synthSegment(180.0f, 105.0f, 220, 2, 0.65f);
    } else if (strcmp(ev, "fire") == 0) {
      synthSegment(900.0f, 240.0f, 160, 3, 0.50f);
    } else if (strcmp(ev, "shocked") == 0) {
      synthSegment(360.0f, 1180.0f, 170, 0, 0.65f);
    } else if (strcmp(ev, "hypno") == 0) {
      synthSegment(110.0f, 155.0f, 160, 2, 0.55f);
      synthSegment(155.0f, 110.0f, 160, 2, 0.55f);
    } else if (strcmp(ev, "sleep") == 0) {
      synthSegment(260.0f, 170.0f, 280, 0, 0.45f);
    } else if (strcmp(ev, "love") == 0) {
      synthSegment(440.0f, 587.3f, 120, 0, 0.60f);
      synthPause(45);
      synthSegment(587.3f, 880.0f, 200, 0, 0.65f);
    } else if (strcmp(ev, "glitch") == 0) {
      synthSegment(240.0f, 90.0f, 110, 3, 0.75f);
      synthPause(30);
      synthSegment(160.0f, 65.0f, 160, 3, 0.75f);
    } else {
      // Crisp robot UI chirp fallback
      synthSegment(580.0f, 880.0f, 120, 0, 0.55f);
    }

    sleepI2s();
    _playing = false;
    syncStateTelemetry();
  }

  // Full end-to-end hardware test: MicroSD write/read + write real WAV to SD + stream it to MAX98357A!
  void runHardwareDiagnostic() {
    Serial.println("\n========== [DIAGNOSTICO AUDIO + MICROSD] ==========");
    Serial.printf("[1/3] MAX98357A I2S: %s (BCLK=%d LRC=%d DIN=%d)\n",
                  _i2sOk ? "OK" : "FALHOU", PIN_I2S_BCLK, PIN_I2S_LRC, PIN_I2S_DIN);

    if (!_sdOk) mountSD();

    if (!_sdOk) {
      Serial.println("[2/3] MicroSD: NAO DETECTADO!");
      Serial.println("      Confira: VCC no 5V (se modulo com regulador) ou 3V3, GND, SCK=14, MOSI=13, MISO=16, CS=17 e cartao FAT32.");
      Serial.println("[3/3] Tocando melodia sintetica direta no MAX98357A para testar amplificador + falante...");
      _stopReq = false;
      playBuiltInSynth("test");
      Serial.println("===================================================\n");
      return;
    }

    Serial.printf("[2/3] MicroSD OK! Tipo=%s | Tamanho=%lu MB | WAVs encontrados=%u\n",
                  cardTypeName(_sdCardType), (unsigned long)_sdSizeMB, _wavCount);

    // List existing files on root
    if (xSemaphoreTake(_sdMutex, pdMS_TO_TICKS(500)) == pdTRUE) {
      File root = SD.open("/");
      if (root) {
        int shown = 0;
        File e = root.openNextFile();
        while (e && shown < 15) {
          Serial.printf("      - %s (%lu bytes)\n", e.name(), (unsigned long)e.size());
          shown++;
          e.close();
          e = root.openNextFile();
        }
        root.close();
      }

      // Generate a real 0.8s 16-bit 22050 Hz PCM WAV file on SD card to test Write + Read + Stream!
      const char* tmpWav = "/_bender_hwtest.wav";
      const uint32_t sr = 22050;
      const uint32_t nSamples = sr * 8 / 10; // 0.8s
      const uint32_t dataBytes = nSamples * 2;
      const uint32_t riffSize = 36 + dataBytes;

      File wf = SD.open(tmpWav, FILE_WRITE);
      bool wroteOk = false;
      if (wf) {
        uint8_t h[44] = {
          'R','I','F','F',
          (uint8_t)(riffSize), (uint8_t)(riffSize >> 8), (uint8_t)(riffSize >> 16), (uint8_t)(riffSize >> 24),
          'W','A','V','E', 'f','m','t',' ',
          16,0,0,0, 1,0, 1,0,
          (uint8_t)(sr), (uint8_t)(sr >> 8), (uint8_t)(sr >> 16), (uint8_t)(sr >> 24),
          (uint8_t)(sr*2), (uint8_t)((sr*2) >> 8), (uint8_t)((sr*2) >> 16), (uint8_t)((sr*2) >> 24),
          2,0, 16,0,
          'd','a','t','a',
          (uint8_t)(dataBytes), (uint8_t)(dataBytes >> 8), (uint8_t)(dataBytes >> 16), (uint8_t)(dataBytes >> 24)
        };
        wf.write(h, 44);
        int16_t chunk[256];
        const float notes[4] = { 523.25f, 659.25f, 783.99f, 1046.50f };
        float phase = 0.0f;
        uint32_t done = 0;
        while (done < nSamples) {
          uint32_t n = (nSamples - done > 256) ? 256 : (nSamples - done);
          for (uint32_t i = 0; i < n; i++) {
            uint32_t idx = done + i;
            int noteIdx = (idx * 4) / nSamples;
            if (noteIdx > 3) noteIdx = 3;
            float f = notes[noteIdx];
            phase += 2.0f * 3.14159265f * f / (float)sr;
            if (phase > 6.2831853f) phase -= 6.2831853f;
            float localT = (float)((idx * 4) % nSamples) / (float)nSamples;
            float env = (localT < 0.08f) ? (localT / 0.08f) : ((localT > 0.85f) ? (1.0f - localT) / 0.15f : 1.0f);
            chunk[i] = (int16_t)(sinf(phase) * env * 22000.0f);
          }
          wf.write((const uint8_t*)chunk, n * 2);
          done += n;
        }
        wf.close();
        wroteOk = SD.exists(tmpWav);
      }
      xSemaphoreGive(_sdMutex);

      if (wroteOk) {
        Serial.println("[3/3] Gravacao WAV no MicroSD OK! Reproduzindo WAV do MicroSD -> MAX98357A...");
        _stopReq = false;
        bool played = streamWavFile(tmpWav);
        if (xSemaphoreTake(_sdMutex, pdMS_TO_TICKS(300)) == pdTRUE) {
          SD.remove(tmpWav);
          xSemaphoreGive(_sdMutex);
        }
        Serial.printf("      Resultado SD -> I2S WAV: %s!\n", played ? "SUCESSO TOTAL" : "ERRO NA LEITURA");
      } else {
        Serial.println("[3/3] FALHA ao gravar arquivo de teste no MicroSD (cartao protegido contra gravacao ou erro SPI)!");
      }
    }
    Serial.println("===================================================\n");
  }

  // Match multi-phrase variants: <ev>.wav, <ev>_1.wav, <ev>_2.wav, <ev>2.wav, etc. (random without immediate repeat!)
  bool pickMatchingWav(const char* ev, String& outPath) {
    if (!_sdOk || _wavCount == 0 || !ev) return false;
    String prefix = String(ev);
    prefix.toLowerCase();
    int pLen = prefix.length();

    uint8_t matches[MAX_WAV_LIST];
    uint8_t mCount = 0;

    if (_sdMutex && xSemaphoreTake(_sdMutex, pdMS_TO_TICKS(150)) == pdTRUE) {
      for (uint8_t i = 0; i < _wavCount; i++) {
        String p = _wavPaths[i];
        int slash = p.lastIndexOf('/');
        String base = (slash >= 0) ? p.substring(slash + 1) : p;
        base.toLowerCase();
        if (!base.endsWith(".wav")) continue;
        String stem = base.substring(0, base.length() - 4);
        if (stem == prefix) {
          matches[mCount++] = i;
        } else if (stem.startsWith(prefix) && (int)stem.length() > pLen) {
          char nextC = stem.charAt(pLen);
          if (nextC == '_' || nextC == '-' || (nextC >= '0' && nextC <= '9')) {
            matches[mCount++] = i;
          }
        }
      }

      if (mCount > 0) {
        uint8_t pickIdx = matches[esp_random() % mCount];
        if (mCount > 1 && _wavPaths[pickIdx] == _lastPlayedPath) {
          pickIdx = matches[(esp_random() % (mCount - 1) + 1) % mCount];
          if (_wavPaths[pickIdx] == _lastPlayedPath) {
            for (uint8_t k = 0; k < mCount; k++) {
              if (_wavPaths[matches[k]] != _lastPlayedPath) { pickIdx = matches[k]; break; }
            }
          }
        }
        outPath = _wavPaths[pickIdx];
        _lastPlayedPath = outPath;
      }
      xSemaphoreGive(_sdMutex);
    }
    return mCount > 0;
  }

  void handleRandom() {
    String chosen = "";
    if (_sdOk && _wavCount > 0 && _sdMutex && xSemaphoreTake(_sdMutex, pdMS_TO_TICKS(150)) == pdTRUE) {
      uint8_t pool[MAX_WAV_LIST];
      uint8_t cnt = 0;
      for (uint8_t i = 0; i < _wavCount; i++) {
        String low = _wavPaths[i]; low.toLowerCase();
        if (_wavCount > 1 && low.indexOf("/boot") >= 0) continue;
        pool[cnt++] = i;
      }
      if (cnt == 0) { pool[0] = 0; cnt = 1; }
      uint8_t idx = pool[esp_random() % cnt];
      if (cnt > 1 && _wavPaths[idx] == _lastPlayedPath) {
        for (uint8_t k = 0; k < cnt; k++) {
          if (_wavPaths[pool[k]] != _lastPlayedPath) { idx = pool[k]; break; }
        }
      }
      chosen = _wavPaths[idx];
      _lastPlayedPath = chosen;
      xSemaphoreGive(_sdMutex);
    }
    if (chosen.length() > 0) {
      streamWavFile(chosen.c_str());
    } else {
      playBuiltInSynth("test");
    }
  }

  void handleEvent(const char* ev) {
    // 1. Check multi-phrase variants on SD (/bender/<ev>.wav, <ev>_1.wav, <ev>_2.wav, /<ev>*.wav)
    if (_sdOk && strcmp(ev, "test") != 0) {
      String chosen;
      if (pickMatchingWav(ev, chosen)) {
        streamWavFile(chosen.c_str());
        return;
      }
      // Fallback direct path check in case SD was updated without rescan
      String p1 = String("/bender/") + ev + ".wav";
      String p2 = String("/") + ev + ".wav";
      bool has1 = false, has2 = false;
      if (_sdMutex && xSemaphoreTake(_sdMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        has1 = SD.exists(p1);
        if (!has1) has2 = SD.exists(p2);
        xSemaphoreGive(_sdMutex);
      }
      if (has1) { streamWavFile(p1.c_str()); return; }
      if (has2) { streamWavFile(p2.c_str()); return; }
    }
    // 2. Fallback: crisp built-in procedural Bender sound effect!
    playBuiltInSynth(ev);
  }

  static void audioTaskThunk(void* pv) {
    ((BenderAudioSD*)pv)->audioLoop();
  }

  void audioLoop() {
    for (;;) {
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(50));
      if (_uploadActive) {
        if (_i2sActive) sleepI2s();
        continue;
      }

      AudioCmd cmd = { 0, "" };
      if (xSemaphoreTake(_cmdMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        cmd = _pendingCmd;
        _pendingCmd.type = 0;
        _stopReq = false;
        xSemaphoreGive(_cmdMutex);
      }

      if (cmd.type == 1) {
        handleEvent(cmd.arg);
      } else if (cmd.type == 2) {
        streamWavFile(cmd.arg);
      } else if (cmd.type == 3) {
        sleepI2s();
      } else if (cmd.type == 4) {
        runHardwareDiagnostic();
      } else if (cmd.type == 5) {
        handleRandom();
      }
    }
  }
};

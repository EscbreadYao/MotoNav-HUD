#pragma once
#include <Arduino.h>

// USB CDC (HWCDC) screen mirror: streams RLE-compressed 466x466 RGB565 frames ("MNF1") on demand.
namespace UsbScreenMirror {

static constexpr uint16_t Width = LCD_WIDTH;
static constexpr uint16_t Height = LCD_HEIGHT;
static constexpr size_t Pixels = (size_t)Width * Height;

static volatile bool enabled = false;
static volatile bool frameDirty = false;
static uint32_t lastPingMs = 0;
static const uint16_t *pendingFb = nullptr;

static size_t measureRle16(const uint16_t *src, size_t count) {
  size_t out = 0, i = 0;
  while (i < count) {
    uint16_t v = src[i];
    size_t run = 1;
    while (i + run < count && run < 128 && src[i + run] == v) run++;
    if (run >= 2) {
      out += 3;
      i += run;
    } else {
      i++;
      size_t lit = 1;
      while (i < count && lit < 128) {
        if (i + 1 < count && src[i] == src[i + 1]) break;
        i++;
        lit++;
      }
      out += 1 + lit * 2;
    }
  }
  return out;
}

static void streamRle16(const uint16_t *src) {
  if (!src || !enabled) return;
  const uint32_t payloadLen = (uint32_t)measureRle16(src, Pixels);
  uint8_t hdr[12] = {
    'M', 'N', 'F', '1',
    (uint8_t)(Width & 0xFF), (uint8_t)(Width >> 8),
    (uint8_t)(Height & 0xFF), (uint8_t)(Height >> 8),
    (uint8_t)(payloadLen & 0xFF),
    (uint8_t)((payloadLen >> 8) & 0xFF),
    (uint8_t)((payloadLen >> 16) & 0xFF),
    (uint8_t)((payloadLen >> 24) & 0xFF)
  };
  Serial.setTxTimeoutMs(25);
  Serial.write(hdr, sizeof(hdr));

  uint8_t chunk[260];
  size_t i = 0;
  while (i < Pixels && enabled) {
    uint16_t v = src[i];
    size_t run = 1;
    while (i + run < Pixels && run < 128 && src[i + run] == v) run++;
    if (run >= 2) {
      chunk[0] = (uint8_t)(run - 1);
      chunk[1] = (uint8_t)(v & 0xFF);
      chunk[2] = (uint8_t)(v >> 8);
      if (Serial.write(chunk, 3) != 3) break;
      i += run;
    } else {
      size_t litStart = i++;
      size_t lit = 1;
      while (i < Pixels && lit < 128) {
        if (i + 1 < Pixels && src[i] == src[i + 1]) break;
        i++;
        lit++;
      }
      chunk[0] = (uint8_t)(127 + lit);
      size_t out = 1;
      for (size_t k = 0; k < lit; k++) {
        uint16_t p = src[litStart + k];
        chunk[out++] = (uint8_t)(p & 0xFF);
        chunk[out++] = (uint8_t)(p >> 8);
      }
      if (Serial.write(chunk, out) != out) break;
    }
  }
  Serial.setTxTimeoutMs(0);
}

static void pollSerial() {
  static char cmdBuf[32];
  static uint8_t cmdLen = 0;
  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == '\r' || c == '\n') {
      if (cmdLen > 0) {
        cmdBuf[cmdLen] = '\0';
        if (strcmp(cmdBuf, "MIRROR:1") == 0) {
          enabled = true;
          lastPingMs = millis();
          if (gfx && gfx->getFramebuffer()) {
            pendingFb = gfx->getFramebuffer();
            frameDirty = true;
          }
        } else if (strcmp(cmdBuf, "MIRROR:0") == 0) {
          enabled = false;
          frameDirty = false;
        }
        cmdLen = 0;
      }
    } else if (cmdLen + 1 < sizeof(cmdBuf)) {
      cmdBuf[cmdLen++] = c;
    }
  }
  if (enabled && (millis() - lastPingMs > 6000)) {
    enabled = false;
    frameDirty = false;
  }
  if (enabled && frameDirty && pendingFb) {
    const uint16_t *fb = pendingFb;
    frameDirty = false;
    streamRle16(fb);
  }
}

static inline void capture(const uint16_t *fb) {
  if (!enabled || !fb) return;
  pendingFb = fb;
  frameDirty = true;
}

} // namespace UsbScreenMirror

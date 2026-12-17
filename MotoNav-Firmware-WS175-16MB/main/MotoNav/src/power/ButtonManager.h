#pragma once
// 实体按键管理（Waveshare ESP32-S3-Touch-AMOLED-1.75）：
// BOOT (GPIO 0)：短按息屏/亮屏，长按 3 秒安全关机
bool screenAsleep = false;
static bool bootWasLow = false;
static unsigned long bootLowAt = 0;

void buttonInit() {
  pinMode(0, INPUT_PULLUP);
  bootWasLow = (digitalRead(0) == LOW);
  bootLowAt = millis();
}

void setScreenAsleep(bool sleep) {
  if (sleep == screenAsleep) return;
  screenAsleep = sleep;
  if (screenAsleep) {
    if (flushDone && xSemaphoreTake(flushDone, pdMS_TO_TICKS(500)) == pdTRUE) {
      xSemaphoreGive(flushDone);
    }
    panel->setBrightness(0);
    panel->displayOff();
    needFlush = false;
    frameIsMap = false;
    Serial.println("BTN key: screen OFF");
  } else {
    panel->displayOn();
    panel->setBrightness(255);
    idlePowerOffReset(&idlePowerOffTimer, millis());
    renderPage(page, wxDetail);
    needFlush = true;
    frameIsMap = false;
    Serial.println("BTN key: screen ON");
  }
}

void buttonTick() {
  unsigned long now = millis();
  bool low = (digitalRead(0) == LOW);
  if (low && !bootWasLow) {
    bootWasLow = true;
    bootLowAt = now;
  } else if (low && bootWasLow && (now - bootLowAt >= 3000)) {
    bootWasLow = false;
    Serial.println("BTN held 3s: shutting down");
    idlePowerOffShutdown();
  } else if (!low && bootWasLow) {
    bootWasLow = false;
    unsigned long held = now - bootLowAt;
    if (held >= 35 && held < 3000) {
      setScreenAsleep(!screenAsleep);
    }
  }
}

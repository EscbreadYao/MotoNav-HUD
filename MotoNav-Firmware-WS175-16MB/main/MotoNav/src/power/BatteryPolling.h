#pragma once
// 电量轮询：刷新 HUD 状态栏 / 待机表盘，并上报手机。
extern bool onWaitScreen;
unsigned long batSentAt = 0;

void batPoll() {
  if (!pmuOK) return;
  unsigned long now = millis();
  if (batAt && now - batAt < 5000) return;
  batAt = now;

  int st1 = pmuRead(0x00);
  int st2 = pmuRead(0x01);
  if (st1 < 0 || st2 < 0) return;

  bool usb = (st1 & (1 << 5)) != 0;
  bool present = (st1 & (1 << 3)) != 0;
  bool chg = present && (((st2 >> 5) & 0x03) == 1);

  int vh = pmuRead(0x34), vl = pmuRead(0x35);
  if (vh >= 0 && vl >= 0) batMv = ((vh & 0x3F) << 8) | vl;
  int soc = present ? pmuRead(0xA4) : -1;
  int pct = (soc >= 0 && soc <= 100) ? soc : -1;
  if (pct < 0 && batPct >= 0) pct = batPct;

  bool changed = pct != batPct || chg != batChg || usb != usbIn;
  batPct = pct; batChg = chg; usbIn = usb;
  if (changed) {
    if (onWaitScreen) drawHomeBattery();
    else if (inNav) navDirty = true;
  }
  if (changed || now - batSentAt > 60000) {
    batSentAt = now;
    pendingBat = "V," + String(batPct) + "," + String(batChg ? 1 : 0) + "," + String(usbIn ? 1 : 0) + "," + String(batMv);
  }
}

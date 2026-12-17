#pragma once
// Waveshare ESP32-S3-Touch-AMOLED-1.75 (AXP2101 0x34) 电量与充电状态轮询
String pendingStat2 = "";

void batPoll() {
  if (!pmuOK) return;
  unsigned long now = millis();
  if (batAt && now - batAt < 5000) return;
  batAt = now;
  int st1 = pmuRead(0x00);  // bit5: VBUS_GOOD, bit3: BAT_PRESENT
  int st2 = pmuRead(0x01);  // bits[6:5]: 01=充电, 10=放电
  if (st1 < 0 || st2 < 0) return;

  bool usb = (st1 & (1 << 5)) != 0;
  bool present = (st1 & (1 << 3)) != 0;
  bool chg = present && (((st2 >> 5) & 0x03) == 1);

  int vh = pmuRead(0x34), vl = pmuRead(0x35);
  if (vh >= 0 && vl >= 0) {
    batMv = ((vh & 0x3F) << 8) | (vl & 0xFF);
  }
  int soc = present ? pmuRead(0xA4) : -1;
  int pct = (soc >= 0 && soc <= 100) ? soc : -1;

  static int missCnt = 0;
  if (pct < 0) {
    if (batPct >= 0 && ++missCnt < 3) { pct = batPct; present = true; }
  } else {
    missCnt = 0;
  }

  bool changed = pct != batPct || chg != batChg || usb != usbIn;
  batPct = pct; batChg = chg; usbIn = usb;
  if (mediaHid && changed && pct >= 0) mediaHid->setBatteryLevel((uint8_t)constrain(pct, 0, 100));
  if (changed) {
    if (onWaitScreen && page == 0 && !sliding) drawHomeBattery();
    else if (inNav) navDirty = true;
  }
  if (changed || now - batSentAt > 60000) {
    batSentAt = now;
    pendingBat = "V," + String(batPct) + "," + String(batChg ? 1 : 0) + "," + String(usbIn ? 1 : 0) + "," + String(batMv);
  }
}

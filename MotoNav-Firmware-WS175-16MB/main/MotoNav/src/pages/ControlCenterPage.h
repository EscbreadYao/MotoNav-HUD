#pragma once
// 圆屏本地快捷控制中心（全中文平滑字体，page = 3，首页上滑进入、下滑返回）。
bool ctrlDirty = false;
unsigned long ctrlCalibAckUntil = 0;
unsigned long ctrlPowerConfirmUntil = 0;

static void drawCtrlIcon(int id, int cx, int cy, uint16_t col) {
  if (id == 0) {
    // 太阳（亮度）
    aaDisc(cx, cy, 8.5f, col);
    for (int i = 0; i < 8; ++i) {
      float a = i * (float)M_PI / 4.0f;
      float x0 = cx + cosf(a) * 12.5f, y0 = cy + sinf(a) * 12.5f;
      float x1 = cx + cosf(a) * 16.5f, y1 = cy + sinf(a) * 16.5f;
      gfx->drawLine((int)x0, (int)y0, (int)x1, (int)y1, col);
    }
  } else if (id == 1) {
    // 旋转环（重力旋屏）
    gfx->drawCircle(cx, cy, 13, col);
    gfx->drawCircle(cx, cy, 12, col);
    gfx->fillRect(cx + 4, cy - 15, 10, 10, 0x10A3);
    gfx->fillTriangle(cx + 12, cy - 11, cx + 4, cy - 14, cx + 10, cy - 4, col);
  } else if (id == 2) {
    // 十字准星（倾角归零）
    gfx->drawCircle(cx, cy, 12, col);
    gfx->drawFastHLine(cx - 17, cy, 35, col);
    gfx->drawFastVLine(cx, cy - 17, 35, col);
    aaDisc(cx, cy, 3.0f, col);
  } else {
    // 电源图标（一键关机）
    gfx->drawCircle(cx, cy + 1, 12, col);
    gfx->drawCircle(cx, cy + 1, 11, col);
    gfx->fillRect(cx - 5, cy - 14, 11, 12, 0x10A3);
    gfx->fillRect(cx - 2, cy - 14, 4, 14, col);
  }
}

void drawControlCenter() {
  gfx->fillScreen(C_BLACK);
  onWaitScreen = false;
  frameIsMap = false;

  // 顶部标题与圆屏电量状态（全中文）
  printCentered("控制中心", CX, 38, 4, C_WHITE);
  String batStr;
  if (batPct >= 0) {
    batStr = batChg ? ("充电中 " + String(batPct) + "%") : ("屏幕电量 " + String(batPct) + "%");
  } else {
    batStr = usbIn ? "外接供电" : "屏幕电量 --%";
  }
  uint16_t batCol = batChg ? C_CYAN : (batPct > 20 || batPct < 0 ? 0x87F4 : C_RED);
  printCentered(batStr, CX, 78, 2, batCol);

  unsigned long now = millis();
  bool calibAck = ctrlCalibAckUntil && (long)(now - ctrlCalibAckUntil) < 0;
  bool powerConfirm = ctrlPowerConfirmUntil && (long)(now - ctrlPowerConfirmUntil) < 0;

  // 2x2 磨砂暗色圆角大卡片（戴手套也能精准点击）
  const int cardW = 166, cardH = 104, gap = 12;
  const int xLeft = CX - cardW - gap / 2;
  const int xRight = CX + gap / 2;
  const int yTop = 110;
  const int yBot = yTop + cardH + gap;

  struct CardDef {
    int x, y;
    const char *title;
    String sub;
    uint16_t bg, border, accent;
    int icon;
  };
  CardDef cards[4] = {
    { xLeft,  yTop, "亮度",     String(localBrightnessPct) + "%",
      (uint16_t)0x10A3, (uint16_t)0x39E8, (uint16_t)C_YELLOW, 0 },
    { xRight, yTop, "重力旋屏", gravityRotOn ? "已开启" : "已关闭",
      (uint16_t)(gravityRotOn ? 0x09A6 : 0x10A3), (uint16_t)(gravityRotOn ? C_CYAN : 0x39E8), (uint16_t)(gravityRotOn ? C_CYAN : 0xAD75), 1 },
    { xLeft,  yBot, "垂直校准", calibAck ? "已校准" : (imuOK ? "设为正上" : "传感器未就绪"),
      (uint16_t)(calibAck ? 0x09A6 : 0x10A3), (uint16_t)(calibAck ? C_GREEN : 0x39E8), (uint16_t)(calibAck ? C_GREEN : 0x87F4), 2 },
    { xRight, yBot, powerConfirm ? "确认关机" : "一键关机", powerConfirm ? "再次点击关机" : "点击关机",
      (uint16_t)(powerConfirm ? 0x4800 : 0x10A3), (uint16_t)(powerConfirm ? C_RED : 0x39E8), (uint16_t)(powerConfirm ? C_RED : C_ORANGE), 3 }
  };

  for (int i = 0; i < 4; ++i) {
    const auto &c = cards[i];
    gfx->fillRoundRect(c.x, c.y, cardW, cardH, 20, c.bg);
    gfx->drawRoundRect(c.x, c.y, cardW, cardH, 20, c.border);
    int cx = c.x + cardW / 2;
    drawCtrlIcon(c.icon, cx, c.y + 26, c.accent);
    printCentered(c.title, cx, c.y + 48, 3, C_WHITE);
    printCentered(c.sub, cx, c.y + 78, 2, c.accent);
  }

  // 底部快捷胶囊：重力旋屏开启时保留方向微调；始终提供一键切换导航字体（3套等宽仪表字体）
  {
    const int bh = 36, by = 346;
    String fontLabel = String("字体:") + NavTypography::cnName();
    if (gravityRotOn) {
      const int bw = 96;
      gfx->fillRoundRect(CX - 154, by, bw, bh, 18, 0x10A3);
      gfx->drawRoundRect(CX - 154, by, bw, bh, 18, C_CYAN);
      printCentered("+90°", CX - 106, by + 8, 2, C_CYAN);

      gfx->fillRoundRect(CX - 50, by, 100, bh, 18, 0x10A3);
      gfx->drawRoundRect(CX - 50, by, 100, bh, 18, C_YELLOW);
      printCentered(NavTypography::cnName(), CX, by + 8, 2, C_YELLOW);

      gfx->fillRoundRect(CX + 58, by, bw, bh, 18, 0x10A3);
      gfx->drawRoundRect(CX + 58, by, bw, bh, 18, 0x39E8);
      printCentered("反转", CX + 106, by + 8, 2, C_WHITE);
    } else {
      const int bw = 200;
      gfx->fillRoundRect(CX - bw / 2, by, bw, bh, 18, 0x10A3);
      gfx->drawRoundRect(CX - bw / 2, by, bw, bh, 18, C_YELLOW);
      printCentered(fontLabel, CX, by + 8, 2, C_YELLOW);
    }
  }

  // 底部中文返回提示
  printCentered("向下滑动返回首页", CX, 398, 2, 0x7BEF);
  needFlush = true;
}

void controlCenterTap(int rawX, int rawY) {
  if (dragging || page != 3 || callOn || pairOn) return;
  float dx = rawX - CX, dy = rawY - CX;
  touchVectorToCanvas(dx, dy);
  int x = lroundf(CX + dx), y = lroundf(CX + dy);

  const int cardW = 166, cardH = 104, gap = 12;
  const int xLeft = CX - cardW - gap / 2;
  const int xRight = CX + gap / 2;
  const int yTop = 110;
  const int yBot = yTop + cardH + gap;

  auto hit = [&](int bx, int by) {
    return x >= bx && x <= bx + cardW && y >= by && y <= by + cardH;
  };

  if (y >= 340 && y <= 390) {
    ctrlPowerConfirmUntil = 0;
    if (gravityRotOn) {
      if (x < CX - 54) gravityStep90();
      else if (x > CX + 54) gravityToggleInvert();
      else NavTypography::cycleProfile();
    } else if (x >= CX - 110 && x <= CX + 110) {
      NavTypography::cycleProfile();
    }
    ctrlDirty = true;
    return;
  }

  if (hit(xLeft, yTop)) {
    ctrlPowerConfirmUntil = 0;
    cycleLocalBrightness();
    ctrlDirty = true;
  } else if (hit(xRight, yTop)) {
    ctrlPowerConfirmUntil = 0;
    setGravityRotation(!gravityRotOn);
    ctrlDirty = true;
  } else if (hit(xLeft, yBot)) {
    ctrlPowerConfirmUntil = 0;
    leanCalibrateZero();
    ctrlCalibAckUntil = millis() + 2000;
    ctrlDirty = true;
  } else if (hit(xRight, yBot)) {
    unsigned long now = millis();
    if (ctrlPowerConfirmUntil && (long)(now - ctrlPowerConfirmUntil) < 0) {
      ctrlPowerConfirmUntil = 0;
      idlePowerOffShutdown();
      return;
    }
    ctrlPowerConfirmUntil = now + 3500;
    ctrlDirty = true;
  }
}

void controlCenterTick() {
  if (page != 3 || callOn || pairOn || sliding) return;
  unsigned long now = millis();
  if (ctrlCalibAckUntil && (long)(now - ctrlCalibAckUntil) >= 0) {
    ctrlCalibAckUntil = 0;
    ctrlDirty = true;
  }
  if (ctrlPowerConfirmUntil && (long)(now - ctrlPowerConfirmUntil) >= 0) {
    ctrlPowerConfirmUntil = 0;
    ctrlDirty = true;
  }
  if (ctrlDirty) {
    ctrlDirty = false;
    drawControlCenter();
  }
}

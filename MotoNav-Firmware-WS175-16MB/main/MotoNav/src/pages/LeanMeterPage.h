#pragma once
// 压弯倾角仪 + G 值雷达表（全中文平滑字体，page = 4，首页下滑进入、上滑返回）。
unsigned long leanAckUntil = 0;
const char *leanAckText = nullptr;

static uint16_t leanColorForDeg(float absDeg) {
  if (absDeg >= 40.0f) return C_RED;
  if (absDeg >= 25.0f) return C_ORANGE;
  return C_CYAN;
}

void drawLeanMeter() {
  gfx->fillScreen(C_BLACK);
  onWaitScreen = false;
  frameIsMap = false;

  // 顶部外缘左右压弯倾角弧（以正上方 0° 为中心向左右展开，满偏 60°）
  const float rIn = 216.0f, rOut = 228.0f;
  // 底槽（左 60° 到 右 60°）
  fillRingBand(0.833f, 1.0f, rIn, rOut, 0x18E4);
  fillRingBand(0.0f, 0.167f, rIn, rOut, 0x18E4);

  float absDeg = fabsf(leanDeg);
  uint16_t leanCol = leanColorForDeg(absDeg);
  float frac = min(1.0f, absDeg / 60.0f) * 0.166f;
  if (frac > 0.004f) {
    if (leanDeg >= 0) {
      fillRingBand(0.0f, frac, rIn, rOut, leanCol);
    } else {
      fillRingBand(1.0f - frac, 1.0f, rIn, rOut, leanCol);
    }
  }
  // 顶部 0° 白色基准刻度
  gfx->fillRect(CX - 2, 4, 4, 16, C_WHITE);

  // 顶部标题
  printCentered("压弯倾角仪", CX, 38, 3, C_WHITE);

  if (!imuOK) {
    printCentered("传感器未就绪", CX, 200, 3, C_ORANGE);
    printCentered("向上滑动返回首页", CX, 396, 2, 0x7BEF);
    needFlush = true;
    return;
  }

  // 中央 G 值雷达同心圆（0.5G / 1.0G / 1.5G）
  const int rCy = 188;
  const int rMax = 88; // 1.5G 半径
  gfx->drawCircle(CX, rCy, rMax, 0x2945);
  gfx->drawCircle(CX, rCy, (rMax * 2) / 3, 0x2104);
  gfx->drawCircle(CX, rCy, rMax / 3, 0x18E3);
  gfx->drawFastHLine(CX - rMax, rCy, rMax * 2, 0x2104);
  gfx->drawFastVLine(CX, rCy - rMax, rMax * 2, 0x2104);

  // 实时 G 值红/青发光点
  float gx = constrain(gLat / 1.5f, -1.0f, 1.0f);
  float gy = constrain(gLon / 1.5f, -1.0f, 1.0f);
  float mag = sqrtf(gx * gx + gy * gy);
  if (mag > 1.0f) { gx /= mag; gy /= mag; }
  float dotX = CX + gx * (rMax - 6);
  float dotY = rCy + gy * (rMax - 6);
  aaDisc(dotX, dotY, 10.0f, 0x19A7);
  aaDisc(dotX, dotY, 5.5f, leanCol);

  // 中央超大平滑实时倾角数字
  char degBuf[16];
  snprintf(degBuf, sizeof(degBuf), "%d°", (int)lroundf(absDeg));
  printCentered(degBuf, CX, 152, 7, leanCol);

  const char *sideLabel = (absDeg < 1.5f) ? "直立" : (leanDeg < 0 ? "左倾" : "右倾");
  if (absDeg < 1.5f) {
    printCentered("水平", CX, 224, 2, 0x87F4);
  } else {
    printCentered(sideLabel, CX, 224, 2, leanCol);
  }

  // 最大左倾 / 最大右倾 / 实时 G 值卡片行
  char leftBuf[32], rightBuf[32], gBuf[64];
  snprintf(leftBuf, sizeof(leftBuf), "左倾 %d°", (int)lroundf(maxLeftDeg));
  snprintf(rightBuf, sizeof(rightBuf), "右倾 %d°", (int)lroundf(maxRightDeg));
  snprintf(gBuf, sizeof(gBuf), "实时 %.2fG · 最大 %.2fG", gTotal, gPeak);

  printCentered(leftBuf, CX - 96, 290, 3, leanColorForDeg(maxLeftDeg));
  printCentered(rightBuf, CX + 96, 290, 3, leanColorForDeg(maxRightDeg));
  printCentered(gBuf, CX, 326, 2, 0xAD75);

  // 底部两个操作按钮：峰值清零 / 倾角归零
  const int btnW = 126, btnH = 38, btnY = 358;
  gfx->fillRoundRect(CX - btnW - 8, btnY, btnW, btnH, 19, 0x10A3);
  gfx->drawRoundRect(CX - btnW - 8, btnY, btnW, btnH, 19, 0x39E8);
  printCentered("峰值清零", CX - btnW / 2 - 8, btnY + 9, 2, C_WHITE);

  gfx->fillRoundRect(CX + 8, btnY, btnW, btnH, 19, 0x10A3);
  gfx->drawRoundRect(CX + 8, btnY, btnW, btnH, 19, 0x39E8);
  printCentered("倾角归零", CX + btnW / 2 + 8, btnY + 9, 2, C_CYAN);

  // 操作反馈或返回提示
  unsigned long now = millis();
  if (leanAckText && (long)(now - leanAckUntil) < 0) {
    printCentered(leanAckText, CX, 408, 2, C_GREEN);
  } else {
    printCentered("向上滑动返回首页", CX, 408, 2, 0x7BEF);
  }
  needFlush = true;
}

void leanMeterTap(int rawX, int rawY) {
  if (dragging || page != 4 || callOn || pairOn) return;
  float dx = rawX - CX, dy = rawY - CX;
  touchVectorToCanvas(dx, dy);
  int x = lroundf(CX + dx), y = lroundf(CX + dy);

  if (y >= 340 && x >= CX) {
    leanCalibrateZero();
    leanAckText = "已校准";
    leanAckUntil = millis() + 2000;
  } else {
    leanResetPeaks();
    leanAckText = "峰值已清零";
    leanAckUntil = millis() + 2000;
  }
  drawLeanMeter();
}

void leanMeterTick() {
  if (page != 4 || callOn || pairOn || sliding) return;
  static unsigned long lastDrawAt = 0;
  unsigned long now = millis();
  if (now - lastDrawAt < 40) return; // 25 FPS 流畅刷新
  lastDrawAt = now;
  drawLeanMeter();
}

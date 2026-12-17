#pragma once
// 电池、连接状态、车速和限速牌。由 MotoNav.ino 按依赖顺序包含，仅编译一次。
void drawBattery(int x0, int y0, bool outlined = false) {
  if (batPct < 0) return;                                  // 没接电池不画
  uint16_t c = batChg ? C_CYAN : batPct > 50 ? 0x3DFF : batPct >= 20 ? 0xFE60 : C_RED;
  if (!batChg && batPct < 10 && (millis() / 600) % 2) c = 0x4208;   // 快没电：闪
  const int W = 24, H = 12;
  char pctBuf[8];
  snprintf(pctBuf, sizeof(pctBuf), "%d", batPct);
  const int tx = x0 + W + 6;
  const int ty = y0 + (H - SmoothFont::lineHeight(1)) / 2;
  uint16_t *fb = gfx->getFramebuffer();
  if (outlined) {                                          // 无黑框透明描边，清晰不挡地图和外圈进度环
    const uint16_t oc = C_BLACK;
    gfx->drawRoundRect(x0 - 1, y0 - 1, W + 2, H + 2, 4, oc);
    gfx->fillRect(x0 + W, y0 + 2, 3, H - 4, oc);
    if (fb) {
      for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
          if (dx || dy) SmoothFont::drawText(fb, LCD_WIDTH, LCD_HEIGHT, pctBuf, tx + dx, ty + dy, 1, oc);
        }
      }
    }
  }
  gfx->drawRoundRect(x0, y0, W, H, 3, c);
  gfx->drawRoundRect(x0 + 1, y0 + 1, W - 2, H - 2, 2, c);
  gfx->fillRect(x0 + W, y0 + 3, 2, H - 6, c);
  int fw = (W - 6) * constrain(batPct, 0, 100) / 100;
  if (fw > 0) gfx->fillRect(x0 + 3, y0 + 3, fw, H - 6, c);
  if (batChg) {                                            // 小闪电
    int bx = x0 + W / 2, by = y0 + H / 2;
    gfx->fillTriangle(bx + 1, by - 5, bx - 3, by + 1, bx, by + 1, C_BLACK);
    gfx->fillTriangle(bx - 1, by + 5, bx + 3, by - 1, bx, by - 1, C_BLACK);
  }
  if (fb) SmoothFont::drawText(fb, LCD_WIDTH, LCD_HEIGHT, pctBuf, tx, ty, 1, c);
}

void drawStatus() {
  gfx->fillRect(CX - 9, 21, 9 + 14 + 24 + 2 + 5 + 18 + 4, 19, C_BLACK);   // v7.2 先擦掉旧的（只重画状态栏时用）
  aaDisc(CX, 30, 7, bleConnected ? C_GREEN : C_GREY);
  drawBattery(CX + 14, 24);                               // v6.8 电量（蓝牙小圆点右边）
  needFlush = true;
}

// ================= 车速和限速牌 =================

void drawSpeedBlock(bool over) {
  if (speedKmh < 0) return;
  int sx = hasCam ? 200 : CX;
  printCentered(String(speedKmh), sx, SPEED_Y, 5, over ? C_RED : C_WHITE);   // 每个字符 30x40
  printCentered("km/h", sx, SPEED_Y + 46, 2, over ? 0xFC10 : C_GREY);
  if (hasCam) {
    const int bx = 298, by = 76;
    aaDisc(bx, by, 28, C_SIGNRED);
    aaDisc(bx, by, 21, C_WHITE);
    String lim = String(camLimit);
    int sz = lim.length() >= 3 ? 2 : 3;
    printCenteredXY(lim, bx, by, sz, C_BLACK);
    printCentered(distText(camDist), bx, by + 34, 2, over ? 0xFC10 : C_GREY);
  }
}

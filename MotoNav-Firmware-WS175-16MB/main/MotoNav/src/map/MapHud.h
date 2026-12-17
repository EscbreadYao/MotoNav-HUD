#pragma once
// 地图上的车速、车道和行程信息。由 MotoNav.ino 按依赖顺序包含，仅编译一次。
// ---- v2.7 上下弧形面板：和黑色外圈连成一体 ----
#define CAP_R      213      // 面板填到这个半径（和外圈黑边接上）
#define TOPCAP_Y   98       // 上面板下沿（有测速时 112）
#define BOTCAP_Y   368      // 下面板上沿（离路口 150 米内 334）
#define BOTCAP_Y2  334

// 填充圆内 y0~y1 行（圆的一个弓形）
void fillCapRows(int y0, int y1, uint16_t c) {
  for (int y = max(0, y0); y <= min(LCD_HEIGHT - 1, y1); y++) {
    float dy = y + 0.5f - CX;
    if (fabsf(dy) >= CAP_R) continue;
    float h = sqrtf((float)CAP_R * CAP_R - dy * dy);
    int xa = max(0, (int)(CX - h)), xb = min(LCD_WIDTH - 1, (int)(CX + h));
    gfx->drawFastHLine(xa, y, xb - xa + 1, c);
  }
}

// 面板和地图之间的分隔线（只画到外圈黑边以内）
void capLine(int y, int thick, uint16_t c) {
  for (int k = 0; k < thick; k++) {
    float dy = y + k + 0.5f - CX;
    if (fabsf(dy) >= 211) continue;
    float h = sqrtf(211.0f * 211.0f - dy * dy);
    gfx->drawFastHLine((int)(CX - h), y + k, (int)(2 * h), c);
  }
}

// v2.8 带描边的文字（直接浮在地图上；纯白 3D 风格自动改白色描边）
// 平滑抗锯齿字体本身笔画饱满，用 4 向描边即可替代旧像素字的 16 遍描边，省 75% 渲染耗时
void printOutlined(const char *t, int x, int y, int size, uint16_t col) {
  int o = size >= 3 ? 2 : 1;
  uint16_t outlineCol = isLightMapStyle(styleIdx()) ? C_WHITE : C_BLACK;
  printCentered(t, x - o, y, size, outlineCol);
  printCentered(t, x + o, y, size, outlineCol);
  printCentered(t, x, y - o, size, outlineCol);
  printCentered(t, x, y + o, size, outlineCol);
  printCentered(t, x, y, size, col);
}
void printOutlined(const String &t, int x, int y, int size, uint16_t col) {
  printOutlined(t.c_str(), x, y, size, col);
}

// 把一块区域调暗（半透明深色底），a = 保留多少原来的亮度（0~255）
void dimRect(int x, int y, int w, int h, int r, int keep) {
  uint16_t *fb = gfx->getFramebuffer();
  if (!fb) return;
  for (int j = max(0, y); j < min(LCD_HEIGHT, y + h); j++) {
    for (int i = max(0, x); i < min(LCD_WIDTH, x + w); i++) {
      int dx = i < x + r ? x + r - i : (i >= x + w - r ? i - (x + w - r - 1) : 0);
      int dy = j < y + r ? y + r - j : (j >= y + h - r ? j - (y + h - r - 1) : 0);
      if (dx * dx + dy * dy > r * r) continue;
      uint16_t &p = fb[j * LCD_WIDTH + i];
      p = blend565(C_BLACK, p, keep);
    }
  }
}

// 车速（浮在顶部）+ 测速牌（使用三套可切换等宽仪表字体）
void drawMapSpeed(bool over) {
  if (speedKmh < 0) return;
  int sx = hasCam ? CX - 40 : CX;
  uint16_t outCol = isLightMapStyle(styleIdx()) ? C_WHITE : C_BLACK;
  char spd[12];
  snprintf(spd, sizeof(spd), "%d", speedKmh);
  NavTypography::drawCenteredOutlined(NAV_TURN, spd, sx, 84, over ? C_RED : TH.hud, outCol, 2);
  NavTypography::drawCenteredOutlined(NAV_SMALL, "km/h", sx, 102, over ? 0xFC10 : TH.hud, outCol, 1);
  if (hasCam) {
    const int bx = CX + 52, by = 60;
    aaDisc(bx, by, 27, C_BLACK);
    aaDisc(bx, by, 25, C_SIGNRED);
    aaDisc(bx, by, 19, C_WHITE);
    char lim[12];
    int limLen = snprintf(lim, sizeof(lim), "%d", camLimit);
    const MapFace &lf = (limLen >= 3) ? NAV_TRIP : NAV_LIMIT;
    NavTypography::drawCentered(lf, lim, bx, by + (limLen >= 3 ? 8 : 11), C_BLACK);
    NavTypography::drawDistOutlined(NAV_TRIP, NAV_SMALL, camDist, bx, by + 46, over ? 0xFC10 : C_WHITE, outCol, 1);
  }
}

// ---- v3.1 红绿灯小图标：竖着的黑色灯箱 + 红黄绿三个灯 ----
void drawTrafficLight(float cx, float cy, float h) {
  float w = h * 0.46f, r = h * 0.13f;
  gfx->fillRoundRect((int)(cx - w / 2 - 1), (int)(cy - h / 2 - 1), (int)w + 2, (int)h + 2, (int)(w / 2.6f), C_BLACK);
  gfx->fillRoundRect((int)(cx - w / 2), (int)(cy - h / 2), (int)w, (int)h, (int)(w / 3), 0x2104);
  aaDisc(cx, cy - h * 0.29f, r, 0xF8A2);     // 红
  aaDisc(cx, cy, r, 0xFDA0);                // 黄
  aaDisc(cx, cy + h * 0.29f, r, 0x3F09);    // 绿
}

// v3.1 底部一行行程信息：到达时间 · 剩余里程 · 红绿灯数（半透明深色底，等宽仪表字体）
void drawTripLine(int y) {
  char a[8], bNum[16], c[12];
  const char *bUnit;
  snprintf(a, sizeof(a), "%02d:%02d", (tripEta / 100) % 24, tripEta % 100);
  if (tripRemainM >= 1000) {
    if (tripRemainM >= 100000) snprintf(bNum, sizeof(bNum), "%d", tripRemainM / 1000);
    else snprintf(bNum, sizeof(bNum), "%.1f", tripRemainM / 1000.0f);
    bUnit = "km";
  } else {
    snprintf(bNum, sizeof(bNum), "%d", max(0, tripRemainM));
    bUnit = "m";
  }
  snprintf(c, sizeof(c), "%d", tripLights);
  const MapFace &tf = NAV_TRIP;
  const MapFace &uf = NAV_SMALL;
  const int wA = NavTypography::measureWidth(tf, a);
  const int wBNum = NavTypography::measureWidth(tf, bNum);
  const int wBUnit = NavTypography::measureWidth(uf, bUnit);
  const int wC = NavTypography::measureWidth(tf, c);
  const int GAP = 14, ICON = 10;
  bool lights = tripLights > 0;
  int w = wA + GAP + wBNum + 2 + wBUnit + (lights ? GAP + ICON + 4 + wC : 0);
  int x = CX - w / 2;
  dimRect(x - 12, y - 5, w + 24, 28, 12, 75);
  const int by = y + 17;
  NavTypography::drawAt(tf, a, x, by, isLightMapStyle(styleIdx()) ? C_WHITE : TH.hud);
  x += wA + GAP;
  NavTypography::drawAt(tf, bNum, x, by, C_WHITE);
  NavTypography::drawAt(uf, bUnit, x + wBNum + 2, by, C_WHITE);
  x += wBNum + 2 + wBUnit + GAP;
  if (lights) {
    drawTrafficLight(x + ICON / 2, y + 8, 18);
    x += ICON + 4;
    NavTypography::drawAt(tf, c, x, by, C_WHITE);
  }
}

// 车道跟随转弯倒计时显示（当前从 500 米开始）；有测速牌时再往下让一点。
void drawMapLanes() {
  const bool visible = laneN > 0 && ringActive;
#if FPS_SERIAL_DIAGNOSTICS
  static int previous = -1;
  const int state = visible ? laneN : 0;
  if (state != previous) {
    Serial.printf("LANE HUD visible=%d lanes=%d ring=%d metres=%d\n", visible, laneN, ringActive, navDist);
    previous = state;
  }
#endif
  if (!visible) return;
  const bool jHud3d = (styleIdx() == ST_HUD_3D);
  const int H = junctionVisible() ? 22 : 30, MAXW = 210;
  int lw = (int)(fminf(36.0f * H / 32, (float)MAXW / laneN) * laneN);
  int y = junctionVisible() ? (junctionBottomY(jHud3d) + 11) : (hasCam ? 114 : 100);
  dimRect(CX - lw / 2 - 9, y - 5, lw + 18, H + 10, 11, 70);
  drawLanesAt(CX, y, MAXW, H);
}

// 地图页正向街道/路名胶囊（复用手机发来的 imgs[0]，转弯永远不倒字）
void drawMapRoadName() {
  if (!roadNameOn || cleanOn || cruiseOn || junctionVisible() || styleIdx() == ST_DRAGON) return;
  const TextImg &im = imgs[0];
  if (!im.show || im.showW == 0 || im.showH == 0) return;
  uint16_t *fb = gfx->getFramebuffer();
  if (!fb) return;

  const bool lanes = laneN > 0 && ringActive;
  const int y0 = lanes ? (hasCam ? 156 : 142) : (hasCam ? 114 : 98);
  const int maxW = 280, maxH = 22;
  float s = 1.0f;
  if (im.showW > maxW) s = fminf(s, (float)maxW / im.showW);
  if (im.showH > maxH) s = fminf(s, (float)maxH / im.showH);
  int dw = max(1, (int)lroundf(im.showW * s));
  int dh = max(1, (int)lroundf(im.showH * s));
  int x0 = CX - dw / 2;

  dimRect(x0 - 10, y0 - 4, dw + 20, dh + 8, 11, 68);
  const int bpr = (im.showW + 1) / 2;
  const float inv = 1.0f / s;
  for (int dy = 0; dy < dh; dy++) {
    int py = y0 + dy;
    if (py < 0 || py >= LCD_HEIGHT) continue;
    int sy = min((int)im.showH - 1, (int)(dy * inv));
    uint16_t *row = fb + py * LCD_WIDTH;
    for (int dx = 0; dx < dw; dx++) {
      int px = x0 + dx;
      if (px < 0 || px >= LCD_WIDTH) continue;
      int sx = min((int)im.showW - 1, (int)(dx * inv));
      uint8_t a = imgNib(im, bpr, sx, sy);
      if (a) row[px] = blend565(row[px], C_WHITE, (uint8_t)(a * 17));
    }
  }
}

// 将手机发来的 4 位灰度中文文字位图按指定颜色直接融合到画布（无黑底胶囊，适合极简白/黑底）
void drawTextImgColored(int slot, int y0, uint16_t color, int maxW, int maxH) {
  const TextImg &im = imgs[slot];
  if (!im.show || im.showW == 0 || im.showH == 0) return;
  uint16_t *fb = gfx->getFramebuffer();
  if (!fb) return;
  float s = 1.0f;
  if (im.showW > maxW) s = fminf(s, (float)maxW / im.showW);
  if (im.showH * s > maxH) s = fminf(s, (float)maxH / im.showH);
  int dw = max(1, (int)lroundf(im.showW * s));
  int dh = max(1, (int)lroundf(im.showH * s));
  int x0 = CX - dw / 2;
  const int bpr = (im.showW + 1) / 2;
  const float inv = 1.0f / s;
  for (int dy = 0; dy < dh; dy++) {
    int py = y0 + dy;
    if (py < 0 || py >= LCD_HEIGHT) continue;
    int sy = min((int)im.showH - 1, (int)(dy * inv));
    uint16_t *row = fb + py * LCD_WIDTH;
    for (int dx = 0; dx < dw; dx++) {
      int px = x0 + dx;
      if (px < 0 || px >= LCD_WIDTH) continue;
      int sx = min((int)im.showW - 1, (int)(dx * inv));
      uint8_t a = imgNib(im, bpr, sx, sy);
      if (a >= 15) row[px] = color;
      else if (a) row[px] = blend565(row[px], color, (uint8_t)(a * 17));
    }
  }
}

// 3D 极简领航 HUD（复刻参考图：纯白日间 / 深黑夜间自动切换）
// 顶部超大箭头+距离、中间 3D 透视路线与车标、左侧限速红圈、底部大字路名 + 车速/到达/剩余里程
void drawHud3dOverlay(bool over) {
  const bool light = !nightOn;
  const uint16_t fgCol = light ? 0x18C3 : C_WHITE;
  const uint16_t subCol = light ? 0x6B4D : 0x9CF3;
  const uint16_t ringCol = light ? 0xDEDB : 0x1947;

  // 1) 内圈极细装饰环 + 实时指北小红点（贴在内环上）
  gfx->drawCircle(CX, CX, 218, ringCol);
  {
    float a = -viewHdg * PI / 180.0f;
    float nx = CX + 218.0f * sinf(a), ny = CX - 218.0f * cosf(a);
    aaDisc(nx, ny, 6.0f, 0xF9A6);
  }

  // 2) 顶部居中超大转向箭头 + 距离数字 + 单位（如 ↑ 4.8 km）
  if (!cruiseOn && navDir.length() > 0) {
    bool isS = (navDir == "S");
    bool far = !isS && navDist > STAGE_FAR_M;
    bool veryNear = !isS && navDist <= STAGE_NEAR_M;
    uint16_t arrowCol = veryNear ? C_ORANGE : fgCol;

    char numStr[16];
    const char *unitStr;
    int numLen;
    if (navDist >= 1000) {
      numLen = snprintf(numStr, sizeof(numStr), "%.1f", navDist / 1000.0f);
      unitStr = "km";
    } else {
      numLen = snprintf(numStr, sizeof(numStr), "%d", navDist);
      unitStr = "m";
    }
    const int numSz = (numLen >= 4) ? 5 : 6;
    const int numW = SmoothFont::measureWidth(numStr, numSz);
    const int unitW = SmoothFont::measureWidth(unitStr, 2);
    const int iconW = 54, gap1 = 10, gap2 = 6;
    const int totalW = iconW + gap1 + numW + gap2 + unitW;
    const int leftX = CX - totalW / 2;

    static const String STRAIGHT_DIR = "S";
    iconHalo = false;
    drawBigIconAt((isS || far) ? STRAIGHT_DIR : navDir, arrowCol, 90, 0.92f, leftX + iconW / 2, 54, 126, iconW);
    int numY = (numSz == 6) ? 62 : 68;
    printCentered(numStr, leftX + iconW + gap1 + numW / 2, numY, numSz, fgCol);
    printCentered(unitStr, leftX + iconW + gap1 + numW + gap2 + unitW / 2, numY + (numSz == 6 ? 34 : 26), 2, subCol);
  } else if (speedKmh >= 0) {
    // 巡航无路线时顶部居中显示大号车速
    char spd[12];
    snprintf(spd, sizeof(spd), "%d", speedKmh);
    printCentered(spd, CX, 56, 6, over ? C_SIGNRED : fgCol);
    printCentered("km/h", CX, 114, 2, subCol);
  }

  // 3) 左侧限速圆牌（红圈白底黑字，仅有限速时出现）
  if (hasCam && camLimit > 0) {
    const int bx = 92, by = 248;
    aaDisc(bx, by, 26, C_SIGNRED);
    aaDisc(bx, by, 21, C_WHITE);
    char lim[12];
    int limLen = snprintf(lim, sizeof(lim), "%d", camLimit);
    int sz = limLen >= 3 ? 2 : 3;
    printCenteredXY(lim, bx, by, sz, 0x18C3);
  }

  // 4) 底部第一行：大号路名 / 转向引导语（复用 imgs[0]，无黑底遮挡）
  if (!cruiseOn && imgs[0].show && imgs[0].showW > 0 && imgs[0].showH > 0) {
    drawTextImgColored(0, 344, fgCol, 326, 36);
  }

  // 5) 底部第二行：紧凑状态栏 121 km/h · 18:27 · 70.0 km（超速时车速变红）
  if (speedKmh >= 0 || tripOn) {
    char spdStr[12];
    if (speedKmh >= 0) snprintf(spdStr, sizeof(spdStr), "%d", speedKmh);
    else snprintf(spdStr, sizeof(spdStr), "--");
    char restStr[48];
    if (tripOn) {
      if (tripRemainM >= 1000) {
        snprintf(restStr, sizeof(restStr), " km/h  %02d:%02d  %.1f km", (tripEta / 100) % 24, tripEta % 100, tripRemainM / 1000.0f);
      } else {
        snprintf(restStr, sizeof(restStr), " km/h  %02d:%02d  %d m", (tripEta / 100) % 24, tripEta % 100, tripRemainM);
      }
    } else {
      snprintf(restStr, sizeof(restStr), " km/h");
    }
    const int sz = 2;
    int w1 = SmoothFont::measureWidth(spdStr, sz);
    int w2 = SmoothFont::measureWidth(restStr, sz);
    int xStart = CX - (w1 + w2) / 2;
    const int yRow2 = 388;
    printCentered(spdStr, xStart + w1 / 2, yRow2, sz, over ? C_SIGNRED : subCol);
    printCentered(restStr, xStart + w1 + w2 / 2, yRow2, sz, subCol);
  }
}

// Beeline Moto II 复刻极简 HUD（27:50~28:25）：
// 下半部纯黑底、左转向箭头（近路口出现）+ 居中大号距离数字 + 下方单位 m/km + 右下角限速圆环 + 底部抗锯齿平滑进度弧
static void __attribute__((optimize("O3"))) drawBeelineArcAA(float frac) {
  uint16_t *fb = gfx->getFramebuffer();
  if (!fb) return;
  const float R = 205.0f, halfW = 1.9f;
  const float outer = R + halfW + 0.6f, inner = R - halfW - 0.6f;
  const float aMin = 48.0f * PI / 180.0f;   // 右下 (4:30)
  const float aMax = 132.0f * PI / 180.0f;  // 左下 (7:30)
  const float aFill = aMax - (aMax - aMin) * frac;
  const int ya = max(294, (int)floorf(CX + R * sinf(aMin) - halfW - 2));
  const int yb = min(LCD_HEIGHT - 1, (int)ceilf(CX + outer + 1));
  const int xa = max(0, (int)floorf(CX + R * cosf(aMax) - halfW - 2));
  const int xb = min(LCD_WIDTH - 1, (int)ceilf(CX + R * cosf(aMin) + halfW + 2));
  for (int y = ya; y <= yb; y++) {
    float dy = y + 0.5f - CX;
    uint16_t *row = fb + y * LCD_WIDTH;
    for (int x = xa; x <= xb; x++) {
      float dx = x + 0.5f - CX;
      float r = sqrtf(dx * dx + dy * dy);
      if (r < inner || r > outer) continue;
      float a = atan2f(dy, dx);
      if (a < aMin - 0.02f || a > aMax + 0.02f) continue;
      float rCov = 1.0f - fmaxf(0.0f, fabsf(r - R) - (halfW - 0.5f));
      if (rCov <= 0.0f) continue;
      float endCov = 1.0f;
      if (a < aMin) endCov = 1.0f - (aMin - a) * R;
      else if (a > aMax) endCov = 1.0f - (a - aMax) * R;
      if (endCov <= 0.0f) continue;
      float cov = fminf(1.0f, rCov) * fminf(1.0f, endCov);
      uint16_t col = 0x39E7;
      if (frac > 0.005f && a >= aFill) {
        float fillEdge = (a - aFill) * R;
        if (fillEdge >= 1.0f) col = C_WHITE;
        else col = blendF(0x39E7, C_WHITE, (int)(fillEdge * 256.0f));
      }
      int alpha = (int)(cov * 256.0f + 0.5f);
      row[x] = alpha >= 256 ? col : blendF(row[x], col, alpha);
    }
  }
}

void drawBeelineOverlay() {
  gfx->fillRect(0, 294, LCD_WIDTH, LCD_HEIGHT - 294, C_BLACK);

  const bool showSpeedSign = (hasCam && camLimit > 0);
  // 1) 距离数字与近路口转向箭头
  if (!cruiseOn && navDir.length() > 0) {
    bool showArrow = (navDir != "S" && navDist <= 150);
    char numStr[16];
    const char *unitStr;
    int numLen;
    if (navDist >= 1000) {
      numLen = snprintf(numStr, sizeof(numStr), "%.1f", navDist / 1000.0f);
      unitStr = "km";
    } else {
      numLen = snprintf(numStr, sizeof(numStr), "%d", navDist);
      unitStr = "m";
    }
    int numSz = (numLen >= 4) ? 5 : 6;
    int textX = showArrow ? (showSpeedSign ? CX - 2 : CX + 28) : (showSpeedSign ? CX - 28 : CX);
    if (showArrow) {
      iconHalo = false;
      drawBigIconAt(navDir, C_WHITE, 344, 0.85f, showSpeedSign ? (CX - 94) : (CX - 58), 304, 386, 54);
    }
    printCentered(numStr, textX, (numSz == 6) ? 320 : 326, numSz, C_WHITE);
    printCentered(unitStr, textX, 376, 2, C_WHITE);
  } else if (speedKmh >= 0) {
    int textX = showSpeedSign ? (CX - 28) : CX;
    char spd[12];
    snprintf(spd, sizeof(spd), "%d", speedKmh);
    printCentered(spd, textX, 320, 6, C_WHITE);
    printCentered("km/h", textX, 376, 2, C_WHITE);
  }

  // 2) 右下角限速圆环（和 Beeline Moto II 一样仅在有限速时出现）
  if (showSpeedSign) {
    const int bx = CX + 96, by = 352;
    aaDisc(bx, by, 27, 0x9CF3);
    aaDisc(bx, by, 23, C_BLACK);
    char lim[12];
    int limLen = snprintf(lim, sizeof(lim), "%d", camLimit);
    int sz = limLen >= 3 ? 2 : 3;
    printCenteredXY(lim, bx, by, sz, C_WHITE);
  }

  // 3) 底部抗锯齿平滑进度弧（提前 500m 开始填充，时间平滑插值）
  float targetFrac = 0.0f;
  if (!cruiseOn && navDir.length() > 0) {
    if (navDist <= 500) targetFrac = constrain(1.0f - (float)navDist / 500.0f, 0.02f, 1.0f);
  } else if (tripFrac() >= 0.0f) {
    targetFrac = tripFrac();
  }
  static float beelineArcFrac = 0.0f;
  static unsigned long beelineArcAt = 0;
  unsigned long now = millis();
  float dt = beelineArcAt ? min(0.25f, (now - beelineArcAt) / 1000.0f) : 0.05f;
  beelineArcAt = now;
  if (fabsf(targetFrac - beelineArcFrac) > 0.45f) beelineArcFrac = targetFrac;
  else beelineArcFrac += (targetFrac - beelineArcFrac) * (1.0f - expf(-dt * 5.5f));
  drawBeelineArcAA(constrain(beelineArcFrac, 0.0f, 1.0f));
}

#pragma once
// 纯 HUD 版本的导航提示条：重新规划中 / 更快路线 / GPS 信号弱。
// 从原地图模块 (NavigationMarkers.h / MapHud.h) 抽出，供大箭头导航画面使用。
#include <cstring>

// 把一块圆角区域调暗（半透明深色底），keep = 保留多少原亮度（0~255）
static void dimRectHud(int x, int y, int w, int h, int r, int keep) {
  uint16_t *fb = gfx->getFramebuffer();
  if (!fb) return;
  for (int j = max(0, y); j < min(LCD_HEIGHT, y + h); j++) {
    for (int i = max(0, x); i < min(LCD_WIDTH, x + w); i++) {
      int dx = i < x + r ? x + r - i : (i >= x + w - r ? i - (x + w - r - 1) : 0);
      int dy = j < y + r ? y + r - j : (j >= y + h - r ? j - (y + h - r - 1) : 0);
      if (dx * dx + dy * dy > r * r) continue;
      uint16_t &p = fb[j * LCD_WIDTH + i];
      int rr = (((p >> 11) & 0x1F) * keep) >> 8;
      int gg = (((p >> 5) & 0x3F) * keep) >> 8;
      int bb = ((p & 0x1F) * keep) >> 8;
      p = (uint16_t)((rr << 11) | (gg << 5) | bb);
    }
  }
}

void drawBanner(const char *t, int y, uint16_t col) {
  int w = (int)strlen(t) * 12 + 24;
  dimRectHud(CX - w / 2, y - 6, w, 28, 13, 60);
  printCentered(t, CX, y, 2, col);
}
void drawBanner(const String &t, int y, uint16_t col) { drawBanner(t.c_str(), y, col); }

// 重新规划 / 更快路线 / GPS 弱（大箭头模式显示）
void drawNavHints(int bannerY) {
  unsigned long now = millis();
  if (rerouteAt && now - rerouteAt > 20000) rerouteAt = 0;
  if (fasterAt && now - fasterAt > 30000) fasterAt = 0;
  if (rerouteAt) {
    static const char *const kReroute[3] = {"REROUTING.", "REROUTING..", "REROUTING..."};
    drawBanner(kReroute[(now / 400) % 3], bannerY, C_ORANGE);
  } else if (fasterAt) {
    char msg[32];
    snprintf(msg, sizeof(msg), "FASTER ROUTE  -%dmin", fasterMin);
    drawBanner(msg, bannerY, C_GREEN);
  }
  if (gpsWeak) {
    const int gx = CX - 128, gy = 150;
    aaDisc(gx, gy, 19, C_BLACK);
    aaDisc(gx, gy, 17, 0x4208);
    printCentered("GPS", gx + 1, gy - 7, 1, C_ORANGE);
    printCentered("GPS", gx, gy - 7, 1, C_ORANGE);
    gfx->drawLine(gx - 11, gy + 9, gx + 11, gy - 9, C_RED);
    gfx->drawLine(gx - 11, gy + 10, gx + 11, gy - 8, C_RED);
  }
}

// 带黑色描边的居中文字，供事故提示等 HUD 覆盖层使用
void printOutlined(const char *t, int x, int y, int size, uint16_t col) {
  for (int dy = -1; dy <= 1; ++dy)
    for (int dx = -1; dx <= 1; ++dx)
      if (dx || dy) printCentered(t, x + dx, y + dy, size, C_BLACK);
  printCentered(t, x, y, size, col);
}
void printOutlined(const String &t, int x, int y, int size, uint16_t col) { printOutlined(t.c_str(), x, y, size, col); }

// 数据中断提示：只覆盖顶部提示条，不改动路线/到达状态
void drawStaleOverlay() {
  drawBanner("LINK LOST", 150, C_RED);
  needFlush = true;
}

// 到达画面里的简化终点旗（纯 HUD 不播放完整烟花动画）
void fxFlag(float px, float py, float s, unsigned long t, uint16_t light) {
  (void)t;
  const float cell = 13.0f * s;
  thickLine(px, py - 6 * s, px, py + 150 * s, 5 * s, 0xC618);
  aaDisc(px, py - 8 * s, 5 * s, C_YELLOW);
  for (int c = 0; c < 8; ++c) {
    float x = px + 3 * s + c * cell;
    float y = py;
    gfx->fillRect((int)x, (int)(y - 2), (int)ceilf(cell), (int)(5 * cell + 4), light);
    for (int r = 0; r < 5; ++r)
      if ((r + c) & 1) gfx->fillRect((int)x, (int)(y + r * cell), (int)ceilf(cell), (int)ceilf(cell), C_BLACK);
  }
}

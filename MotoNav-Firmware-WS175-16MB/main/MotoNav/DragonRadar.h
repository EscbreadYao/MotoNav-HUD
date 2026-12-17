#pragma once
// Dragon Radar 7-Ball Quest + Non-Intrusive Collect FX + Shenron Arrival Artwork.
#include <Arduino.h>
#include <math.h>
#include "src/graphics/SmoothFont.h"
#include "resources/ShenronSprite.h"

namespace DragonRadar {
static constexpr uint16_t DayBackground = 0x36C7;   // RGB(48,216,56)
static constexpr uint16_t NightBackground = 0x1384;
static constexpr int BALL_COUNT = 7;

struct Ball {
  float distM;       // 沿路线的累计距离（米）
  float wx, wy;      // 世界坐标（米）
  uint8_t stars;     // 1 ~ 7 星珠
  bool collected;
  unsigned long collectAt; // 收集瞬间时间戳（用于原地小光环动效）
};

static Ball balls[BALL_COUNT];
static bool active = false;
static int collectedCount = 0;
static float routeTotalM = 0.0f;
static int32_t destX = 0, destY = 0;
static unsigned long rideStartMs = 0;
static int lastCollectedIdx = -1;
static unsigned long lastToastAt = 0;
static bool shenronSummoned = false;

inline void clear() {
  active = false;
  collectedCount = 0;
  routeTotalM = 0.0f;
  lastCollectedIdx = -1;
  lastToastAt = 0;
  shenronSummoned = false;
  shenronSummoned = false;
  for (int i = 0; i < BALL_COUNT; i++) {
    balls[i] = {0, 0, 0, (uint8_t)(i + 1), false, 0};
  }
}

// 根据总路程在路线上随机分布 7 颗龙珠，采用分层随机确保相邻两颗之间有足够间隔，不会挤在一起
inline void spawnForRoute(const int32_t *rx, const int32_t *ry, const float *cum, int n, unsigned long nowMs) {
  if (!rx || !ry || !cum || n < 2) { clear(); return; }
  float totalM = cum[n - 1];
  if (totalM < 30.0f) { clear(); return; }

  int32_t newDestX = rx[n - 1], newDestY = ry[n - 1];
  // 如果是同一目的地且总路程几乎没变（比如手机重发同路线），保留当前已收集状态
  if (active && fabsf(totalM - routeTotalM) < 120.0f &&
      abs(newDestX - destX) < 80 && abs(newDestY - destY) < 80) {
    return;
  }

  active = true;
  collectedCount = 0;
  routeTotalM = totalM;
  destX = newDestX;
  destY = newDestY;
  rideStartMs = nowMs;
  lastCollectedIdx = -1;
  lastToastAt = 0;
  shenronSummoned = false;

  // 洗牌 1~7 星珠顺序
  uint8_t starOrder[BALL_COUNT] = {1, 2, 3, 4, 5, 6, 7};
  for (int i = BALL_COUNT - 1; i > 0; --i) {
    int j = (int)(esp_random() % (uint32_t)(i + 1));
    uint8_t tmp = starOrder[i]; starOrder[i] = starOrder[j]; starOrder[j] = tmp;
  }

  // 前 6 颗分层随机分布在 [8%, 84%] 路程上，第 7 颗固定放在终点位置（让终点龙珠从一开始就常驻可见）
  const float startM = totalM * 0.08f;
  const float spanM = totalM * 0.76f;
  const float slotM = spanM / (float)(BALL_COUNT - 1);

  for (int i = 0; i < BALL_COUNT - 1; ++i) {
    float rnd = (float)(esp_random() & 0xFFFF) / 65535.0f;
    float d = startM + (i + 0.22f + rnd * 0.56f) * slotM;
    int lo = 0, hi = n - 1;
    while (hi - lo > 1) {
      int mid = (lo + hi) >> 1;
      if (cum[mid] <= d) lo = mid; else hi = mid;
    }
    float seg = cum[hi] - cum[lo];
    float frac = (seg > 0.001f) ? constrain((d - cum[lo]) / seg, 0.0f, 1.0f) : 0.0f;
    balls[i].distM = d;
    balls[i].wx = rx[lo] + (rx[hi] - rx[lo]) * frac;
    balls[i].wy = ry[lo] + (ry[hi] - ry[lo]) * frac;
    balls[i].stars = starOrder[i];
    balls[i].collected = false;
    balls[i].collectAt = 0;
  }
  // 第 7 颗龙珠固定在终点
  balls[BALL_COUNT - 1].distM = totalM;
  balls[BALL_COUNT - 1].wx = (float)rx[n - 1];
  balls[BALL_COUNT - 1].wy = (float)ry[n - 1];
  balls[BALL_COUNT - 1].stars = starOrder[BALL_COUNT - 1];
  balls[BALL_COUNT - 1].collected = false;
  balls[BALL_COUNT - 1].collectAt = 0;
}

// 检查骑行进度是否路过龙珠（路过即触发轻量非阻塞收集动效）
inline void updateProgress(float curDistM, unsigned long nowMs) {
  if (!active || curDistM < 0.0f) return;
  const float triggerR = fminf(35.0f, fmaxf(12.0f, routeTotalM * 0.015f));
  for (int i = 0; i < BALL_COUNT; ++i) {
    if (!balls[i].collected && curDistM >= balls[i].distM - triggerR) {
      balls[i].collected = true;
      balls[i].collectAt = nowMs;
      collectedCount++;
      lastCollectedIdx = i;
      lastToastAt = nowMs;
    }
  }
}

// 集齐 7 颗龙珠且到达终点附近时自动触发神龙，避免依赖手机端是否发 A,0 / #NA,1
inline bool shouldAutoSummon(float curDistM) {
  if (!active || shenronSummoned || collectedCount < BALL_COUNT || routeTotalM < 30.0f) return false;
  const float endR = fminf(45.0f, fmaxf(18.0f, routeTotalM * 0.025f));
  return curDistM >= routeTotalM - endR;
}

// Keep an off-screen target near its bearing while avoiding the speed/turn HUD.
template<class Overlap> void placeEdgeBall(float &x, float &y, float center, float radius, Overlap overlap) {
  const float angle = atan2f(y - center, x - center);
  long best = 0x7fffffff;
  float bx = x, by = y;
  for (int step = 0; step <= 36; ++step) {
    for (int sign = -1; sign <= 1; sign += 2) {
      float a = angle + sign * step * 0.08726646f;
      float px = center + cosf(a) * radius, py = center + sinf(a) * radius;
      long score = overlap(px - 23, py - 23, px + 23, py + 23);
      if (score < best) { best = score; bx = px; by = py; }
      if (score == 0) { x = px; y = py; return; }
    }
  }
  x = bx; y = by;
}

template<class Graphics> void drawGrid(Graphics *g, int width, int height, bool night) {
  const uint16_t minor = night ? 0x1263 : 0x25A5;
  const uint16_t major = night ? 0x0941 : 0x1383;
  const int step = 40, cx = width / 2, cy = height / 2;
  for (int k = -6; k <= 6; ++k) {
    const uint16_t color = k % 5 == 0 ? major : minor;
    int x = cx + k * step, y = cy + k * step;
    if (x >= 0 && x < width) g->drawFastVLine(x, 0, height, color);
    if (y >= 0 && y < height) g->drawFastHLine(0, y, width, color);
  }
  g->drawFastVLine(cx + 1, 0, height, major);
  g->drawFastHLine(cy + 1, 0, width, major);
}

template<class Graphics> void drawStar(Graphics *g, float cx, float cy, float radius) {
  float x[10], y[10];
  for (int i = 0; i < 10; ++i) {
    float a = -1.57079633f + i * 0.62831853f;
    float r = i % 2 == 0 ? radius : radius * 0.43f;
    x[i] = cx + cosf(a) * r; y[i] = cy + sinf(a) * r;
  }
  for (int i = 0; i < 10; ++i) {
    int j = (i + 1) % 10;
    g->fillTriangle((int)cx, (int)cy, (int)x[i], (int)y[i], (int)x[j], (int)y[j], 0xD8A1);
  }
}

// 绘制带 1~7 颗红星的龙珠
template<class Graphics> void drawBall(Graphics *g, int x, int y, int stars = 4, int r = 19) {
  g->fillCircle(x, y, r + 2, 0x0941);
  g->fillCircle(x, y, r, 0xC340);
  g->fillCircle(x, y, r - 2, 0xFC60);
  g->fillCircle(x - 1, y - 2, r - 4, 0xFDC4);
  g->fillCircle(x - r * 35 / 100, y - r * 45 / 100, max(2, r / 6), 0xFF75);

  float s = r / 19.0f;
  float sr = 4.2f * s;
  switch (constrain(stars, 1, 7)) {
    case 1:
      drawStar(g, x, y, 5.4f * s);
      break;
    case 2:
      drawStar(g, x - 5.5f * s, y, sr);
      drawStar(g, x + 5.5f * s, y, sr);
      break;
    case 3:
      drawStar(g, x, y - 5.5f * s, sr);
      drawStar(g, x - 5.8f * s, y + 4.5f * s, sr);
      drawStar(g, x + 5.8f * s, y + 4.5f * s, sr);
      break;
    case 4:
      drawStar(g, x - 5.5f * s, y - 5.0f * s, sr);
      drawStar(g, x + 5.5f * s, y - 5.0f * s, sr);
      drawStar(g, x - 5.5f * s, y + 5.0f * s, sr);
      drawStar(g, x + 5.5f * s, y + 5.0f * s, sr);
      break;
    case 5:
      drawStar(g, x, y, sr * 0.9f);
      drawStar(g, x - 6.5f * s, y - 5.5f * s, sr * 0.85f);
      drawStar(g, x + 6.5f * s, y - 5.5f * s, sr * 0.85f);
      drawStar(g, x - 6.5f * s, y + 5.5f * s, sr * 0.85f);
      drawStar(g, x + 6.5f * s, y + 5.5f * s, sr * 0.85f);
      break;
    case 6: {
      drawStar(g, x, y, sr * 0.85f);
      for (int k = 0; k < 5; k++) {
        float a = -1.57079633f + k * 1.256637f;
        drawStar(g, x + cosf(a) * 8.2f * s, y + sinf(a) * 8.2f * s, sr * 0.8f);
      }
      break;
    }
    case 7: {
      drawStar(g, x, y, sr * 0.85f);
      for (int k = 0; k < 6; k++) {
        float a = -1.57079633f + k * 1.0471975f;
        drawStar(g, x + cosf(a) * 8.5f * s, y + sinf(a) * 8.5f * s, sr * 0.78f);
      }
      break;
    }
  }
}

// 绘制路过龙珠后的轻量不挡路小动画（原地扩散金环 + 顶部小胶囊）
template<class Graphics> void drawCollectEffects(Graphics *g, float cx, float cy, float sc, float cs, float sn, int mapPy, unsigned long nowMs) {
  // 1. 原地金环扩散 + 8 颗小金星（0.75 秒）
  for (int i = 0; i < BALL_COUNT; ++i) {
    if (!balls[i].collected || balls[i].collectAt == 0) continue;
    unsigned long dt = nowMs - balls[i].collectAt;
    if (dt > 750) continue;
    float ph = dt / 750.0f;
    float dx = balls[i].wx - cx, dy = balls[i].wy - cy;
    float px = 233.0f + sc * (dx * cs - dy * sn);
    float py = (float)mapPy - sc * (dx * sn + dy * cs);
    if (px < -40 || px > 506 || py < -40 || py > 506) continue;
    int rr = (int)(16.0f + ph * 44.0f);
    uint16_t ringC = (ph < 0.5f) ? 0xFFE0 : 0xFD20;
    g->drawCircle((int)px, (int)py, rr, ringC);
    g->drawCircle((int)px, (int)py, rr + 1, ringC);
    for (int k = 0; k < 8; ++k) {
      float a = k * 0.785398f + ph * 1.2f;
      int sx = (int)(px + cosf(a) * (14.0f + ph * 38.0f));
      int sy = (int)(py + sinf(a) * (14.0f + ph * 38.0f));
      g->fillCircle(sx, sy, ph < 0.6f ? 3 : 2, (k & 1) ? 0xFFFF : 0xFFE0);
    }
  }

  // 2. 顶部边缘 7 颗迷你进度小圆点（完全不挡路线与车速，不显示多余文字）
  if (active) {
    for (int i = 0; i < BALL_COUNT; ++i) {
      int bx = 233 + (i - 3) * 18;
      int by = 18;
      if (i < collectedCount) {
        g->fillCircle(bx, by, 5, 0xFC60);
        g->fillCircle(bx - 1, by - 1, 2, 0xFFE0);
      } else {
        g->fillCircle(bx, by, 4, 0x0941);
        g->drawCircle(bx, by, 5, 0x25A5);
      }
    }
  }
}

// 到达目的地：40 帧真动漫视频神龙破云而出（233x233 -> 466x466 整数 2x 高清渲染）+ 7 颗发光龙珠 + 路程耗时
static uint8_t *shenronIdxBuf = nullptr;
static tinfl_decompressor *shenronInflater = nullptr;
static int shenronDecodedIdx = -1;

// 开机预留 65KB 神龙解码缓冲，永久常驻不释放，彻底杜绝运行时 PSRAM 不足/碎片导致蓝屏无龙
inline void initShenronBuffers() {
  if (!shenronIdxBuf) shenronIdxBuf = (uint8_t *)ps_malloc(SHENRON_RAW_LEN);
  if (!shenronInflater) shenronInflater = (tinfl_decompressor *)ps_malloc(sizeof(tinfl_decompressor));
  shenronDecodedIdx = -1;
}

inline void releaseShenronBuffers() {
  shenronDecodedIdx = -1;
}

inline bool decodeShenronFrame(int idx) {
  if (idx < 0 || idx >= SHENRON_FRAME_COUNT) return false;
  if (!shenronIdxBuf) {
    shenronIdxBuf = (uint8_t *)ps_malloc(SHENRON_RAW_LEN);
    if (!shenronIdxBuf) return false;
  }
  if (!shenronInflater) {
    shenronInflater = (tinfl_decompressor *)ps_malloc(sizeof(tinfl_decompressor));
    if (!shenronInflater) return false;
  }
  if (shenronDecodedIdx == idx) return true;
  tinfl_init(shenronInflater);
  size_t inBytes = SHENRON_F_LEN[idx];
  size_t outBytes = SHENRON_RAW_LEN;
  tinfl_status st = tinfl_decompress(
      shenronInflater,
      SHENRON_F_DATA[idx], &inBytes,
      shenronIdxBuf, shenronIdxBuf, &outBytes,
      TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
  if (st != TINFL_STATUS_DONE || outBytes != SHENRON_RAW_LEN) return false;
  shenronDecodedIdx = idx;
  return true;
}

template<class Graphics> void drawShenronArrival(Graphics *g, unsigned long t, unsigned long durMs,
                                                 long distMeters, long elapsedSec) {
  const int CX = 233;
  uint16_t *fb = g->getFramebuffer();
  if (!fb) return;

  // 按 8fps 顺畅播完 40 帧（约 5 秒神龙破云而出全过程），播完后定格在神龙威严收尾帧继续展示数据
  int frameIdx = (int)((t * (unsigned long)SHENRON_FPS) / 1000UL);
  if (frameIdx >= SHENRON_FRAME_COUNT) frameIdx = SHENRON_FRAME_COUNT - 1;

  float fadeOut = (t + 600 > durMs) ? (durMs - t) / 600.0f : 1.0f;
  if (fadeOut < 0.0f) fadeOut = 0.0f;
  uint32_t bright = (uint32_t)(fadeOut * 256.0f);

  if (decodeShenronFrame(frameIdx)) {
    const uint16_t *pal = SHENRON_PAL[frameIdx];
    for (int sy = 0; sy < SHENRON_H; ++sy) {
      const uint8_t *src = shenronIdxBuf + sy * SHENRON_W;
      uint16_t *dst0 = fb + (sy * 2) * 466;
      uint16_t *dst1 = dst0 + 466;
      if (bright >= 255) {
        for (int sx = 0; sx < SHENRON_W; ++sx) {
          uint16_t c = pal[src[sx] & 0x7F];
          int dx = sx * 2;
          dst0[dx] = c; dst0[dx + 1] = c;
          dst1[dx] = c; dst1[dx + 1] = c;
        }
      } else {
        for (int sx = 0; sx < SHENRON_W; ++sx) {
          uint16_t c = pal[src[sx] & 0x7F];
          uint32_t r = ((c >> 11) & 31) * bright >> 8;
          uint32_t gr = ((c >> 5) & 63) * bright >> 8;
          uint32_t b = (c & 31) * bright >> 8;
          uint16_t oc = (uint16_t)((r << 11) | (gr << 5) | b);
          int dx = sx * 2;
          dst0[dx] = oc; dst0[dx + 1] = oc;
          dst1[dx] = oc; dst1[dx + 1] = oc;
        }
      }
    }
  } else {
    g->fillScreen(0x00A1);
  }

  // 底部七颗发光龙珠弧形阵列
  float pulse = 0.5f + 0.5f * sinf(t * 0.008f);
  for (int i = 0; i < BALL_COUNT; ++i) {
    float ang = (i - 3) * 0.23f;
    int bx = CX + (int)(sinf(ang) * 154.0f);
    int by = 414 - (int)(cosf(ang) * 20.0f);
    if (pulse > 0.45f) g->drawCircle(bx, by, 14, 0xFFE0);
    drawBall(g, bx, by, i + 1, 11);
  }

  // 神龙破云现身后（约 3.2 秒起）在框内用绿色字体清晰显示路程和耗时（去掉多余标题）
  if (t >= 3200) {
    const uint16_t kGreen = 0x3FE6;
    g->fillRoundRect(73, 304, 320, 74, 18, 0x0841);
    g->drawRoundRect(73, 304, 320, 74, 18, kGreen);

    char distBuf[48], timeBuf[48];
    if (distMeters >= 1000) {
      snprintf(distBuf, sizeof(distBuf), "路程 %.1f公里", distMeters / 1000.0f);
    } else if (distMeters > 0) {
      snprintf(distBuf, sizeof(distBuf), "路程 %ld米", distMeters);
    } else {
      snprintf(distBuf, sizeof(distBuf), "路程 --");
    }
    if (elapsedSec >= 60) {
      long mins = elapsedSec / 60;
      long secs = elapsedSec % 60;
      if (mins >= 60) snprintf(timeBuf, sizeof(timeBuf), "耗时 %ld时%ld分", mins / 60, mins % 60);
      else if (secs > 0) snprintf(timeBuf, sizeof(timeBuf), "耗时 %ld分%ld秒", mins, secs);
      else snprintf(timeBuf, sizeof(timeBuf), "耗时 %ld分", mins);
    } else if (elapsedSec > 0) {
      snprintf(timeBuf, sizeof(timeBuf), "耗时 %ld秒", elapsedSec);
    } else {
      snprintf(timeBuf, sizeof(timeBuf), "耗时 <1分");
    }
    SmoothFont::drawTextCentered(fb, 466, 466, distBuf, CX, 312, 3, kGreen);
    SmoothFont::drawTextCentered(fb, 466, 466, timeBuf, CX, 344, 3, kGreen);
  }
}

} // namespace DragonRadar

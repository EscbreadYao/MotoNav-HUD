#pragma once
// 首页：镂空机械逆跳动储仪表（DIABLO CHRONO 精简定制版）
// 由 MotoNav.ino 按依赖顺序包含，仅编译一次。
#define WAIT_READY  0
#define WAIT_NOLINK 1
#define WAIT_LOST   2

#include "../../HomeClock.h"
#include "../../FixedPageLayout.h"

extern bool screenAsleep;

HomeClock homeClock;
char homeClockTime[6] = {};
char homeClockDate[11] = {};

bool onWaitScreen = false;
bool sliding = false;                       // v5.5 正在拖动/滑动换页：别的画面先别画
int waitSt = 0;
int riderPrevF = -1, riderPrevZ = -2;       // 保留外部换页重置兼容符号
bool catForce = false;                      // 首页刚重画：马上画一次
int page = 0;                               // 0 = 导航 / 首页，1 = 天气，2 = 音乐
int wxDetail = 0;                           // 天气列：0 = 天气，1 = 上方降雨，2 = 下方预警
unsigned long pageAt = 0;

// 兼容 FunctionDeclarations.h 旧符号声明
uint16_t riderColor(char) { return 0; }
void drawRider(int, int) {}

namespace HomeChrono {

static constexpr int CY = CX;
static uint16_t *dialBg = nullptr;          // 466x466 静态3D表盘底图缓存（SPIRAM）
static uint16_t *timeStrip = nullptr;       // 260x120 顶部日期+巨幅时钟缓存（每分钟仅光栅化一次）
static constexpr int STRIP_X = 103;
static constexpr int STRIP_Y = 78;
static constexpr int STRIP_W = 260;
static constexpr int STRIP_H = 122;

static int64_t cachedMinuteKey = -999;
static bool cachedValid = false;
static uint32_t sweepStartMs = 0;
static bool sweepInited = false;
static bool wasAsleep = false;
static float shownBatNorm = -1.0f;
static bool frameDirty = true;

static inline float clampf(float v, float lo, float hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}

static inline uint16_t pack565(int r, int g, int b) {
  r = r < 0 ? 0 : (r > 255 ? 255 : r);
  g = g < 0 ? 0 : (g > 255 ? 255 : g);
  b = b < 0 ? 0 : (b > 255 ? 255 : b);
  return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

static inline void blendPixel(uint16_t &dst, uint32_t rgb, float alpha) {
  if (alpha <= 0.004f) return;
  if (alpha >= 0.996f) {
    dst = pack565((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
    return;
  }
  int a = (int)(alpha * 256.0f);
  int ia = 256 - a;
  int dr = ((dst >> 11) & 31) * 255 / 31;
  int dg = ((dst >> 5) & 63) * 255 / 63;
  int db = (dst & 31) * 255 / 31;
  int sr = (rgb >> 16) & 255;
  int sg = (rgb >> 8) & 255;
  int sb = rgb & 255;
  dst = pack565((dr * ia + sr * a) >> 8, (dg * ia + sg * a) >> 8, (db * ia + sb * a) >> 8);
}

static inline uint32_t activeAccentRgb() {
  if (waitSt == WAIT_LOST) return 0xFF2438;
  if (bootBrand > 0 && bootBrand < BootAnimation::Count) {
    return BootAnimation::Brands[bootBrand].color;
  }
  return 0xDBF46C; // MotoNav 标志性酸橙荧光色
}

// 抗锯齿胶囊线段（写入指定 466x466 画布）
static void aaLine(uint16_t *buf, float ax, float ay, float bx, float by, float width, uint32_t rgb, float alpha = 1.0f) {
  float vx = bx - ax, vy = by - ay;
  float len2 = vx * vx + vy * vy;
  float r = width * 0.5f;
  int x0 = max(0, (int)floorf(fminf(ax, bx) - r - 1.0f));
  int x1 = min(LCD_WIDTH - 1, (int)ceilf(fmaxf(ax, bx) + r + 1.0f));
  int y0 = max(0, (int)floorf(fminf(ay, by) - r - 1.0f));
  int y1 = min(LCD_HEIGHT - 1, (int)ceilf(fmaxf(ay, by) + r + 1.0f));
  for (int y = y0; y <= y1; ++y) {
    float py = y + 0.5f;
    uint16_t *row = buf + y * LCD_WIDTH;
    for (int x = x0; x <= x1; ++x) {
      float px = x + 0.5f;
      float t = len2 > 1e-4f ? clampf(((px - ax) * vx + (py - ay) * vy) / len2, 0.0f, 1.0f) : 0.0f;
      float dx = px - ax - t * vx;
      float dy = py - ay - t * vy;
      float cov = clampf(r + 0.5f - sqrtf(dx * dx + dy * dy), 0.0f, 1.0f);
      if (cov > 0.0f) blendPixel(row[x], rgb, cov * alpha);
    }
  }
}

// 抗锯齿圆环/圆弧（角度制，0° = +X 右，90° = +Y 下）
static void aaArc(uint16_t *buf, float cx, float cy, float rad, float a0Deg, float a1Deg, float width, uint32_t rgb, float alpha = 1.0f) {
  float hw = width * 0.5f;
  float aMid = 0.5f * (a0Deg + a1Deg) * (PI / 180.0f);
  float aHalf = 0.5f * (a1Deg - a0Deg) * (PI / 180.0f);
  bool fullCircle = (a1Deg - a0Deg) >= 359.9f;
  float mx = cosf(aMid), my = sinf(aMid), cosH = cosf(aHalf);
  float e0x = cx + rad * cosf(a0Deg * (PI / 180.0f)), e0y = cy + rad * sinf(a0Deg * (PI / 180.0f));
  float e1x = cx + rad * cosf(a1Deg * (PI / 180.0f)), e1y = cy + rad * sinf(a1Deg * (PI / 180.0f));

  int x0 = max(0, (int)floorf(cx - rad - hw - 1.5f));
  int x1 = min(LCD_WIDTH - 1, (int)ceilf(cx + rad + hw + 1.5f));
  int y0 = max(0, (int)floorf(cy - rad - hw - 1.5f));
  int y1 = min(LCD_HEIGHT - 1, (int)ceilf(cy + rad + hw + 1.5f));

  for (int y = y0; y <= y1; ++y) {
    float dy = y + 0.5f - cy;
    uint16_t *row = buf + y * LCD_WIDTH;
    for (int x = x0; x <= x1; ++x) {
      float dx = x + 0.5f - cx;
      float r = sqrtf(dx * dx + dy * dy);
      if (fabsf(r - rad) > hw + 1.2f && fullCircle) continue;
      float d;
      if (fullCircle || (dx * mx + dy * my >= r * cosH)) {
        d = fabsf(r - rad);
      } else {
        float px = x + 0.5f, py = y + 0.5f;
        float d0 = (px - e0x) * (px - e0x) + (py - e0y) * (py - e0y);
        float d1 = (px - e1x) * (px - e1x) + (py - e1y) * (py - e1y);
        d = sqrtf(fminf(d0, d1));
      }
      float cov = clampf(hw + 0.5f - d, 0.0f, 1.0f);
      if (cov > 0.0f) blendPixel(row[x], rgb, cov * alpha);
    }
  }
}

static void aaCircleFill(uint16_t *buf, float cx, float cy, float rad, uint32_t rgb, float alpha = 1.0f) {
  int x0 = max(0, (int)floorf(cx - rad - 1.0f));
  int x1 = min(LCD_WIDTH - 1, (int)ceilf(cx + rad + 1.0f));
  int y0 = max(0, (int)floorf(cy - rad - 1.0f));
  int y1 = min(LCD_HEIGHT - 1, (int)ceilf(cy + rad + 1.0f));
  for (int y = y0; y <= y1; ++y) {
    float dy = y + 0.5f - cy;
    uint16_t *row = buf + y * LCD_WIDTH;
    for (int x = x0; x <= x1; ++x) {
      float dx = x + 0.5f - cx;
      float cov = clampf(rad + 0.5f - sqrtf(dx * dx + dy * dy), 0.0f, 1.0f);
      if (cov > 0.0f) blendPixel(row[x], rgb, cov * alpha);
    }
  }
}

static void aaRoundBox(uint16_t *buf, float rx, float ry, float rw, float rh, float rad, uint32_t fillRgb, float fillA, uint32_t strokeRgb = 0, float strokeA = 0.0f) {
  int x0 = max(0, (int)floorf(rx - 1.0f));
  int x1 = min(LCD_WIDTH - 1, (int)ceilf(rx + rw + 1.0f));
  int y0 = max(0, (int)floorf(ry - 1.0f));
  int y1 = min(LCD_HEIGHT - 1, (int)ceilf(ry + rh + 1.0f));
  float hxw = rw * 0.5f - rad, hyw = rh * 0.5f - rad;
  float mx = rx + rw * 0.5f, my = ry + rh * 0.5f;
  for (int y = y0; y <= y1; ++y) {
    float qy = fabsf(y + 0.5f - my) - hyw;
    uint16_t *row = buf + y * LCD_WIDTH;
    for (int x = x0; x <= x1; ++x) {
      float qx = fabsf(x + 0.5f - mx) - hxw;
      float outX = fmaxf(qx, 0.0f), outY = fmaxf(qy, 0.0f);
      float sdf = sqrtf(outX * outX + outY * outY) + fminf(fmaxf(qx, qy), 0.0f) - rad;
      if (fillA > 0.0f) {
        float fc = clampf(0.5f - sdf, 0.0f, 1.0f);
        if (fc > 0.0f) blendPixel(row[x], fillRgb, fc * fillA);
      }
      if (strokeA > 0.0f) {
        float sc = clampf(0.65f - fabsf(sdf + 0.5f), 0.0f, 1.0f);
        if (sc > 0.0f) blendPixel(row[x], strokeRgb, sc * strokeA);
      }
    }
  }
}

// 锥形机械指针（带立体投影）
static void drawTaperedNeedle(uint16_t *buf, float pivX, float pivY, float angleRad, float rTail, float rTip, float wTail, float wTip, uint32_t rgb) {
  float cs = cosf(angleRad), sn = sinf(angleRad);
  float len = rTip - rTail;
  if (len <= 1.0f) return;

  auto pass = [&](float ox, float oy, uint32_t col, float alpha) {
    float ax = pivX + ox + cs * rTail, ay = pivY + oy + sn * rTail;
    float bx = pivX + ox + cs * rTip,  by = pivY + oy + sn * rTip;
    float maxW = fmaxf(wTail, wTip);
    int x0 = max(0, (int)floorf(fminf(ax, bx) - maxW - 2.0f));
    int x1 = min(LCD_WIDTH - 1, (int)ceilf(fmaxf(ax, bx) + maxW + 2.0f));
    int y0 = max(0, (int)floorf(fminf(ay, by) - maxW - 2.0f));
    int y1 = min(LCD_HEIGHT - 1, (int)ceilf(fmaxf(ay, by) + maxW + 2.0f));
    for (int y = y0; y <= y1; ++y) {
      float py = y + 0.5f - (pivY + oy);
      uint16_t *row = buf + y * LCD_WIDTH;
      for (int x = x0; x <= x1; ++x) {
        float px = x + 0.5f - (pivX + ox);
        float along = px * cs + py * sn;
        float perp = fabsf(-px * sn + py * cs);
        float u = clampf((along - rTail) / len, 0.0f, 1.0f);
        float hw = (wTail + (wTip - wTail) * u) * 0.5f;
        float endDist = along < rTail ? (rTail - along) : (along > rTip ? (along - rTip) : 0.0f);
        float d = endDist > 0.0f ? sqrtf(endDist * endDist + fmaxf(0.0f, perp - hw) * fmaxf(0.0f, perp - hw)) - (endDist > 0 ? 0 : 0) : (perp - hw);
        if (along < rTail || along > rTip) {
          float capX = clampf(along, rTail, rTip);
          float dx = along - capX;
          d = sqrtf(dx * dx + perp * perp) - hw;
        }
        float cov = clampf(0.5f - d, 0.0f, 1.0f);
        if (cov > 0.0f) blendPixel(row[x], col, cov * alpha);
      }
    }
  };

  pass(2.0f, 3.0f, 0x000000, 0.65f); // 投影
  pass(0.0f, 0.0f, rgb, 1.0f);       // 针体
}

// ============================================================================
// 高精度几何计时数字 SDF（Bahnschrift / DIN 比例，垂直金属钛白渐变）
// ============================================================================
static inline float sdSeg(float px, float py, float ax, float ay, float bx, float by) {
  float vx = bx - ax, vy = by - ay;
  float t = clampf(((px - ax) * vx + (py - ay) * vy) / (vx * vx + vy * vy + 1e-6f), 0.0f, 1.0f);
  float dx = px - ax - t * vx, dy = py - ay - t * vy;
  return sqrtf(dx * dx + dy * dy);
}

static inline float sdArc2D(float px, float py, float cx, float cy, float rad, float a0Deg, float a1Deg) {
  float dx = px - cx, dy = py - cy;
  float r = sqrtf(dx * dx + dy * dy);
  if ((a1Deg - a0Deg) >= 359.9f) return fabsf(r - rad);
  float aMid = 0.5f * (a0Deg + a1Deg) * (PI / 180.0f);
  float aHalf = 0.5f * (a1Deg - a0Deg) * (PI / 180.0f);
  if (dx * cosf(aMid) + dy * sinf(aMid) >= r * cosf(aHalf)) return fabsf(r - rad);
  float r0 = a0Deg * (PI / 180.0f), r1 = a1Deg * (PI / 180.0f);
  float d0 = (px - (cx + rad * cosf(r0))) * (px - (cx + rad * cosf(r0))) + (py - (cy + rad * sinf(r0))) * (py - (cy + rad * sinf(r0)));
  float d1 = (px - (cx + rad * cosf(r1))) * (px - (cx + rad * cosf(r1))) + (py - (cy + rad * sinf(r1))) * (py - (cy + rad * sinf(r1)));
  return sqrtf(fminf(d0, d1));
}

static float chronoDigitDist(int digit, float u, float v) {
  const float xL = 7.5f, xR = 40.5f, xC = 24.0f, R = 16.5f;
  const float yT = 7.5f, yB = 74.5f, yM = 41.0f;
  float d = 1e6f;
  switch (digit) {
    case 0:
      d = fminf(d, sdArc2D(u, v, xC, yT + R, R, 180.f, 360.f));
      d = fminf(d, sdArc2D(u, v, xC, yB - R, R, 0.f, 180.f));
      d = fminf(d, sdSeg(u, v, xL, yT + R, xL, yB - R));
      d = fminf(d, sdSeg(u, v, xR, yT + R, xR, yB - R));
      break;
    case 1:
      d = fminf(d, sdSeg(u, v, xC - 10.f, yT + 9.5f, xC + 3.f, yT));
      d = fminf(d, sdSeg(u, v, xC + 3.f, yT, xC + 3.f, yB));
      break;
    case 2:
      d = fminf(d, sdArc2D(u, v, xC, yT + R, R, 195.f, 396.f));
      d = fminf(d, sdSeg(u, v, xC + R * cosf(36.f * PI / 180.f), yT + R + R * sinf(36.f * PI / 180.f), xL, yB));
      d = fminf(d, sdSeg(u, v, xL, yB, xR, yB));
      break;
    case 3:
      d = fminf(d, sdArc2D(u, v, xC, 23.3f, 15.8f, 198.f, 450.f));
      d = fminf(d, sdSeg(u, v, xC - 6.f, 39.1f, xC, 39.1f));
      d = fminf(d, sdArc2D(u, v, xC, 56.8f, 17.7f, -90.f, 162.f));
      break;
    case 4:
      d = fminf(d, sdSeg(u, v, xC + 8.f, yT, xL - 1.f, 54.f));
      d = fminf(d, sdSeg(u, v, xL - 1.f, 54.f, xR + 2.f, 54.f));
      d = fminf(d, sdSeg(u, v, xC + 8.f, yT, xC + 8.f, yB));
      break;
    case 5:
      d = fminf(d, sdSeg(u, v, xL + 1.5f, yT, xR - 1.5f, yT));
      d = fminf(d, sdSeg(u, v, xL + 1.5f, yT, xL + 1.5f, 38.5f));
      d = fminf(d, sdSeg(u, v, xL + 1.5f, 38.5f, 13.7f, 41.8f));
      d = fminf(d, sdArc2D(u, v, xC, 56.5f, 18.0f, -125.f, 158.f));
      break;
    case 6:
      d = fminf(d, sdArc2D(u, v, xC, yB - R, R, 0.f, 360.f));
      d = fminf(d, sdSeg(u, v, xL, yT + R, xL, yB - R));
      d = fminf(d, sdArc2D(u, v, xC, yT + R, R, 180.f, 338.f));
      break;
    case 7:
      d = fminf(d, sdSeg(u, v, xL, yT, xR, yT));
      d = fminf(d, sdSeg(u, v, xR, yT, xC - 5.f, yB));
      break;
    case 8:
      d = fminf(d, sdArc2D(u, v, xC, 23.3f, 15.8f, 0.f, 360.f));
      d = fminf(d, sdArc2D(u, v, xC, 56.8f, 17.7f, 0.f, 360.f));
      break;
    case 9:
      d = fminf(d, sdArc2D(u, v, xC, yT + R, R, 0.f, 360.f));
      d = fminf(d, sdSeg(u, v, xR, yT + R, xR, yB - R));
      d = fminf(d, sdArc2D(u, v, xC, yB - R, R, 0.f, 158.f));
      break;
    default: // '-' 未同步占位
      d = sdSeg(u, v, xL + 4.f, yM, xR - 4.f, yM);
      break;
  }
  return d;
}

static void stampChronoDigit(uint16_t *buf, int x0, int y0, int digit) {
  const int Wd = 48, Hd = 82;
  const float hw = 5.4f;
  for (int dy = 0; dy < Hd; ++dy) {
    int py = y0 + dy;
    if (py < 0 || py >= LCD_HEIGHT) continue;
    float gradT = dy / (float)(Hd - 1);
    // 钛白金属渐变 #FFFFFF -> #94A3B8
    int cr = (int)(255.0f - gradT * (255 - 148));
    int cg = (int)(255.0f - gradT * (255 - 163));
    int cb = (int)(255.0f - gradT * (255 - 184));
    uint32_t col = ((uint32_t)cr << 16) | ((uint32_t)cg << 8) | (uint32_t)cb;
    uint16_t *row = buf + py * LCD_WIDTH;
    for (int dx = 0; dx < Wd; ++dx) {
      int px = x0 + dx;
      if (px < 0 || px >= LCD_WIDTH) continue;
      float dist = chronoDigitDist(digit, dx + 0.5f, dy + 0.5f);
      float cov = clampf(hw + 0.55f - dist, 0.0f, 1.0f);
      if (cov > 0.0f) blendPixel(row[px], col, cov);
    }
  }
}

// ============================================================================
// 一次性构建 466x466 静态 3D 机械镂空表盘底图（缓存于 PSRAM）
// ============================================================================
static void ensureDialBg() {
  if (dialBg) return;
  dialBg = (uint16_t *)heap_caps_malloc((size_t)LCD_WIDTH * LCD_HEIGHT * 2, MALLOC_CAP_SPIRAM);
  if (!dialBg) return;

  // 1. 太阳纹深曜石内盘 + 阶梯拉丝枪灰外圈（带抖动消除 RGB565 色带）
  for (int y = 0; y < LCD_HEIGHT; ++y) {
    float dy = y + 0.5f - CY;
    uint16_t *row = dialBg + y * LCD_WIDTH;
    for (int x = 0; x < LCD_WIDTH; ++x) {
      float dx = x + 0.5f - CX;
      float r = sqrtf(dx * dx + dy * dy);
      if (r > 233.5f) {
        row[x] = 0;
        continue;
      }
      float dither = (((x ^ y) & 1) ? 0.45f : -0.45f);
      int cr, cg, cb;
      if (r >= 198.0f) {
        // 斜向金属拉丝外圈 (#232830 -> #0E1014 -> #1E232B)
        float diag = clampf((x + y) / (float)(LCD_WIDTH + LCD_HEIGHT), 0.0f, 1.0f);
        float v = fabsf(diag - 0.5f) * 2.0f; // 两端亮、中段深
        cr = (int)(14.0f + v * 20.0f + dither);
        cg = (int)(16.0f + v * 23.0f + dither);
        cb = (int)(20.0f + v * 27.0f + dither);
      } else {
        // 偏心太阳纹内盘 (#14181E -> #050608)
        float sdx = x + 0.5f - CX, sdy = y + 0.5f - (CY - 30.0f);
        float sr = clampf(sqrtf(sdx * sdx + sdy * sdy) / 200.0f, 0.0f, 1.0f);
        cr = (int)(20.0f - sr * 15.0f + dither);
        cg = (int)(24.0f - sr * 18.0f + dither);
        cb = (int)(30.0f - sr * 22.0f + dither);
      }
      row[x] = pack565(cr, cg, cb);
    }
  }

  // 内圈高光金属倒角环 (R = 198) + 顶部蓝宝石边缘高光
  aaArc(dialBg, CX, CY, 198.0f, 0.0f, 360.0f, 1.4f, 0xFFFFFF, 0.24f);
  aaArc(dialBg, CX, CY, 232.0f, -155.0f, -25.0f, 1.4f, 0xFFFFFF, 0.10f);

  // 2. 外圈 120 道精密计时码表刻度 + 数字
  for (int i = 0; i < 120; ++i) {
    float aDeg = i * 3.0f - 90.0f;
    float aRad = aDeg * (PI / 180.0f);
    bool isTen = (i % 10 == 0);
    bool isTwo = (i % 2 == 0);
    float rIn = isTen ? 202.0f : (isTwo ? 208.0f : 213.0f);
    float rOut = 223.0f;
    uint32_t col = isTen ? 0xF1F5F9 : 0xFFFFFF;
    float alp = isTen ? 0.95f : (isTwo ? 0.32f : 0.13f);
    float w = isTen ? 2.0f : 0.95f;
    aaLine(dialBg, CX + cosf(aRad) * rIn, CY + sinf(aRad) * rIn,
                   CX + cosf(aRad) * rOut, CY + sinf(aRad) * rOut, w, col, alp);

    if (isTen && i != 30 && i != 60 && i != 90) {
      char numBuf[4];
      int val = (i == 0) ? 60 : (i / 10) * 5;
      snprintf(numBuf, sizeof(numBuf), "%02d", val);
      int nx = (int)lroundf(CX + cosf(aRad) * 182.0f);
      int ny = (int)lroundf(CY + sinf(aRad) * 182.0f) - 5;
      uint16_t nc = (i == 0) ? pack565(255, 89, 23) : pack565(120, 130, 145);
      SmoothFont::drawTextCentered(dialBg, LCD_WIDTH, LCD_HEIGHT, numBuf, nx, ny, 1, nc);
    }
  }

  // 3. 横向金属机械桥板 (y = 216..250，严格裁切在 R <= 197.5 内)
  for (int y = 216; y <= 250; ++y) {
    float dy = y + 0.5f - CY;
    float maxDx = sqrtf(fmaxf(0.0f, 197.4f * 197.4f - dy * dy));
    int x0 = max(0, (int)ceilf(CX - maxDx));
    int x1 = min(LCD_WIDTH - 1, (int)floorf(CX + maxDx));
    float t = (y - 216) / 34.0f;
    int br = (int)(38.0f - t * 27.0f);
    int bg = (int)(44.0f - t * 31.0f);
    int bb = (int)(54.0f - t * 37.0f);
    if (y == 216) { br = 78; bg = 88; bb = 102; }       // 上沿高光倒角
    else if (y == 250) { br = 5; bg = 6; bb = 8; }      // 下沿暗部投影
    uint16_t bc = pack565(br, bg, bb);
    uint16_t *row = dialBg + y * LCD_WIDTH;
    for (int x = x0; x <= x1; ++x) row[x] = bc;
  }

  // 左右两侧一字机械沉头螺丝 (x = 58, 408, y = 233)
  const float screwXs[2] = {58.0f, 408.0f};
  for (int i = 0; i < 2; ++i) {
    float sx = screwXs[i];
    aaCircleFill(dialBg, sx, 233.0f, 6.6f, 0x0A0C10, 1.0f);
    aaArc(dialBg, sx, 233.0f, 6.5f, 0.0f, 360.0f, 1.2f, 0xFFFFFF, 0.28f);
    aaLine(dialBg, sx - 3.6f, 233.0f, sx + 3.6f, 233.0f, 1.2f, 0xFFFFFF, 0.26f);
  }

  // 桥板中央下沉式光学棱镜窗框
  aaRoundBox(dialBg, CX - 118.0f, 222.0f, 236.0f, 22.0f, 5.0f, 0x050709, 1.0f, 0xFFFFFF, 0.16f);

  // 4. 下半盘纯粹逆跳电量扇形刻度 (0 · 25 · 50 · 75 · 100，无多余文字)
  const float pivX = CX, pivY = 384.0f, fanR = 98.0f;
  const float fanStart = -144.0f, fanEnd = -36.0f;
  for (int i = 0; i <= 24; ++i) {
    float f = i / 24.0f;
    float aDeg = fanStart + f * (fanEnd - fanStart);
    float aRad = aDeg * (PI / 180.0f);
    bool isMaj = (i % 6 == 0);
    bool isRes = (i <= 4);
    float r1 = isMaj ? (fanR - 14.0f) : (fanR - 7.0f);
    float r2 = fanR;
    uint32_t tc = isRes ? 0xFF2438 : (isMaj ? 0xF1F5F9 : 0xFFFFFF);
    float ta = isRes ? 0.95f : (isMaj ? 0.95f : 0.28f);
    aaLine(dialBg, pivX + cosf(aRad) * r1, pivY + sinf(aRad) * r1,
                   pivX + cosf(aRad) * r2, pivY + sinf(aRad) * r2, isMaj ? 2.4f : 1.1f, tc, ta);

    if (isMaj) {
      char lbl[8];
      snprintf(lbl, sizeof(lbl), "%d", (int)lroundf(f * 100.0f));
      int lx = (int)lroundf(pivX + cosf(aRad) * (fanR + 14.0f));
      int ly = (int)lroundf(pivY + sinf(aRad) * (fanR + 14.0f)) - 5;
      uint16_t lc = isRes ? pack565(255, 36, 56) : pack565(162, 174, 190);
      SmoothFont::drawTextCentered(dialBg, LCD_WIDTH, LCD_HEIGHT, lbl, lx, ly, 1, lc);
    }
  }

  // 扇形内沿导引细弧
  aaArc(dialBg, pivX, pivY, fanR - 18.0f, fanStart, fanEnd, 1.0f, 0xFFFFFF, 0.09f);

  // 底部左右极简换页微点 (y = 416)
  aaCircleFill(dialBg, CX - 26.0f, 416.0f, 2.0f, 0xFFFFFF, 0.24f);
  aaCircleFill(dialBg, CX + 26.0f, 416.0f, 2.0f, 0xFFFFFF, 0.24f);
}

// 刷新每分钟变化一次的顶部品牌日期行 + 巨幅时钟缓存块
static void updateTimeStrip(uint32_t now) {
  if (!dialBg) ensureDialBg();
  if (!dialBg) return;
  if (!timeStrip) {
    timeStrip = (uint16_t *)heap_caps_malloc((size_t)STRIP_W * STRIP_H * 2, MALLOC_CAP_SPIRAM);
  }

  HomeClock::Reading rd = {};
  char tStr[6], dStr[11];
  const bool valid = homeClock.format(now, tStr, dStr);
  if (valid) homeClock.read(now, rd);
  memcpy(homeClockTime, tStr, sizeof(tStr));
  memcpy(homeClockDate, dStr, sizeof(dStr));

  const int64_t mKey = homeClock.minuteKey(now);
  if (timeStrip && mKey == cachedMinuteKey && valid == cachedValid) return;
  cachedMinuteKey = mKey;
  cachedValid = valid;

  // 临时借用 fb 的 STRIP 区域基于 dialBg 渲染，再拷入 timeStrip 缓存
  uint16_t *fb = gfx->getFramebuffer();
  if (!fb) return;
  for (int r = 0; r < STRIP_H; ++r) {
    memcpy(fb + (STRIP_Y + r) * LCD_WIDTH + STRIP_X,
           dialBg + (STRIP_Y + r) * LCD_WIDTH + STRIP_X,
           STRIP_W * 2);
  }

  // 1. 顶部精简标题行：去掉 SAT，仅显示 "MOTONAV · MM.DD"
  uint16_t hdrCol = pack565(132, 144, 160);
  if (valid) {
    char leftTxt[] = "M O T O N A V";
    char rightTxt[12];
    snprintf(rightTxt, sizeof(rightTxt), "%02d.%02d", rd.month, rd.day);
    int wL = SmoothFont::measureWidth(leftTxt, 1);
    int wR = SmoothFont::measureWidth(rightTxt, 1);
    int gap = 16;
    int totW = wL + gap + wR;
    int sx = CX - totW / 2;
    SmoothFont::drawText(fb, LCD_WIDTH, LCD_HEIGHT, leftTxt, sx, 85, 1, hdrCol);
    aaCircleFill(fb, sx + wL + gap * 0.5f, 90.5f, 1.6f, 0x8490A0, 0.85f);
    SmoothFont::drawText(fb, LCD_WIDTH, LCD_HEIGHT, rightTxt, sx + wL + gap, 85, 1, hdrCol);
  } else {
    SmoothFont::drawTextCentered(fb, LCD_WIDTH, LCD_HEIGHT, "M O T O N A V", CX, 85, 1, hdrCol);
  }

  // 2. 巨幅几何计时时钟 HH:MM (y = 112..194)
  const int dY = 112;
  const int d0 = valid ? (tStr[0] - '0') : -1;
  const int d1 = valid ? (tStr[1] - '0') : -1;
  const int d2 = valid ? (tStr[3] - '0') : -1;
  const int d3 = valid ? (tStr[4] - '0') : -1;

  // 总宽 = 48 + 6 + 48 + 20(冒号) + 48 + 6 + 48 = 224，居中起点 CX - 112 = 121
  const int baseX = CX - 112;
  stampChronoDigit(fb, baseX,       dY, d0);
  stampChronoDigit(fb, baseX + 54,  dY, d1);
  aaCircleFill(fb, CX, dY + 27.0f, 4.2f, 0xE2E8F0, 0.95f);
  aaCircleFill(fb, CX, dY + 55.0f, 4.2f, 0xE2E8F0, 0.95f);
  stampChronoDigit(fb, baseX + 122, dY, d2);
  stampChronoDigit(fb, baseX + 176, dY, d3);

  if (timeStrip) {
    for (int r = 0; r < STRIP_H; ++r) {
      memcpy(timeStrip + r * STRIP_W,
             fb + (STRIP_Y + r) * LCD_WIDTH + STRIP_X,
             STRIP_W * 2);
    }
  }
}

// 合成完整一帧到当前 Framebuffer
static void renderFrame(uint32_t now) {
  uint16_t *fb = gfx->getFramebuffer();
  if (!fb) return;
  ensureDialBg();
  if (!dialBg) return;

  // 1. 恢复静态表盘底图
  memcpy(fb, dialBg, (size_t)LCD_WIDTH * LCD_HEIGHT * 2);

  // 2. 贴入顶部日期 + 巨幅时钟块
  updateTimeStrip(now);
  if (timeStrip) {
    for (int r = 0; r < STRIP_H; ++r) {
      memcpy(fb + (STRIP_Y + r) * LCD_WIDTH + STRIP_X,
             timeStrip + r * STRIP_W,
             STRIP_W * 2);
    }
  }

  const uint32_t accRgb = activeAccentRgb();

  // 3. 中央机械桥板：光学棱镜连接状态窗
  const bool pairingState = bleConnected && !bleAuthed && waitSt != WAIT_LOST;
  uint32_t prismRgb = 0x475569;
  float slitAlpha = 0.38f;
  String statusLabel;

  if (waitSt == WAIT_LOST) {
    prismRgb = 0xFF2438;
    slitAlpha = 0.30f + 0.70f * fabsf(sinf(now * 0.0045f));
    statusLabel = "LINK LOST";
  } else if (waitSt == WAIT_READY || (bleConnected && bleAuthed)) {
    prismRgb = accRgb;
    slitAlpha = 1.0f;
    statusLabel = String("LINKED  ") + bleName;
  } else if (pairingState) {
    prismRgb = 0xFFA800;
    slitAlpha = 0.30f + 0.70f * fabsf(sinf(now * 0.0045f));
    statusLabel = String("PAIRING  ") + bleName;
  } else {
    prismRgb = 0x475569;
    slitAlpha = 0.38f;
    statusLabel = String("STANDBY  ") + bleName;
  }

  const float prismX = CX - 118.0f;
  // 棱镜微光晕 + 实体光条
  if (slitAlpha > 0.45f) {
    aaRoundBox(fb, prismX + 6.0f, 227.0f, 30.0f, 12.0f, 4.5f, prismRgb, slitAlpha * 0.25f);
  }
  aaRoundBox(fb, prismX + 8.0f, 229.0f, 26.0f, 8.0f, 3.0f, prismRgb, slitAlpha);

  uint16_t stTxtCol = (waitSt == WAIT_NOLINK && !pairingState) ? pack565(148, 163, 184) : pack565(244, 247, 250);
  SmoothFont::drawText(fb, LCD_WIDTH, LCD_HEIGHT, statusLabel.c_str(), (int)(prismX + 42.0f), 227, 1, stTxtCol);

  // 4. 计算开机/唤醒电门扫表过渡曲线与平滑阻尼电量
  float targetBat = (batPct >= 0) ? clampf(batPct / 100.0f, 0.0f, 1.0f) : (usbIn ? 1.0f : 0.0f);
  if (shownBatNorm < 0.0f) shownBatNorm = targetBat;
  else shownBatNorm += (targetBat - shownBatNorm) * 0.22f;

  float dispBat = shownBatNorm;
  bool sweeping = false;
  if (sweepInited && !sliding) {
    uint32_t dt = now - sweepStartMs;
    if (dt < 450U) {
      float p = dt / 450.0f;
      dispBat = 1.0f - (1.0f - p) * (1.0f - p) * (1.0f - p);
      sweeping = true;
    } else if (dt < 1100U) {
      float p = (dt - 450U) / 650.0f;
      float ease = p < 0.5f ? (2.0f * p * p) : (1.0f - powf(-2.0f * p + 2.0f, 2.0f) * 0.5f);
      dispBat = 1.0f - (1.0f - shownBatNorm) * ease;
      sweeping = true;
    }
  }

  // 5. 下半盘逆跳机械电量指针（充电时转为冰青色，平时为赛事朱红橙）
  const float pivX = CX, pivY = 384.0f, fanR = 98.0f;
  const float pDeg = -144.0f + dispBat * 108.0f;
  const uint32_t needleRgb = batChg ? 0x38BDF8 : 0xFF5917;
  drawTaperedNeedle(fb, pivX, pivY, pDeg * (PI / 180.0f), -14.0f, fanR - 2.0f, 5.6f, 2.0f, needleRgb);

  // 逆跳轴承金属帽盖
  aaCircleFill(fb, pivX + 1.2f, pivY + 1.8f, 7.8f, 0x000000, 0.55f);
  aaCircleFill(fb, pivX, pivY, 7.5f, 0xCBD5E1, 1.0f);
  aaCircleFill(fb, pivX, pivY, 3.0f, batChg ? 0x38BDF8 : 0x0F172A, 1.0f);

  // 6. 全盘中轴镂空平衡环大秒针
  int32_t msMin = homeClock.msInMinute(now);
  float secDeg = sweeping ? (-90.0f + dispBat * 360.0f) : ((msMin / 60000.0f) * 360.0f - 90.0f);
  float secRad = secDeg * (PI / 180.0f);
  float cs = cosf(secRad), sn = sinf(secRad);

  // 秒针两段（避开 r = -13.5..-2.5 的镂空平衡圆环）
  aaLine(fb, CX - cs * 42.0f, CY - sn * 42.0f, CX - cs * 13.5f, CY - sn * 13.5f, 1.6f, accRgb, 1.0f);
  aaLine(fb, CX - cs * 2.5f,  CY - sn * 2.5f,  CX + cs * 202.0f, CY + sn * 202.0f, 1.5f, accRgb, 1.0f);
  aaArc(fb, CX - cs * 8.0f, CY - sn * 8.0f, 5.5f, 0.0f, 360.0f, 1.5f, accRgb, 1.0f);
  aaCircleFill(fb, CX, CY, 3.6f, accRgb, 1.0f);
  aaCircleFill(fb, CX, CY, 1.4f, 0x0B0D11, 1.0f);

  // 7. 底部中央当前页指示胶囊 + 断连外圈红环告警
  aaRoundBox(fb, CX - 9.0f, 414.0f, 18.0f, 4.0f, 2.0f, accRgb, 1.0f);
  if (waitSt == WAIT_LOST) drawRedRing();

  needFlush = true;
  frameDirty = false;
}

} // namespace HomeChrono

void drawHomeBattery() {
  HomeChrono::frameDirty = true;
  if (!onWaitScreen || sliding || page != 0 || inNav || screenAsleep) return;
  HomeChrono::renderFrame(millis());
}

void drawHomeWeatherSide() {
  // 精简版镂空逆跳首页不叠加侧边温度弧（右滑仍进入完整天气页）
}

void drawHomeClock(bool force) {
  const uint32_t now = millis();
  char tStr[6], dStr[11];
  homeClock.format(now, tStr, dStr);
  bool changed = (strcmp(tStr, homeClockTime) != 0 || strcmp(dStr, homeClockDate) != 0);
  memcpy(homeClockTime, tStr, sizeof(tStr));
  memcpy(homeClockDate, dStr, sizeof(dStr));
  if (force || changed) HomeChrono::frameDirty = true;
  if (!onWaitScreen || sliding || page != 0 || inNav || screenAsleep) return;
  if (force || changed) HomeChrono::renderFrame(now);
}

void animateCat() {
  if (screenAsleep) {
    HomeChrono::wasAsleep = true;
    return;
  }
  if (HomeChrono::wasAsleep) {
    HomeChrono::wasAsleep = false;
    HomeChrono::sweepStartMs = millis();
    HomeChrono::sweepInited = true;
    HomeChrono::frameDirty = true;
  }
  if (!onWaitScreen || sliding || page != 0 || inNav) return;

  static uint32_t lastFrameAt = 0;
  uint32_t now = millis();
  if (!catForce && !HomeChrono::frameDirty && (uint32_t)(now - lastFrameAt) < 33U) return;
  catForce = false;
  lastFrameAt = now;
  HomeChrono::renderFrame(now);
}

void drawPageDots() {
  if (page == 0 && inNav) return;
  if (page == 0 && !inNav) {
    uint32_t acc = HomeChrono::activeAccentRgb();
    uint16_t *fb = gfx->getFramebuffer();
    if (fb) {
      HomeChrono::aaCircleFill(fb, CX - 26.0f, 416.0f, 2.0f, 0xFFFFFF, 0.24f);
      HomeChrono::aaCircleFill(fb, CX + 26.0f, 416.0f, 2.0f, 0xFFFFFF, 0.24f);
      HomeChrono::aaRoundBox(fb, CX - 9.0f, 414.0f, 18.0f, 4.0f, 2.0f, acc, 1.0f);
    }
    return;
  }
  const int pageOrder[] = {2, 0, 1};
  for (int i = 0; i < 3; i++) {
    aaDisc(CX + (i - 1) * 20, 444, 4, page == pageOrder[i] ? C_WHITE : 0x4208);
  }
  if (page == 1) for (int i = 0; i < 3; i++) {
    aaDisc(438, CX + (i - 1) * 18, 3,
      i == FixedPageLayout::weatherRow(wxDetail) ? C_WHITE : 0x4208);
  }
}

void drawWaiting(int st) {
  waitSt = st;
  if (sliding) return;
  if (page == 2) { onWaitScreen = false; musicDirty = true; return; }
  if (page == 1) { onWaitScreen = false; wxDirty = true; return; }

  // 首次上电绘制前若尚未轮询过 AXP2101，先读一次真实电量
  if (batPct < 0 && pmuOK && batAt == 0) batPoll();

  onWaitScreen = true;
  uint32_t now = millis();
  if (!HomeChrono::sweepInited) {
    HomeChrono::sweepInited = true;
    HomeChrono::sweepStartMs = now;
  }
  HomeChrono::frameDirty = true;
  catForce = true;
  HomeChrono::renderFrame(now);
}

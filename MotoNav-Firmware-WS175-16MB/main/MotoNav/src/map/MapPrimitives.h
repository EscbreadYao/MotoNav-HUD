#pragma once
// 地图模式判断、抗锯齿线条和多边形。由 MotoNav.ino 按依赖顺序包含，仅编译一次。
// 现在是否显示小地图
bool mapModeActive() {
  if (!mapOn || !inNav) return false;
  bool vecOK = mapValid && mapFrame == posFrame;
  bool rasOK = rasterValid && rasterFrame == posFrame;      // v2.5
  int st = styleIdx();
  bool coastOK = (st == ST_ATLAS_TILT) ||
                 ((st == 1 || st == ST_GTA6 || st == ST_GTA6_2D || st == ST_DASHCAM || st == ST_3D_WHITE || st == ST_BEELINE) && CoastVectorTile::compatible(posFrame));
  // v4.0 停车或暂停时手机可能不再发位置：不再 5 秒后切回箭头画面，保持地图（位置停在最后一次）
  if (!(st == ST_DRAGON || vecOK || rasOK || coastOK) || posAt == 0) return false;
  return true;                                      // v2.1 一直显示地图，路口信息放大显示在圆牌里
}

// ---- 画图工具 ----

// 粗折线（圆角连接）；屏幕外的线段直接跳过
// v2.2：只在方向变化明显的拐点补圆（直线上的点不画圆，省很多时间）；caps = 两端也画圆头
struct VicePlane { float nx, ny, c, support; uint8_t angle; };

static inline void viceBlendPixel(uint16_t *row, int x, uint16_t color, float coverage) {
  int alpha = (int)(coverage * 256.0f + 0.5f);
  if (alpha <= 0) return;
  row[x] = alpha >= 256 ? color : blendF(row[x], color, alpha);
}

void __attribute__((optimize("O3"))) viceAAQuad(const float *px, const float *py, uint16_t color) {
  struct FastPlane { float nx, ny, c, support, invNx; uint8_t angle; };
  FastPlane plane[4];
  float cx = 0, cy = 0, ymin = py[0], ymax = py[0];
  for (int i = 0; i < 4; i++) { cx += px[i]; cy += py[i]; ymin = fminf(ymin, py[i]); ymax = fmaxf(ymax, py[i]); }
  cx *= 0.25f; cy *= 0.25f;
  for (int i = 0; i < 4; i++) {
    int j = (i + 1) & 3;
    float dx = px[j] - px[i], dy = py[j] - py[i], length = sqrtf(dx * dx + dy * dy);
    if (length < 0.001f) return;
    float invLen = 1.0f / length;
    float nx = -dy * invLen, ny = dx * invLen;
    if ((cx - px[i]) * nx + (cy - py[i]) * ny < 0) { nx = -nx; ny = -ny; }
    float invNx = fabsf(nx) >= 0.00001f ? (1.0f / nx) : 0.0f;
    plane[i] = {nx, ny, -nx * px[i] - ny * py[i], (fabsf(nx) + fabsf(ny)) * 0.5f, invNx, viceCoverageAngle(nx, ny)};
  }
  uint16_t *fb = gfx->getFramebuffer();
  int ya = max(0, (int)floorf(ymin - 1)), yb = min(LCD_HEIGHT - 1, (int)ceilf(ymax + 1));
  for (int y = ya; y <= yb; y++) {
    float sy = y + 0.5f, left = 0.5f, right = LCD_WIDTH - 0.5f;
    float solidLeft = left, solidRight = right;
    bool outside = false, noSolid = false;
    float q[4];
    for (int i = 0; i < 4; i++) {
      q[i] = plane[i].ny * sy + plane[i].c;
      float nx = plane[i].nx, support = plane[i].support, invNx = plane[i].invNx;
      if (invNx == 0.0f) {
        if (q[i] <= -support) { outside = true; break; }
        if (q[i] < support) noSolid = true;
      } else if (nx > 0) {
        left = fmaxf(left, (-support - q[i]) * invNx);
        solidLeft = fmaxf(solidLeft, (support - q[i]) * invNx);
      } else {
        right = fminf(right, (-support - q[i]) * invNx);
        solidRight = fminf(solidRight, (support - q[i]) * invNx);
      }
    }
    if (outside || left > right) continue;
    int xa = max(0, (int)ceilf(left - 0.5f)), xb = min(LCD_WIDTH - 1, (int)floorf(right - 0.5f));
    int ia = max(xa, (int)ceilf(solidLeft - 0.5f)), ib = min(xb, (int)floorf(solidRight - 0.5f));
    if (noSolid || ia > ib) { ia = xb + 1; ib = xb; }
    uint16_t *row = fb + y * LCD_WIDTH;
    for (int x = xa; x <= xb;) {
      if (x == ia && ia <= ib) {
        gfx->drawFastHLine(x, y, ib - ia + 1, color);
        x = ib + 1; continue;
      }
      float sx = x + 0.5f;
      int alpha = 256;
      for (int i = 0; i < 4; i++) {
        float distance = plane[i].nx * sx + q[i];
        if (distance <= -plane[i].support) { alpha = 0; break; }
        if (distance < plane[i].support) {
          int index = (int)(128.5f + distance * 170.66667f);
          if (index < 0) index = 0; else if (index > 256) index = 256;
          int cov = viceCoverage[plane[i].angle][index];
          if (cov < alpha) alpha = cov;
        }
      }
      if (alpha) row[x] = alpha >= 256 ? color : blendF(row[x], color, alpha);
      x++;
    }
  }
}

void __attribute__((optimize("O3"))) viceAACircle(float cx, float cy, float radius, uint16_t color) {
  uint16_t *fb = gfx->getFramebuffer();
  int ya = max(0, (int)floorf(cy - radius - 1)), yb = min(LCD_HEIGHT - 1, (int)ceilf(cy + radius + 1));
  float outer = radius + 0.5f, inner = fmaxf(0, radius - 0.5f);
  for (int y = ya; y <= yb; y++) {
    float dy = y + 0.5f - cy;
    if (fabsf(dy) >= outer) continue;
    float extent = sqrtf(outer * outer - dy * dy);
    int xa = max(0, (int)ceilf(cx - extent - 0.5f)), xb = min(LCD_WIDTH - 1, (int)floorf(cx + extent - 0.5f));
    int ia = xb + 1, ib = xb;
    if (fabsf(dy) < inner) {
      float core = sqrtf(inner * inner - dy * dy);
      ia = max(xa, (int)ceilf(cx - core - 0.5f)); ib = min(xb, (int)floorf(cx + core - 0.5f));
    }
    uint16_t *row = fb + y * LCD_WIDTH;
    for (int x = xa; x <= xb;) {
      if (x == ia && ia <= ib) {
        gfx->drawFastHLine(x, y, ib - ia + 1, color);
        x = ib + 1; continue;
      }
      float dx = x + 0.5f - cx;
      viceBlendPixel(row, x, color, outer - sqrtf(dx * dx + dy * dy));
      x++;
    }
  }
}

void __attribute__((optimize("O3"))) mapPolyline(const float *xs, const float *ys, int n, float w, uint16_t c, bool caps, bool allowViceAA) {
  bool vice = (styleIdx() == 1 || styleIdx() == ST_GTA6 || styleIdx() == ST_GTA6_2D) || (allowViceAA && (is3dMinimal(styleIdx()) || styleIdx() == ST_BEELINE));
  if (vice) initViceSampling();
  float r = w / 2;
  float pdx = 0, pdy = 0;
  bool havePrev = false;
  for (int i = 0; i + 1 < n; i++) {
    float x0 = xs[i], y0 = ys[i], x1 = xs[i + 1], y1 = ys[i + 1];
    if ((x0 < -w && x1 < -w) || (x0 > LCD_WIDTH + w && x1 > LCD_WIDTH + w) ||
        (y0 < -w && y1 < -w) || (y0 > LCD_HEIGHT + w && y1 > LCD_HEIGHT + w)) continue;
    float dx = x1 - x0, dy = y1 - y0;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 0.5f) continue;
    float ux = dx / len, uy = dy / len;
    float nx = -uy * r, ny = ux * r;
    if (vice) {
      float px[4] = {x0 + nx, x0 - nx, x1 - nx, x1 + nx};
      float py[4] = {y0 + ny, y0 - ny, y1 - ny, y1 + ny};
      viceAAQuad(px, py, c);
    } else {
      gfx->fillTriangle(x0 + nx, y0 + ny, x0 - nx, y0 - ny, x1 + nx, y1 + ny, c);
      gfx->fillTriangle(x0 - nx, y0 - ny, x1 - nx, y1 - ny, x1 + nx, y1 + ny, c);
    }
    if (r >= (allowViceAA ? 1.5f : 3.2f)) {
      if (havePrev ? (vice || ux * pdx + uy * pdy < 0.97f) : caps) {
        if (vice) viceAACircle(x0, y0, r, c); else gfx->fillCircle(x0, y0, r, c);
      }
      if (caps && i + 2 == n) {
        if (vice) viceAACircle(x1, y1, r, c); else gfx->fillCircle(x1, y1, r, c);
      }
    }
    pdx = ux; pdy = uy; havePrev = true;
  }
}

// 实心多边形（扫描线，奇偶规则：预计算斜率倒数 + 圆形裁切 + 直接帧缓冲 32-bit 填充）
void __attribute__((optimize("O3"))) mapFillPoly(const float *xs, const float *ys, int n, uint16_t c) {
  if (n < 3) return;
  float ymin = 1e9f, ymax = -1e9f, xmin = 1e9f, xmax = -1e9f;
  for (int i = 0; i < n; i++) {
    ymin = fminf(ymin, ys[i]); ymax = fmaxf(ymax, ys[i]);
    xmin = fminf(xmin, xs[i]); xmax = fmaxf(xmax, xs[i]);
  }
  if (ymax < 0 || ymin >= LCD_HEIGHT || xmax < 0 || xmin >= LCD_WIDTH) return;
  int y0 = max(0, (int)ceilf(ymin - 0.5f)), y1 = min(LCD_HEIGHT - 1, (int)floorf(ymax - 0.5f));
  if (y0 > y1) return;

  struct PolyEdge { float ylo, yhi, x0, y0, invSlope; };
  static PolyEdge edges[512];
  int edgeN = 0;
  const bool useEdgeCache = (n <= 512);
  if (useEdgeCache) {
    for (int i = 0, j = n - 1; i < n; j = i++) {
      float ya = ys[j], yb = ys[i];
      if (ya == yb) continue;
      float ylo = fminf(ya, yb), yhi = fmaxf(ya, yb);
      if (yhi <= y0 + 0.5f || ylo > y1 + 0.5f) continue;
      edges[edgeN++] = {ylo, yhi, xs[j], ya, (xs[i] - xs[j]) / (yb - ya)};
    }
    if (edgeN == 0) return;
  }

  uint16_t *fb = gfx->getFramebuffer();
  const uint32_t c32 = ((uint32_t)c << 16) | c;
  static float xs_hit[256];
  for (int y = y0; y <= y1; y++) {
    const int cLeft = mapCircleRows.left[y], cRight = mapCircleRows.right[y];
    if (cLeft > cRight) continue;
    float sy = y + 0.5f;
    int k = 0;
    if (useEdgeCache) {
      for (int i = 0; i < edgeN; i++) {
        const PolyEdge &e = edges[i];
        if (e.ylo <= sy && e.yhi > sy) {
          if (k < 256) xs_hit[k++] = e.x0 + (sy - e.y0) * e.invSlope;
        }
      }
    } else {
      for (int i = 0, j = n - 1; i < n; j = i++) {
        float ya = ys[j], yb = ys[i];
        if ((ya <= sy && yb > sy) || (yb <= sy && ya > sy)) {
          if (k < 256) xs_hit[k++] = xs[j] + (sy - ya) * (xs[i] - xs[j]) / (yb - ya);
        }
      }
    }
    for (int a = 1; a < k; a++) {               // 插入排序（交点通常很少）
      float v = xs_hit[a]; int b = a - 1;
      while (b >= 0 && xs_hit[b] > v) { xs_hit[b + 1] = xs_hit[b]; b--; }
      xs_hit[b + 1] = v;
    }
    uint16_t *row = fb ? (fb + y * LCD_WIDTH) : nullptr;
    for (int a = 0; a + 1 < k; a += 2) {
      int xa = max(cLeft, (int)ceilf(xs_hit[a] - 0.5f));
      int xb = min(cRight, (int)floorf(xs_hit[a + 1] - 0.5f));
      if (xb < xa) continue;
      if (row) {
        int x = xa;
        if ((x & 1) && x <= xb) { row[x++] = c; }
        uint32_t *p32 = (uint32_t *)(row + x);
        while (x + 1 <= xb) { *p32++ = c32; x += 2; }
        if (x <= xb) row[x] = c;
      } else {
        gfx->drawFastHLine(xa, y, xb - xa + 1, c);
      }
    }
  }
}

// 车头箭头（白色，深色描边）
void drawPlayer(float x, float y) {
  // v3.9 车头箭头缩小到原来的约 70%（3D 极简领航白天用深炭黑箭头，夜间用纯白箭头）
  const bool lightStyle = (styleIdx() == ST_HUD_3D && !nightOn);
  if (styleIdx() == ST_BEELINE) {
    uint16_t *fb = gfx->getFramebuffer();
    if (fb) {
      auto sdTri = [](float px, float py, float x0, float y0, float x1, float y1, float x2, float y2) -> float {
        float e0x = x1 - x0, e0y = y1 - y0, v0x = px - x0, v0y = py - y0;
        float e1x = x2 - x1, e1y = y2 - y1, v1x = px - x1, v1y = py - y1;
        float e2x = x0 - x2, e2y = y0 - y2, v2x = px - x2, v2y = py - y2;
        auto cl = [](float t) { return t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t); };
        float t0 = cl((v0x * e0x + v0y * e0y) / (e0x * e0x + e0y * e0y));
        float t1 = cl((v1x * e1x + v1y * e1y) / (e1x * e1x + e1y * e1y));
        float t2 = cl((v2x * e2x + v2y * e2y) / (e2x * e2x + e2y * e2y));
        float p0x = v0x - e0x * t0, p0y = v0y - e0y * t0;
        float p1x = v1x - e1x * t1, p1y = v1y - e1y * t1;
        float p2x = v2x - e2x * t2, p2y = v2y - e2y * t2;
        float s = (e0x * e2y - e0y * e2x) >= 0.0f ? 1.0f : -1.0f;
        float d0x = p0x * p0x + p0y * p0y, d0y = s * (v0x * e0y - v0y * e0x);
        float d1x = p1x * p1x + p1y * p1y, d1y = s * (v1x * e1y - v1y * e1x);
        float d2x = p2x * p2x + p2y * p2y, d2y = s * (v2x * e2y - v2y * e2x);
        float dx = fminf(d0x, fminf(d1x, d2x));
        float dy = fminf(d0y, fminf(d1y, d2y));
        return -sqrtf(dx) * (dy >= 0.0f ? 1.0f : -1.0f);
      };
      int x0 = max(0, (int)floorf(x - 19)), x1 = min(LCD_WIDTH - 1, (int)ceilf(x + 19));
      int y0 = max(0, (int)floorf(y - 18)), y1 = min(LCD_HEIGHT - 1, (int)ceilf(y + 16));
      for (int iy = y0; iy <= y1; iy++) {
        float py = iy + 0.5f - y;
        uint16_t *row = fb + iy * LCD_WIDTH;
        for (int ix = x0; ix <= x1; ix++) {
          float px = ix + 0.5f - x;
          float dTri = sdTri(px, py, 0.0f, -10.5f, -11.0f, 8.5f, 11.0f, 8.5f) - 3.6f;
          float dNotch = sqrtf(px * px + (py - 16.0f) * (py - 16.0f)) - 8.5f;
          float d = fmaxf(dTri, -dNotch);
          if (d >= 2.8f) continue;
          if (d <= -0.6f) { row[ix] = C_WHITE; continue; }
          if (d <= 0.6f) {
            float a = (0.6f - d) * (1.0f / 1.2f);
            row[ix] = blendF(C_BLACK, C_WHITE, (int)(a * 256.0f + 0.5f));
          } else {
            float a = fminf(1.0f, fmaxf(0.0f, 2.8f - d) * (1.0f / 1.0f));
            int ai = (int)(a * 256.0f + 0.5f);
            if (ai > 0) row[ix] = ai >= 256 ? C_BLACK : blendF(row[ix], C_BLACK, ai);
          }
        }
      }
      return;
    }
  }
  static const float T[4][2] = {{0, -13}, {-10, 10.5f}, {0, 5}, {10, 10.5f}};
  for (int pass = 0; pass < 2; pass++) {
    float k = pass == 0 ? 1.35f : 1.0f;
    uint16_t c = lightStyle ? (pass == 0 ? C_WHITE : 0x18C3) : (pass == 0 ? C_BLACK : C_WHITE);
    float yo = pass == 0 ? 1.0f : 0;
    gfx->fillTriangle(x + T[0][0] * k, y + T[0][1] * k + yo, x + T[1][0] * k, y + T[1][1] * k + yo, x + T[2][0] * k, y + T[2][1] * k + yo, c);
    gfx->fillTriangle(x + T[0][0] * k, y + T[0][1] * k + yo, x + T[2][0] * k, y + T[2][1] * k + yo, x + T[3][0] * k, y + T[3][1] * k + yo, c);
  }
}

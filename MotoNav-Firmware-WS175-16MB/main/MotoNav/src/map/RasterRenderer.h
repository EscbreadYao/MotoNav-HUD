#pragma once
#include "RasterSampleBlend.h"
// 位图地图采样和绘制。由 MotoNav.ino 按依赖顺序包含，仅编译一次。
// v5.7 改成按行分给两个核心画（参数放在全局变量里）
struct {
  float cx, cy, sc, cs, sn;
  uint16_t pal[16];
  uint32_t fastRedBlue[16];
  uint8_t fastGreen[16];
  uint32_t spreadPal[16];
  uint16_t *fb;
  bool pix2;
  int32_t viceGain;
  int viceRotation;
} RM;
#define PIXB 3                                      // v6.1 掌机像素：3×3 个屏幕像素当一个大像素

struct RasterHistRef {
  const uint8_t *buf;
  RasterHeader h;
  int du, dv;
};

static inline int collectRasterHist(bool useBack, RasterHistRef *out) {
  if (!useBack || rasterHistCap <= 0) return 0;
  int n = 0;
  for (int i = 0; i < rasterHistCap; i++) {
    if (rasterHistValid[i] && rasterHistBuf[i] &&
        rasterHistHeader[i].frame == rasterFrame && !rasterHistHeader[i].palette) {
      out[n].buf = rasterHistBuf[i];
      out[n].h = rasterHistHeader[i];
      out[n].du = (int)lroundf((rasX0 - rasterHistHeader[i].x0) / rasMpp);
      out[n].dv = (int)lroundf((rasterHistHeader[i].y0 - rasY0) / rasMpp);
      n++;
    }
  }
  return n;
}

static uint8_t *bldMask3d = nullptr;  // 1-bit/px building mask (466*60=28KB), lazily allocated only for ST_3D_WHITE

static inline uint8_t *ensureBldMask3d() {
  if (!bldMask3d) bldMask3d = (uint8_t *)ps_malloc(LCD_HEIGHT * 60);
  return bldMask3d;
}

void __attribute__((optimize("O3"))) rasterRows(int y0, int y1, int step) {
  uint16_t *fb = RM.fb;
  const uint16_t *pal = RM.pal;
  float cx = RM.cx, cy = RM.cy, sc = RM.sc, cs = RM.cs, sn = RM.sn;
  float inv = 1.0f / sc, kpx = inv / rasMpp;
  const int stCur = styleIdx();
  if (is3dMinimal(stCur)) {
    const bool isWhite3d = (stCur == ST_3D_WHITE);
    const bool isHud3d = (stCur == ST_HUD_3D);
    const bool recordBld = false; // disabled for ST_3D_WHITE frame rate
    const uint16_t bgCol = C_BLOCK;
    // 3D 极简领航：整条道路实心绘制（避免空心 1px 边缘在横路/远景断断续续闪烁），左右边缘加 1px 柔化过渡
    const uint16_t edgeCol = isHud3d ? (nightOn ? 0x12D1 : 0xCE59) : (isWhite3d ? 0x8410 : 0xB596);
    const uint16_t roadFill = isHud3d ? (nightOn ? 0x3DFB : 0x8C71) : (isWhite3d ? 0xCE59 : 0x1082);
    const uint16_t parkCol = isHud3d ? bgCol : (isWhite3d ? 0xB755 : 0x0983);   // 柔翠绿草地/公园
    const uint16_t waterCol = isHud3d ? bgCol : (isWhite3d ? 0x9E7F : 0x08E6);  // 清透淡蓝水池/水体
    const uint16_t bldBaseCol = isHud3d ? bgCol : (isWhite3d ? 0xDEDB : 0x18C3);// 建筑底部阴影
    const uint8_t *srcBuf = rasterBuf;
    const int bw = rasBW;
    const uint32_t uMax = (uint32_t)rasW, vMax = (uint32_t)rasH;
    uint16_t lineBuf[LCD_WIDTH];
    const float R = (float)CX;
    for (int y = y0; y < y1; y += step) {
      float dyc = y + 0.5f - CX;
      if (fabsf(dyc) >= R) continue;
      int xa = mapCircleRows.left[y], xb = mapCircleRows.right[y];
      if (xb < xa) continue;
      if (y <= (int)PERSP_HORIZON_Y + 6) {
        if (recordBld) memset(bldMask3d + y * 60, 0, 60);
        uint16_t *row = fb + y * LCD_WIDTH;
        for (int x = xa; x <= xb; x++) row[x] = bgCol;
        continue;
      }
      float p = (y + 0.5f - PERSP_HORIZON_Y) / PERSP_SY;
      float ry = (PERSP_F / p - PERSP_Z0) * inv;
      float rxScale = inv / p;
      float rx0 = (xa + 0.5f - CX) * rxScale;
      float dx0 = rx0 * cs + ry * sn, dy0 = -rx0 * sn + ry * cs;
      float u = (cx + dx0 - rasX0) / rasMpp, v = (rasY0 - (cy + dy0)) / rasMpp;
      float duF = (cs * rxScale) / rasMpp, dvF = (sn * rxScale) / rasMpp;
      int32_t U = (int32_t)(u * 65536.0f), V = (int32_t)(v * 65536.0f);
      int32_t DU = (int32_t)(duF * 65536.0f), DV = (int32_t)(dvF * 65536.0f);
      int fogA = (y < (int)PERSP_HORIZON_Y + 52) ? ((y - (int)PERSP_HORIZON_Y - 6) * 255 / 46) : 255;
      if (fogA < 0) fogA = 0;
      if (fogA > 255) fogA = 255;
      const uint16_t cEdge  = (fogA < 255) ? blendF(bgCol, edgeCol, fogA) : edgeCol;
      const uint16_t cRoad  = (fogA < 255) ? blendF(bgCol, roadFill, fogA) : roadFill;
      const uint16_t cPark  = (fogA < 255) ? blendF(bgCol, parkCol, fogA) : parkCol;
      const uint16_t cWater = (fogA < 255) ? blendF(bgCol, waterCol, fogA) : waterCol;
      const uint16_t cBld   = (fogA < 255) ? blendF(bgCol, bldBaseCol, fogA) : bldBaseCol;
      uint8_t *mRow = recordBld ? (bldMask3d + y * 60) : nullptr;
      if (mRow) memset(mRow, 0, 60);
      int prevBlkX = -1, prevBlkY = -1;
      const uint8_t *blkPtr = nullptr;
      uint8_t prevR = 0;
      for (int x = xa; x <= xb; x++, U += DU, V += DV) {
        uint32_t ui = (uint32_t)(U >> 16), vi = (uint32_t)(V >> 16);
        uint8_t cls = 0;
        if (ui < uMax && vi < vMax) {
          if (rasterViceValid) {
            uint32_t k = ((uint32_t)((vi >> 4) * bw + (ui >> 4)) << 8) | ((vi & 15) << 4) | (ui & 15);
            cls = (rasterVice[k] >> viceBaseShift) & 3;
          } else {
            int bx = ui >> 4, by = vi >> 4;
            if (bx != prevBlkX || by != prevBlkY) {
              prevBlkX = bx; prevBlkY = by;
              blkPtr = srcBuf + ((uint32_t)(by * bw + bx) << 7);
            }
            uint8_t b = blkPtr[((vi & 15) << 3) | ((ui & 15) >> 1)];
            cls = (ui & 1) ? (b >> 4) : (b & 15);
          }
        }
        uint16_t col = bgCol;
        if (cls == 1) {
          if (isHud3d) {
            if (!prevR && x > xa) lineBuf[x - 1] = cEdge;
            col = cRoad;
          } else {
            col = prevR ? cRoad : cEdge;
          }
        } else {
          if (prevR && x > xa) {
            if (isHud3d) col = cEdge;
            else lineBuf[x - 1] = cEdge;
          }
          if (cls == 2) col = cPark;
          else if (cls == 3) col = cWater;
          else if (cls >= 4 && cls <= 7) {
            col = cBld;
            if (mRow) mRow[x >> 3] |= (uint8_t)(1u << (x & 7));
          }
        }
        lineBuf[x] = col;
        prevR = (cls == 1);
      }
      memcpy(fb + y * LCD_WIDTH + xa, lineBuf + xa, (size_t)(xb - xa + 1) * sizeof(uint16_t));
    }
    return;
  }
  int32_t DU = (int32_t)(cs * kpx * 65536.0f), DV = (int32_t)(sn * kpx * 65536.0f);
  const bool useBack = rasterBackValid && rasterBackHeader.frame == rasterFrame && !rasHasPal && !rasterViceValid;
  const int backU = useBack ? (int)lroundf((rasX0 - rasterBackHeader.x0) / rasMpp) : 0;
  const int backV = useBack ? (int)lroundf((rasterBackHeader.y0 - rasY0) / rasMpp) : 0;
  RasterHistRef hist[RASTER_HIST_SLOTS];
  const int histN = collectRasterHist(useBack, hist);
  const float R = (float)CX;
  const uint32_t uMax = (uint32_t)rasW, vMax = (uint32_t)rasH;
  const int bw = rasBW;
  const uint8_t *srcBuf = rasterBuf;
  const uint16_t *viceBuf = rasterVice;
  const bool viceOn = rasterViceValid;
  const uint8_t vShift = viceBaseShift;
  uint16_t lineBuf[LCD_WIDTH];
  for (int y = y0; y < y1; y += step) {
    float dyc = y + 0.5f - CX;
    if (RM.pix2 && (y % PIXB) && y > y0 && fabsf(dyc) < R - 2) {  // v6.1 掌机像素：每 3 行只算第一行，其余照抄
      int xa = mapCircleRows.left[y], xb = mapCircleRows.right[y];
      memcpy(fb + y * LCD_WIDTH + xa, fb + (y - 1) * LCD_WIDTH + xa, (xb - xa + 1) * 2);
      continue;
    }
    if (fabsf(dyc) >= R) continue;
    int xa = mapCircleRows.left[y], xb = mapCircleRows.right[y];
    if (xb < xa) continue;
    if (RM.pix2) xa -= xa % PIXB;                       // 掌机像素：列也按 3 个一组对齐
    float rx = (xa + 0.5f - CX) * inv, ry = (MAP_PY - (y + 0.5f)) * inv;
    float dx = rx * cs + ry * sn, dy = -rx * sn + ry * cs;
    float u = (cx + dx - rasX0) / rasMpp, v = (rasY0 - (cy + dy)) / rasMpp;
    int32_t U = (int32_t)(u * 65536.0f), V = (int32_t)(v * 65536.0f);
    if (!RM.pix2 && !viceOn) {
      int prevUi = INT32_MIN, prevVi = INT32_MIN;
      int prevBlkX = -1, prevBlkY = -1;
      const uint8_t *blkPtr = nullptr;
      uint16_t cachedCol = pal[0];
      for (int x = xa; x <= xb; x++, U += DU, V += DV) {
        int32_t ui = U >> 16, vi = V >> 16;
        if (ui != prevUi || vi != prevVi) {
          prevUi = ui; prevVi = vi;
          uint8_t idx = 0;
          if ((uint32_t)ui < uMax && (uint32_t)vi < vMax) {
            int bx = ui >> 4, by = vi >> 4;
            if (bx != prevBlkX || by != prevBlkY) {
              prevBlkX = bx; prevBlkY = by;
              blkPtr = srcBuf + ((uint32_t)(by * bw + bx) << 7);
            }
            uint8_t b = blkPtr[((vi & 15) << 3) | ((ui & 15) >> 1)];
            idx = (ui & 1) ? (b >> 4) : (b & 15);
          } else if (useBack) {
            if (!rasterRead(rasterBackBuf, rasterBackHeader, ui + backU, vi + backV, idx)) {
              for (int hi = 0; hi < histN; hi++) {
                if (rasterRead(hist[hi].buf, hist[hi].h, ui + hist[hi].du, vi + hist[hi].dv, idx)) break;
              }
            }
          }
          cachedCol = pal[idx];
        }
        lineBuf[x] = cachedCol;
      }
      memcpy(fb + y * LCD_WIDTH + xa, lineBuf + xa, (size_t)(xb - xa + 1) * sizeof(uint16_t));
    } else {
      int xstep = RM.pix2 ? PIXB : 1;
      int32_t sDU = RM.pix2 ? DU * PIXB : DU, sDV = RM.pix2 ? DV * PIXB : DV;
      for (int x = xa; x <= xb; x += xstep, U += sDU, V += sDV) {
        int32_t ui = U >> 16, vi = V >> 16;
        uint8_t idx = 0;
        if ((uint32_t)ui < uMax && (uint32_t)vi < vMax) {
          uint32_t k = ((uint32_t)((vi >> 4) * bw + (ui >> 4)) << 8) | ((vi & 15) << 4) | (ui & 15);
          if (viceOn) {
            idx = (viceBuf[k] >> vShift) & 3;
          } else {
            uint8_t b = srcBuf[k >> 1];
            idx = (k & 1) ? (b >> 4) : (b & 15);
          }
        } else if (useBack) {
          if (!rasterRead(rasterBackBuf, rasterBackHeader, ui + backU, vi + backV, idx)) {
            for (int hi = 0; hi < histN; hi++) {
              if (rasterRead(hist[hi].buf, hist[hi].h, ui + hist[hi].du, vi + hist[hi].dv, idx)) break;
            }
          }
        }
        uint16_t c = pal[idx];
        lineBuf[x] = c;
        for (int k = 1; k < xstep && x + k <= xb; k++) lineBuf[x + k] = c;
      }
      memcpy(fb + y * LCD_WIDTH + xa, lineBuf + xa, (size_t)(xb - xa + 1) * sizeof(uint16_t));
    }
  }
}

static inline __attribute__((always_inline)) uint8_t rasterIndexAt(const uint8_t *pixels, uint32_t key) {
  const uint8_t pair = pixels[key >> 1];
  return (key & 1) ? pair >> 4 : pair & 15;
}

static inline __attribute__((always_inline)) uint8_t rasterSampleAt(int x, int y, bool useBack, int backU, int backV,
                                                                    const RasterHistRef *hist, int histN) {
  if ((uint32_t)x < (uint32_t)rasW && (uint32_t)y < (uint32_t)rasH) {
    const uint32_t key = ((uint32_t)((y >> 4) * rasBW + (x >> 4)) << 8) |
                         ((y & 15) << 4) | (x & 15);
    return rasterIndexAt(rasterBuf, key);
  }
  uint8_t index = 0;
  if (useBack) {
    if (rasterRead(rasterBackBuf, rasterBackHeader, x + backU, y + backV, index)) return index;
    for (int i = 0; i < histN; i++) {
      if (rasterRead(hist[i].buf, hist[i].h, x + hist[i].du, y + hist[i].dv, index)) return index;
    }
  }
  return index;
}

// 两个横向相邻的样本共用一次行寻址，跨块时仍从各自的块取样。
static inline __attribute__((always_inline)) uint8_t rasterRowPair(const uint8_t *pixels, int x, int y) {
  const uint32_t offset = ((uint32_t)((y >> 4) * rasBW + (x >> 4)) << 7) |
                          ((y & 15) << 3) | ((x & 15) >> 1);
  const uint8_t *pair = pixels + offset;
  if (!(x & 1)) return *pair;
  return (*pair >> 4) | ((pair[(x & 15) == 15 ? 121 : 1] & 15) << 4);
}

static inline __attribute__((always_inline)) uint16_t blendSpread2(const uint32_t *spread, uint8_t a, uint8_t b, uint32_t w5) {
  uint32_t m = ((spread[a] * (32u - w5) + spread[b] * w5) >> 5) & 0x07E0F81Fu;
  return (uint16_t)(m | (m >> 16));
}

void __attribute__((optimize("O3"))) rasterSmoothRows(int y0, int y1, int step) {
  const float inv = 1.0f / RM.sc, kpx = inv / rasMpp;
  const int32_t du = (int32_t)lroundf(RM.cs * kpx * 65536.0f);
  const int32_t dv = (int32_t)lroundf(RM.sn * kpx * 65536.0f);
  const float originU = (RM.cx - rasX0) / rasMpp, originV = (rasY0 - RM.cy) / rasMpp;
  const bool useBack = rasterBackValid && rasterBackHeader.frame == rasterFrame && !rasHasPal;
  const int backU = useBack ? (int)lroundf((rasX0 - rasterBackHeader.x0) / rasMpp) : 0;
  const int backV = useBack ? (int)lroundf((rasterBackHeader.y0 - rasY0) / rasMpp) : 0;
  RasterHistRef hist[RASTER_HIST_SLOTS];
  const int histN = collectRasterHist(useBack, hist);
  const uint32_t uMax = (uint32_t)rasW, vMax = (uint32_t)rasH;
  const uint32_t lastX = (uint32_t)(rasW - 1), lastY = (uint32_t)(rasH - 1);
  const uint16_t *pal = RM.pal;
  const uint32_t *spread = RM.spreadPal;
  const uint8_t *srcBuf = rasterBuf;
  const int bw = rasBW;
  uint16_t lineBuf[LCD_WIDTH];
  for (int y = y0; y < y1; y += step) {
    if (fabsf(y + 0.5f - CX) >= CX) continue;
    const int xa = mapCircleRows.left[y], xb = mapCircleRows.right[y];
    if (xb < xa) continue;
    const float rx = (xa + 0.5f - CX) * kpx, ry = (MAP_PY - (y + 0.5f)) * kpx;
    int32_t u = (int32_t)lroundf((originU + rx * RM.cs + ry * RM.sn - 0.5f) * 65536.0f);
    int32_t v = (int32_t)lroundf((originV + rx * RM.sn - ry * RM.cs - 0.5f) * 65536.0f);
    int prevUi = INT32_MIN, prevVi = INT32_MIN;
    int prevBlkX = -1, prevBlkY = -1;
    const uint8_t *blkPtr = nullptr;
    uint8_t cachedTop = 0, cachedBottom = 0;
    bool cachedSolid = false;
    uint16_t cachedCol = 0;
    auto sampleOne = [&](int sx, int sy) -> uint8_t {
      if ((uint32_t)sx < uMax && (uint32_t)sy < vMax) {
        int bx = sx >> 4, by = sy >> 4;
        if (bx != prevBlkX || by != prevBlkY) {
          prevBlkX = bx; prevBlkY = by;
          blkPtr = srcBuf + ((uint32_t)(by * bw + bx) << 7);
        }
        uint8_t b = blkPtr[((sy & 15) << 3) | ((sx & 15) >> 1)];
        return (sx & 1) ? (b >> 4) : (b & 15);
      }
      return rasterSampleAt(sx, sy, useBack, backU, backV, hist, histN);
    };
    for (int x = xa; x <= xb; x++, u += du, v += dv) {
      const int ui = u >> 16, vi = v >> 16;
      const uint32_t fx = (uint32_t)((u >> 8) & 255);
      const uint32_t fy = (uint32_t)((v >> 8) & 255);
      const bool xSnap = (fx < 16u || fx > 239u);
      const bool ySnap = (fy < 16u || fy > 239u);
      // 1) 像素中心区（1-tap）：只读 1 个源像素，免去 4 点读取与混合
      if (xSnap && ySnap) {
        const int sx = ui + (fx > 127u ? 1 : 0);
        const int sy = vi + (fy > 127u ? 1 : 0);
        lineBuf[x] = pal[sampleOne(sx, sy)];
        continue;
      }
      // 2) 横向过渡带（2-tap）：只读单行 2 点，2 次乘法快速混合
      if (ySnap) {
        const int sy = vi + (fy > 127u ? 1 : 0);
        uint8_t a, b;
        if ((uint32_t)ui < lastX && (uint32_t)sy < vMax && (ui & 15) != 15) {
          int bx = ui >> 4, by = sy >> 4;
          if (bx != prevBlkX || by != prevBlkY) {
            prevBlkX = bx; prevBlkY = by;
            blkPtr = srcBuf + ((uint32_t)(by * bw + bx) << 7);
          }
          const uint8_t *p = blkPtr + (((sy & 15) << 3) | ((ui & 15) >> 1));
          uint8_t pair = p[0];
          if (ui & 1) { a = pair >> 4; b = p[1] & 15; }
          else        { a = pair & 15; b = pair >> 4; }
        } else {
          a = sampleOne(ui, sy);
          b = sampleOne(ui + 1, sy);
        }
        lineBuf[x] = (a == b) ? pal[a] : blendSpread2(spread, a, b, (fx + 4u) >> 3);
        continue;
      }
      // 3) 纵向过渡带（2-tap）：只读单列 2 点，2 次乘法快速混合
      if (xSnap) {
        const int sx = ui + (fx > 127u ? 1 : 0);
        uint8_t a, b;
        if ((uint32_t)sx < uMax && (uint32_t)vi < lastY && (vi & 15) != 15) {
          int bx = sx >> 4, by = vi >> 4;
          if (bx != prevBlkX || by != prevBlkY) {
            prevBlkX = bx; prevBlkY = by;
            blkPtr = srcBuf + ((uint32_t)(by * bw + bx) << 7);
          }
          const uint8_t *p = blkPtr + (((vi & 15) << 3) | ((sx & 15) >> 1));
          if (sx & 1) { a = p[0] >> 4; b = p[8] >> 4; }
          else        { a = p[0] & 15; b = p[8] & 15; }
        } else {
          a = sampleOne(sx, vi);
          b = sampleOne(sx, vi + 1);
        }
        lineBuf[x] = (a == b) ? pal[a] : blendSpread2(spread, a, b, (fy + 4u) >> 3);
        continue;
      }
      // 4) 交界中心区（4-tap 双线性）：完整四点平滑，细路零闪烁
      if (ui == prevUi && vi == prevVi) {
        if (cachedSolid) { lineBuf[x] = cachedCol; continue; }
      } else {
        prevUi = ui; prevVi = vi;
        uint8_t top, bottom;
        if ((uint32_t)ui < lastX && (uint32_t)vi < lastY) {
          if ((ui & 15) != 15 && (vi & 15) != 15) {
            const int bx = ui >> 4, by = vi >> 4;
            if (bx != prevBlkX || by != prevBlkY) {
              prevBlkX = bx; prevBlkY = by;
              blkPtr = srcBuf + ((uint32_t)(by * bw + bx) << 7);
            }
            const uint8_t *pixel = blkPtr + (((vi & 15) << 3) | ((ui & 15) >> 1));
            top = pixel[0];
            bottom = pixel[8];
            if (ui & 1) {
              top = (top >> 4) | ((pixel[1] & 15) << 4);
              bottom = (bottom >> 4) | ((pixel[9] & 15) << 4);
            }
          } else {
            top = rasterRowPair(srcBuf, ui, vi);
            bottom = rasterRowPair(srcBuf, ui, vi + 1);
          }
        } else {
          top = rasterSampleAt(ui, vi, useBack, backU, backV, hist, histN) |
                (rasterSampleAt(ui + 1, vi, useBack, backU, backV, hist, histN) << 4);
          bottom = rasterSampleAt(ui, vi + 1, useBack, backU, backV, hist, histN) |
                   (rasterSampleAt(ui + 1, vi + 1, useBack, backU, backV, hist, histN) << 4);
        }
        cachedTop = top;
        cachedBottom = bottom;
        const uint8_t a = top & 15;
        cachedSolid = (top == bottom && a == (top >> 4));
        if (cachedSolid) {
          cachedCol = pal[a];
          lineBuf[x] = cachedCol;
          continue;
        }
      }
      lineBuf[x] = blendRasterFast(RM.fastRedBlue, RM.fastGreen,
                                   cachedTop & 15, cachedTop >> 4, cachedBottom & 15, cachedBottom >> 4,
                                   fx, fy);
    }
    if (xb >= xa) memcpy(RM.fb + y * LCD_WIDTH + xa, lineBuf + xa, (size_t)(xb - xa + 1) * sizeof(uint16_t));
  }
}

static inline uint16_t vicePatchColor(uint16_t cell, int fx, int fy) {
  uint16_t base = RM.pal[(cell >> 14) & 3];
  uint32_t index = cell & 2047;
  if (index >= vicePatchCount || !vicePatchData) return base;
  const uint16_t *q = vicePatchData + index * 4;
  int tx = max(0, min(256, fx + 128)), ty = max(0, min(256, fy + 128));
  uint32_t r = 0, g = 0, b = 0;
  for (int c = 0; c < 4; c++) {
    int shift = c * 4;
    int a = (q[0] >> shift) & 15, e = (q[1] >> shift) & 15;
    int f = (q[2] >> shift) & 15, d = (q[3] >> shift) & 15;
    int top = a * 256 + (e - a) * tx, bottom = f * 256 + (d - f) * tx;
    uint32_t mass = top * (256 - ty) + bottom * ty;
    uint16_t color = RM.pal[c];
    r += (color >> 11) * mass;
    g += ((color >> 5) & 63) * mass;
    b += (color & 31) * mass;
  }
  // 每个顶点的四材质权重之和固定为 15；双线性权重之和固定为 65536；983040 = 240 << 12，用 32 位定点数乘法替代三次整数除法。
  uint32_t rr = (((r + 491520u) >> 12) * 69906u) >> 24;
  uint32_t gg = (((g + 491520u) >> 12) * 69906u) >> 24;
  uint32_t bb = (((b + 491520u) >> 12) * 69906u) >> 24;
  return (uint16_t)((rr << 11) | (gg << 5) | bb);
}

static inline bool viceReadColor(int x, int y, int fx, int fy, uint16_t &color) {
  if ((uint32_t)x >= (uint32_t)rasW || (uint32_t)y >= (uint32_t)rasH) return false;
  uint32_t k = ((uint32_t)((y >> 4) * rasBW + (x >> 4)) << 8) | ((y & 15) << 4) | (x & 15);
  uint16_t cell = rasterVice[k];
  int pair = (cell >> 11) & 7;
  color = RM.pal[(cell >> 14) & 3];
  if (pair == 7) { color = vicePatchColor(cell, fx, fy); return true; }
  if (pair == 0) return true;
  int direction = cell & 63, offset = (cell >> 6) & 31;
  int distance = viceNX[direction] * fx + viceNY[direction] * fy + viceOffsets[1][offset];
  int index = 128 + (int)((distance * RM.viceGain) >> 16);
  index = max(0, min(256, index));
  int angle = (direction - RM.viceRotation) & 15;
  if (angle > 8) angle = 16 - angle;
  color = viceEdgePal[pair][viceCoverage[angle][index]];
  return true;
}

static inline uint16_t viceJoinColor(uint16_t color, int x, int y, int qx, int qy) {
  // 仅在格子交界的 1/8 源像素带内过渡；内部轮廓保持原来的清晰度。
  int sx = qx < 32 ? -1 : (qx > 224 ? 1 : 0);
  int sy = qy < 32 ? -1 : (qy > 224 ? 1 : 0);
  int wx = sx < 0 ? (32 - qx) * 4 : (sx > 0 ? (qx - 224) * 4 : 0);
  int wy = sy < 0 ? (32 - qy) * 4 : (sy > 0 ? (qy - 224) * 4 : 0);
  int fx = qx - 128, fy = qy - 128;
  uint16_t bx = color, by = color, diagonal = color;
  if (wx && !viceReadColor(x + sx, y, fx - sx * 256, fy, bx)) wx = 0;
  if (wy && !viceReadColor(x, y + sy, fx, fy - sy * 256, by)) wy = 0;
  if (!wx) return (wy && by != color) ? blendF(color, by, wy) : color;
  if (!wy) return (bx != color) ? blendF(color, bx, wx) : color;
  if (bx == color && by == color) return color;
  if (!viceReadColor(x + sx, y + sy, fx - sx * 256, fy - sy * 256, diagonal)) diagonal = by;
  uint32_t weights[4] = {(uint32_t)((256 - wx) * (256 - wy)),
    (uint32_t)(wx * (256 - wy)), (uint32_t)((256 - wx) * wy), (uint32_t)(wx * wy)};
  uint16_t colors[4] = {color, bx, by, diagonal};
  uint32_t r = 0, g = 0, b = 0;
  for (int i = 0; i < 4; i++) {
    r += (colors[i] >> 11) * weights[i];
    g += ((colors[i] >> 5) & 63) * weights[i];
    b += (colors[i] & 31) * weights[i];
  }
  return (uint16_t)((((r + 32768) >> 16) << 11) |
      (((g + 32768) >> 16) << 5) | ((b + 32768) >> 16));
}

void __attribute__((optimize("O3"))) rasterViceRows(int y0, int y1, int step) {
  uint16_t *fb = RM.fb;
  const uint16_t *pal = RM.pal;
  const uint16_t *cells = rasterVice;
  float inv = 1.0f / RM.sc, kpx = inv / rasMpp;
  int32_t du = (int32_t)(RM.cs * kpx * 65536.0f), dv = (int32_t)(RM.sn * kpx * 65536.0f);
  const int32_t gain = RM.viceGain;
  const int pairShift = rasterViceFine ? 11 : 10;
  const int offsetShift = rasterViceFine ? 6 : 5;
  const int baseShift = viceBaseShift;
  const int32_t *offsets = viceOffsets[rasterViceFine ? 1 : 0];
  const bool fine = rasterViceFine;
  const bool joins = rasterViceVersion == 3;
  const int rotation = RM.viceRotation;
  uint16_t lineBuf[LCD_WIDTH];
  for (int y = y0; y < y1; y += step) {
    float dyc = y + 0.5f - CX;
    if (fabsf(dyc) >= CX) continue;
    int xa = mapCircleRows.left[y], xb = mapCircleRows.right[y];
    if (xb < xa) continue;
    float rx = (xa + 0.5f - CX) * inv, ry = (MAP_PY - (y + 0.5f)) * inv;
    float dx = rx * RM.cs + ry * RM.sn, dy = -rx * RM.sn + ry * RM.cs;
    int32_t u = (int32_t)(((RM.cx + dx - rasX0) / rasMpp) * 65536.0f);
    int32_t v = (int32_t)(((rasY0 - (RM.cy + dy)) / rasMpp) * 65536.0f);
    uint16_t *out = lineBuf;
    const uint32_t uMax = (uint32_t)rasW, vMax = (uint32_t)rasH;
    const int bw = rasBW;
    int prevUi = INT32_MIN, prevVi = INT32_MIN;
    int prevBlkX = -1, prevBlkY = -1;
    const uint16_t *blkPtr = nullptr;
    uint16_t cachedCell = 0;
    uint32_t cachedPair = 0;
    uint16_t cachedBase = pal[0];
    bool cachedValid = false;
    for (int x = xa; x <= xb; x++, u += du, v += dv) {
      int ui = u >> 16, vi = v >> 16;
      if (ui != prevUi || vi != prevVi) {
        prevUi = ui; prevVi = vi;
        if ((uint32_t)ui < uMax && (uint32_t)vi < vMax) {
          int bx = ui >> 4, by = vi >> 4;
          if (bx != prevBlkX || by != prevBlkY) {
            prevBlkX = bx; prevBlkY = by;
            blkPtr = cells + ((uint32_t)(by * bw + bx) << 8);
          }
          cachedCell = blkPtr[((vi & 15) << 4) | (ui & 15)];
          cachedPair = (cachedCell >> pairShift) & 7;
          cachedBase = pal[(cachedCell >> baseShift) & 3];
          cachedValid = true;
        } else {
          cachedValid = false;
          cachedPair = 0;
          cachedBase = pal[0];
        }
      }
      uint16_t color = cachedBase;
      if (cachedValid && cachedPair > 0 && (cachedPair <= 6 || joins)) {
        const uint16_t cell = cachedCell;
        const uint32_t pair = cachedPair;
        int qx = (u >> 8) & 255, qy = (v >> 8) & 255;
        int fx = qx - 128, fy = qy - 128;
        if (pair <= 6) {
          int direction = fine ? (cell & 63) : ((cell & 31) << 1);
          int offset = (cell >> offsetShift) & 31;
          int distance = viceNX[direction] * fx + viceNY[direction] * fy + offsets[offset];
          int index = 128 + (int)((distance * gain) >> 16);
          index = max(0, min(256, index));
          int angle = (direction - rotation) & 15;
          if (angle > 8) angle = 16 - angle;
          color = viceEdgePal[pair][viceCoverage[angle][index]];
        } else {
          color = vicePatchColor(cell, fx, fy);
        }
        if (joins && (qx < 32 || qx > 224 || qy < 32 || qy > 224))
          color = viceJoinColor(color, ui, vi, qx, qy);
      }
      out[x] = color;
    }
    memcpy(fb + y * LCD_WIDTH + xa, lineBuf + xa, (size_t)(xb - xa + 1) * sizeof(uint16_t));
  }
}

void __attribute__((optimize("O3"))) draw3dWhiteBuildings() {
  if (!rasterBuf || rasterViceValid || !bldMask3d) return;
  uint16_t *fb = RM.fb;
  if (!fb) return;
  const uint16_t bgCol = C_BLOCK;
  const int yStart = (int)PERSP_HORIZON_Y + 10;
  for (int y = yStart; y < LCD_HEIGHT; y++) {
    int xa = mapCircleRows.left[y], xb = mapCircleRows.right[y];
    if (xb <= xa) continue;
    const uint8_t *curM = bldMask3d + y * 60;
    const uint8_t *prevM = bldMask3d + (y - 1) * 60;
    float p = (y + 0.5f - PERSP_HORIZON_Y) / PERSP_SY;
    int bh = (int)(22.0f * p);
    if (bh < 3) bh = 3;
    if (bh > 34) bh = 34;
    int fogA = (y < (int)PERSP_HORIZON_Y + 58) ? ((y - yStart) * 255 / 48) : 255;
    if (fogA < 0) fogA = 0;
    if (fogA > 255) fogA = 255;
    const uint16_t roofCol = (fogA < 255) ? blendF(bgCol, 0xFFFF, fogA) : 0xFFFF;
    const uint16_t eaveCol = (fogA < 255) ? blendF(bgCol, 0xAD75, fogA) : 0xAD75;
    const uint16_t wallTop = (fogA < 255) ? blendF(bgCol, 0xDEFB, fogA) : 0xDEFB;
    const uint16_t wallBot = (fogA < 255) ? blendF(bgCol, 0xBDD7, fogA) : 0xBDD7;
    const int topY = y - bh;
    const int b0 = xa >> 3, b1 = xb >> 3;
    for (int bi = b0; bi <= b1; bi++) {
      uint8_t cm = curM[bi], pm = prevM[bi];
      if ((cm | pm) == 0) continue; // 1 cycle skips 8 empty pixels!
      int xBase = bi << 3;
      for (int bit = 0; bit < 8; bit++) {
        int x = xBase + bit;
        if (x < xa || x > xb) continue;
        uint8_t mask = (uint8_t)(1u << bit);
        if (cm & mask) {
          if (topY >= 0 && x >= mapCircleRows.left[topY] && x <= mapCircleRows.right[topY]) {
            fb[topY * LCD_WIDTH + x] = roofCol;
          }
        } else if (pm & mask) {
          int wy0 = max(0, y - 1 - bh);
          int wy1 = y - 1;
          int half = wy0 + max(1, (wy1 - wy0) >> 1);
          for (int yy = wy0; yy <= wy1; yy++) {
            if (x < mapCircleRows.left[yy] || x > mapCircleRows.right[yy]) continue;
            fb[yy * LCD_WIDTH + x] = (yy == wy0) ? eaveCol : (yy < half ? wallTop : wallBot);
          }
        }
      }
    }
  }
}

uint32_t rasMsAcc = 0;                     // v5.7 统计：底图用时
void __attribute__((optimize("O3"))) drawRasterMap(float cx, float cy, float sc, float cs, float sn) {
  unsigned long t0 = millis();
  RM.fb = gfx->getFramebuffer();
  if (rasHasPal) {                                     // v6.1 卫星图：用照片自带的颜色（夜间压暗）
    for (int i = 0; i < 16; i++) RM.pal[i] = (themeIdx != 0 && nightOn) ? blendF(rasPal[i], C_BLACK, 110) : rasPal[i];
  } else {
    for (int i = 0; i < 16; i++) RM.pal[i] = C_BLOCK;
    RM.pal[1] = C_ROADM; RM.pal[2] = C_PARK; RM.pal[3] = C_WATER;
    RM.pal[4] = blendF(C_BLOCK,C_ROADM,64);   // 俯视屋顶
    RM.pal[5] = blendF(C_BLOCK,C_ROADM,112);  // 屋顶轮廓
    if (styleIdx() == ST_GTA6 || styleIdx() == ST_GTA6_2D) {
      RM.pal[4] = nightOn ? 0x29CB : 0x9DD9;  // GTA6 钢蓝建筑屋顶（与中性灰地面明显区分）
      RM.pal[5] = nightOn ? 0x1083 : 0x5BB2;  // GTA6 清晰深钢蓝建筑描边
    }
    RM.pal[6] = RM.pal[4]; RM.pal[7] = RM.pal[5]; // 保留原绿地类别的屋顶
  }
  if (styleIdx() == ST_MINIMAL || styleIdx() == ST_3D_WHITE) {
    for (int i=0;i<16;i++) RM.pal[i]=C_BLOCK;
    RM.pal[1]=C_ROADM; // independent monochrome/white road mask; no building/park/water layer
  }
  RM.pix2 = styleIdx() == ST_PIXEL;
  RM.cx = cx; RM.cy = cy; RM.sc = sc; RM.cs = cs; RM.sn = sn;
  if ((styleIdx() == 1 || styleIdx() == ST_GTA6 || styleIdx() == ST_GTA6_2D) && !rasHasPal && rasterViceValid) {
    prepareVicePalette(RM.pal);
    // 按方形像素的面积覆盖率过渡，斜边的支撑范围自然扩展到约 1.414 像素。
    RM.viceGain = (int32_t)(sc * rasMpp * (65536.0f / (127.0f * 1.5f)));
    RM.viceRotation = (int)lroundf(atan2f(sn, cs) * (32.0f / PI));
    parallelRows(rasterViceRows, 0, LCD_HEIGHT);
  } else if (!RM.pix2 && !is3dMinimal(styleIdx()) && !rasterViceValid) {
    for (int i = 0; i < 16; i++) {
      const uint16_t c = RM.pal[i];
      RM.fastRedBlue[i] = packRasterRedBlue(c);
      RM.fastGreen[i] = (uint8_t)((c >> 5) & 63);
      RM.spreadPal[i] = ((uint32_t)(c & 0x07E0u) << 16) | (uint32_t)(c & 0xF81Fu);
    }
    parallelRows(rasterSmoothRows, 0, LCD_HEIGHT);
  } else {
    parallelRows(rasterRows, 0, LCD_HEIGHT);
  }
  rasMsAcc += millis() - t0;
}

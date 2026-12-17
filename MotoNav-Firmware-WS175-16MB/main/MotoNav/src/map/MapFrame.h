#pragma once
// 地图帧组合及帧率统计。由 MotoNav.ino 按依赖顺序包含，仅编译一次。
// v5.8 分步计时（微秒累计，每 2 秒发一次）
#define PROF_N 11
uint32_t profAcc[PROF_N];
uint32_t profT = 0;
#if FPS_SERIAL_DIAGNOSTICS
uint32_t mapFrameGapMaxMs = 0;
#endif
static inline void profMark(int i) { uint32_t n = micros(); profAcc[i] += n - profT; profT = n; }
#include "CoastAtlasGlue.h"

void drawMapFrame() {
  unsigned long t = millis();
#if FPS_SERIAL_DIAGNOSTICS
  if (lastMapDraw && t - lastMapDraw > mapFrameGapMaxMs) mapFrameGapMaxMs = t - lastMapDraw;
#endif
  lastMapDraw = t;
  frameIsMap = true;
  // 位置：按车速和转弯速度往前推算（v6.7 沿弧线，再加一点提前量），让画面连续移动、少“慢半拍”
  float cx, cy, hPred;
  predictPose(t, leadMs / 1000.0f, cx, cy, hPred);
  viewTargetHdg = hPred;
  if (corrAt) {                                         // 平滑指数收敛，消除每秒回包急拉顿挫
    float f = expf(-(float)(t - corrAt) / 900.0f);
    if (f < 0.01f) { corrAt = 0; corrX = corrY = 0; }
    else { cx += corrX * f; cy += corrY * f; }
  }
  // 朝向平滑转动，缩放跟车速（越快看得越远）
  if (!viewInit) { viewHdg = hPred; viewInit = true; }
  float dh = hPred - viewHdg;
  while (dh > 180) dh -= 360;
  while (dh < -180) dh += 360;
  // 按时间平滑转动，最快每秒 70 度。屏幕扫描同步由推屏任务负责。
  static unsigned long lastViewAt = 0;
  float vdt = lastViewAt ? (t - lastViewAt) / 1000.0f : 0.05f;
  lastViewAt = t;
  if (vdt > 0.25f) vdt = 0.25f;
  float hstep = dh * (1.0f - expf(-vdt / 0.22f));       // v6.7 0.35 → 0.22 秒：追得更紧
  float hmax = fminf(70.0f * vdt, 3.5f);                // v6.0 每帧最多转 3.5°（防撕裂）
  if (hstep > hmax) hstep = hmax;
  if (hstep < -hmax) hstep = -hmax;
  viewHdg += hstep;
  const bool dragon = styleIdx() == ST_DRAGON;
  const bool beeline = styleIdx() == ST_BEELINE;
  bool vecOK = !dragon && mapValid && mapFrame == posFrame;
  bool rasOK = !dragon && !beeline && rasterValid && rasterFrame == posFrame;
  bool useRaster = rasOK && (!vecOK || rasterAt >= vectorAt);   // v2.5 两种都有时用最新收到的
  // 随车速平滑缩放：停车 0 km/h 拉到最低高度 1.21（对应 350m），高速 72+ km/h 拉远到 0.38（约 1115m）
  float targetS = constrain(1.21f - posKmh * 0.0115f, 0.38f, 1.21f);
  if (mapWidthMeters && mapWidthEpoch == mediaConnectionEpoch)
    targetS = (2.0f * 212.0f) / mapWidthMeters;
  viewScale += (targetS - viewScale) * (1.0f - expf(-vdt / 1.2f));   // v3.7 缩放也按时间平滑
  float sc = viewScale, hs = viewHdg * PI / 180, cs = cosf(hs), sn = sinf(hs);
  // 路线吸附（Map-Matching）：在路线 12m 内 100% 锁定到路线中心，12~24m 平滑过渡（真实偏航自然脱离），
  // 消除 GPS 抖动、车道偏移及弯道 predictPose 预测导致的“粉色路线和车标箭头对不齐”！
  if (!cruiseOn && routeN > 1 && routeFrame == posFrame) {
    updateRouteProgress(cx, cy);
    if (routeProg >= 0.0f) {
      float rxSnap, rySnap;
      routePt(routeProg, rxSnap, rySnap);
      const float distM = hypotf(rxSnap - cx, rySnap - cy);
      if (distM < 24.0f) {
        const float snapW = (distM <= 12.0f) ? 1.0f : ((24.0f - distM) / 12.0f);
        cx += (rxSnap - cx) * snapW;
        cy += (rySnap - cy) * snapW;
      }
    }
  }
  if (styleIdx() == ST_ATLAS_TILT) { profT = micros(); drawCoastAtlasTiltFrame(cx, cy, sc, cs, sn, t); return; }
  const int curSt = styleIdx();
  const bool useVtx1Sram = (curSt == 1 || curSt == ST_GTA6 || curSt == ST_GTA6_2D || curSt == ST_DASHCAM || curSt == ST_3D_WHITE || curSt == ST_BEELINE) &&
                           CoastVectorTile::compatible(posFrame) &&
                           fabsf(cx - float(CoastVectorTile::tile.centerX)) < 1180.0f &&
                           fabsf(cy - float(CoastVectorTile::tile.centerY)) < 1180.0f;
  float viewR = (CX + (MAP_PY - CX) + 30) / sc;

  float wk = sc / 0.6f;
  profT = micros();
  if (useVtx1Sram) {
    if (!cruiseOn && routeN > 1 && routeFrame == posFrame) updateRouteProgress(cx, cy);
    const bool vTilted = (curSt == ST_3D_WHITE || curSt == ST_GTA6 || curSt == ST_DASHCAM);
    const bool vShowPolys = (curSt == 1 || curSt == ST_GTA6 || curSt == ST_GTA6_2D || curSt == ST_DASHCAM);
    const bool vShowLabels = false;
    const float vPlayerY = (curSt == ST_DASHCAM) ? 318.0f : (vTilted ? float(MAP_PY_3D) : (curSt == ST_BEELINE ? 270.0f : float(MAP_PY)));
    const float vScale = (curSt == ST_DASHCAM) ? fmaxf(1.90f, fminf(2.90f, sc * 2.55f))
                                               : (vTilted ? fmaxf(0.62f, fminf(1.21f, sc * 1.38f)) : sc);
    const float split = fmaxf(0.0f, routeProg);
    CoastVector::renderLiveTile(
        CoastVectorTile::tile, cx, cy, cs, sn, vTilted, nightOn, vScale,
        !cruiseOn && routeN > 1 && routeFrame == posFrame,
        split > 0.0f && trailMode == 1,
        routeN, split, routeX, routeY,
        curSt, vShowPolys, vShowLabels, vPlayerY);
    if (vTilted && (curSt == ST_GTA6 || curSt == ST_DASHCAM) && !cleanOn && routeFrame == posFrame && lightN > 0)
      CoastVector::drawRouteTrafficLights(lightN, cruiseOn ? 0.0f : routeProg, lightX, lightY, lightU);
    profMark(0);
    profMark(1);
  } else {
  if (useRaster) drawRasterMap(cx, cy, sc, cs, sn);     // v2.5 天地图图片地图
  else gfx->fillScreen(C_BLOCK);
  profMark(0);
  // 地图块里的要素（文件里已按：水面、绿地、细路 → 粗路 排好序）
  float lx = cx - mapOx, ly = cy - mapOy;
  const float roadW[6] = {0, 15, 12, 10, 7, 5};
  const bool vecPersp = is3dMinimal(styleIdx());
  const float vecViewR = vecPersp ? viewR * 2.2f : viewR;
  const float scCs = sc * cs, scSn = sc * sn;
  const bool beelineCorridor = false;
  static float bRx[64], bRy[64], bSegLen[64];
  int bRCnt = 0;
  float bMinX = 1e9f, bMaxX = -1e9f, bMinY = 1e9f, bMaxY = -1e9f;
  struct BeelineStub { float x0, y0, x1, y1, d0, d1; };
  static BeelineStub bStubs[256];
  int bStubN = 0;
  auto beelineDistAndCos = [&](float px, float py, float sx0, float sy0, float sx1, float sy1, float &outCos) -> float {
    outCos = 1.0f;
    if (bRCnt <= 0) return 1e9f;
    if (bRCnt == 1) {
      float dx = px - bRx[0], dy = py - bRy[0];
      return dx * dx + dy * dy;
    }
    float sdx = sx1 - sx0, sdy = sy1 - sy0;
    float slen2 = sdx * sdx + sdy * sdy;
    float best = 1e9f;
    int bestK = -1;
    for (int k = 0; k + 1 < bRCnt; k++) {
      float ax = bRx[k], ay = bRy[k];
      float abx = bRx[k + 1] - ax, aby = bRy[k + 1] - ay;
      float ab2 = abx * abx + aby * aby;
      float t = (ab2 > 0.001f) ? (((px - ax) * abx + (py - ay) * aby) / ab2) : 0.0f;
      if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
      float dx = px - (ax + abx * t), dy = py - (ay + aby * t);
      float d2 = dx * dx + dy * dy;
      if (d2 < best) { best = d2; bestK = k; }
    }
    if (bestK >= 0 && slen2 > 0.25f && bSegLen[bestK] > 0.03f) {
      float abx = bRx[bestK + 1] - bRx[bestK], aby = bRy[bestK + 1] - bRy[bestK];
      outCos = fabsf((sdx * abx + sdy * aby) / (sqrtf(slen2) * bSegLen[bestK]));
    }
    return best;
  };
  auto beelineDist2 = [&](float px, float py) -> float {
    float dummy = 1.0f;
    return beelineDistAndCos(px, py, px, py, px, py, dummy);
  };
  if (beelineCorridor) {
    updateRouteProgress(cx, cy);
    int startIdx = max(0, (int)routeProg - 4);
    float lastX = -1e5f, lastY = -1e5f;
    bool entered = false;
    for (int k = startIdx; k < routeN && bRCnt < 64; k++) {
      float dx = routeX[k] - cx, dy = routeY[k] - cy;
      float sx = CX + (dx * scCs - dy * scSn);
      float sy = MAP_PY - (dx * scSn + dy * scCs);
      bool onScr = (sx >= -70 && sx <= LCD_WIDTH + 70 && sy >= -70 && sy <= LCD_HEIGHT + 70);
      if (!onScr) {
        if (!entered) {
          bRx[0] = sx; bRy[0] = sy; bRCnt = 1;
          lastX = sx; lastY = sy;
          continue;
        }
        bRx[bRCnt] = sx; bRy[bRCnt] = sy; bRCnt++;
        break;
      }
      entered = true;
      if (bRCnt == 0 || (sx - lastX) * (sx - lastX) + (sy - lastY) * (sy - lastY) >= 14.0f * 14.0f || k == routeN - 1) {
        bRx[bRCnt] = sx; bRy[bRCnt] = sy; bRCnt++;
        lastX = sx; lastY = sy;
      }
    }
    for (int k = 0; k < bRCnt; k++) {
      if (bRx[k] < bMinX) bMinX = bRx[k];
      if (bRx[k] > bMaxX) bMaxX = bRx[k];
      if (bRy[k] < bMinY) bMinY = bRy[k];
      if (bRy[k] > bMaxY) bMaxY = bRy[k];
      if (k + 1 < bRCnt) {
        float abx = bRx[k + 1] - bRx[k], aby = bRy[k + 1] - bRy[k];
        bSegLen[k] = sqrtf(abx * abx + aby * aby);
      }
    }
  }
  for (int i = 0; i < ((dragon || useRaster) ? 0 : mapFeatN); i++) {
    const int16_t *bx = featBox + 4 * i;
    if (bx[2] < lx - vecViewR || bx[0] > lx + vecViewR || bx[3] < ly - vecViewR || bx[1] > ly + vecViewR) continue;
    int np = featNp[i];
    if (np > POLY_PTS) np = POLY_PTS;
    const uint8_t *pp = mapShow + featOff[i];
    uint8_t cls = featCls[i];
    if (vecPersp) {
      if (cls & 0x80) continue; // 3D 极简矢量模式跳过大面积水面/绿地填充，保持纯粹高帧率路网
      int c = cls & 0x7F;
      if (c < 1 || c > 5) c = 5;
      const float baseW = fmaxf(1.5f, roadW[c] * wk * 0.42f);
      const uint16_t col = C_ROADM;
      int m = 0;
      float prevRx = 0, prevZ = 0;
      bool prevValid = false;
      for (int k = 0; k < np; k++) {
        if (m + 2 >= POLY_PTS) {
          mapPolyline(tmpX, tmpY, m, baseW, col, false, false);
          tmpX[0] = tmpX[m - 1]; tmpY[0] = tmpY[m - 1];
          m = 1;
        }
        float dx = rd16(pp + 4 * k) - lx, dy = rd16(pp + 4 * k + 2) - ly;
        float rx = (dx * cs - dy * sn) * sc;
        float ry = (dx * sn + dy * cs) * sc;
        float z = PERSP_Z0 + ry;
        if (k > 0) {
          if (prevZ >= 14.0f && z >= 14.0f) {
            if (!prevValid) {
              float p0 = PERSP_F / prevZ;
              tmpX[m] = CX + prevRx * p0;
              tmpY[m] = PERSP_HORIZON_Y + PERSP_SY * p0;
              m++;
            }
            float p1 = PERSP_F / z;
            tmpX[m] = CX + rx * p1;
            tmpY[m] = PERSP_HORIZON_Y + PERSP_SY * p1;
            m++;
            prevValid = true;
          } else if (prevZ >= 14.0f && z < 14.0f) {
            float tClip = (14.0f - prevZ) / (z - prevZ);
            float cxClip = prevRx + (rx - prevRx) * tClip;
            if (!prevValid) {
              float p0 = PERSP_F / prevZ;
              tmpX[m] = CX + prevRx * p0;
              tmpY[m] = PERSP_HORIZON_Y + PERSP_SY * p0;
              m++;
            }
            float p1 = PERSP_F / 14.0f;
            tmpX[m] = CX + cxClip * p1;
            tmpY[m] = PERSP_HORIZON_Y + PERSP_SY * p1;
            m++;
            if (m >= 2) mapPolyline(tmpX, tmpY, m, baseW, col, false, false);
            m = 0;
            prevValid = false;
          } else if (prevZ < 14.0f && z >= 14.0f) {
            float tClip = (14.0f - prevZ) / (z - prevZ);
            float cxClip = prevRx + (rx - prevRx) * tClip;
            float p0 = PERSP_F / 14.0f;
            tmpX[0] = CX + cxClip * p0;
            tmpY[0] = PERSP_HORIZON_Y + PERSP_SY * p0;
            float p1 = PERSP_F / z;
            tmpX[1] = CX + rx * p1;
            tmpY[1] = PERSP_HORIZON_Y + PERSP_SY * p1;
            m = 2;
            prevValid = true;
          } else {
            prevValid = false;
          }
        } else if (z >= 14.0f) {
          float p0 = PERSP_F / z;
          tmpX[0] = CX + rx * p0;
          tmpY[0] = PERSP_HORIZON_Y + PERSP_SY * p0;
          m = 1;
          prevValid = true;
        }
        prevRx = rx;
        prevZ = z;
      }
      if (m >= 2) mapPolyline(tmpX, tmpY, m, baseW, col, false, false);
      continue;
    }
    for (int k = 0; k < np; k++) {
      float dx = rd16(pp + 4 * k) - lx, dy = rd16(pp + 4 * k + 2) - ly;
      tmpX[k] = CX + (dx * scCs - dy * scSn);
      tmpY[k] = MAP_PY - (dx * scSn + dy * scCs);
    }
    if (cls & 0x80) {
      if (styleIdx() == ST_BEELINE || styleIdx() == ST_MINIMAL || styleIdx() == ST_3D_WHITE) continue;
      int pc = cls & 0x7F;
      uint16_t bldCol = (styleIdx() == ST_GTA6 || styleIdx() == ST_GTA6_2D) ? (nightOn ? 0x29CB : 0x9DD9) : (nightOn ? 0x2945 : 0xBDF7);
      uint16_t pcol = (pc == 11) ? C_WATER : (pc == 13 ? bldCol : C_PARK);
      mapFillPoly(tmpX, tmpY, np, pcol);
    } else {
      int c = cls & 0x7F;
      if (c < 1 || c > 5) c = 5;
      if (beelineCorridor && bRCnt > 0) {
        float pMinX = 1e9f, pMaxX = -1e9f, pMinY = 1e9f, pMaxY = -1e9f;
        for (int k = 0; k < np; k++) {
          if (tmpX[k] < pMinX) pMinX = tmpX[k];
          if (tmpX[k] > pMaxX) pMaxX = tmpX[k];
          if (tmpY[k] < pMinY) pMinY = tmpY[k];
          if (tmpY[k] > pMaxY) pMaxY = tmpY[k];
        }
        if (pMaxX < bMinX - 45.0f || pMinX > bMaxX + 45.0f || pMaxY < bMinY - 45.0f || pMinY > bMaxY + 45.0f) {
          continue;
        }
        const float MAX_R2 = 42.0f * 42.0f;
        const float HIT_R2 = 14.0f * 14.0f;
        bool touchesRoute = false;
        for (int k = 0; k + 1 < np; k++) {
          float cMid = 1.0f;
          float dEnd = beelineDistAndCos(tmpX[k], tmpY[k], tmpX[k], tmpY[k], tmpX[k + 1], tmpY[k + 1], cMid);
          float dMid = beelineDistAndCos((tmpX[k] + tmpX[k + 1]) * 0.5f, (tmpY[k] + tmpY[k + 1]) * 0.5f, tmpX[k], tmpY[k], tmpX[k + 1], tmpY[k + 1], cMid);
          if ((dEnd <= HIT_R2 || dMid <= HIT_R2) && cMid <= 0.65f) {
            touchesRoute = true; break;
          }
        }
        if (touchesRoute) {
          for (int k = 0; k + 1 < np && bStubN < 256; k++) {
            float ax = tmpX[k], ay = tmpY[k], bx2 = tmpX[k + 1], by2 = tmpY[k + 1];
            float segLen = sqrtf((bx2 - ax) * (bx2 - ax) + (by2 - ay) * (by2 - ay));
            if (segLen < 0.5f) continue;
            float segCos = 1.0f;
            beelineDistAndCos((ax + bx2) * 0.5f, (ay + by2) * 0.5f, ax, ay, bx2, by2, segCos);
            if (segCos > 0.65f) continue;
            int steps = max(1, (int)ceilf(segLen / 20.0f));
            for (int st = 0; st < steps && bStubN < 256; st++) {
              float t0 = (float)st / steps, t1 = (float)(st + 1) / steps;
              float sx0 = ax + (bx2 - ax) * t0, sy0 = ay + (by2 - ay) * t0;
              float sx1 = ax + (bx2 - ax) * t1, sy1 = ay + (by2 - ay) * t1;
              float da2 = beelineDist2(sx0, sy0), db2 = beelineDist2(sx1, sy1);
              float dm2 = beelineDist2((sx0 + sx1) * 0.5f, (sy0 + sy1) * 0.5f);
              if (da2 > MAX_R2 && db2 > MAX_R2 && dm2 > MAX_R2) continue;
              bStubs[bStubN++] = {sx0, sy0, sx1, sy1, sqrtf(da2), sqrtf(db2)};
            }
          }
        }
      } else {
        float rw = fmaxf(styleIdx() == ST_BEELINE ? 1.5f : 2.0f, roadW[c] * wk * (styleIdx() == ST_BEELINE ? 0.65f : 1.0f));
        mapPolyline(tmpX, tmpY, np, rw, C_ROADM, false, false);
      }
    }
  }
  if (bStubN > 0) {
    uint16_t *fb = gfx->getFramebuffer();
    if (fb) {
      const float off = 5.0f, halfW = 1.2f, pad = off + halfW + 1.5f;
      for (int s = 0; s < bStubN; s++) {
        const float x0 = bStubs[s].x0, y0 = bStubs[s].y0, x1 = bStubs[s].x1, y1 = bStubs[s].y1;
        const float dx = x1 - x0, dy = y1 - y0, len2 = dx * dx + dy * dy;
        if (len2 < 0.5f) continue;
        const float len = sqrtf(len2), invLen = 1.0f / len;
        const float ux = dx * invLen, uy = dy * invLen;
        const float nx = -uy, ny = ux;
        const float d0 = bStubs[s].d0, d1 = bStubs[s].d1;
        int ya = max(0, (int)floorf(fminf(y0, y1) - pad));
        int yb = min(LCD_HEIGHT - 1, (int)ceilf(fmaxf(y0, y1) + pad));
        int xa = max(0, (int)floorf(fminf(x0, x1) - pad));
        int xb = min(LCD_WIDTH - 1, (int)ceilf(fmaxf(x0, x1) + pad));
        for (int iy = ya; iy <= yb; iy++) {
          const int cL = mapCircleRows.left[iy], cR = mapCircleRows.right[iy];
          int xStart = max(xa, cL), xEnd = min(xb, cR);
          if (xStart > xEnd) continue;
          float py = iy + 0.5f - y0;
          uint16_t *row = fb + iy * LCD_WIDTH;
          for (int ix = xStart; ix <= xEnd; ix++) {
            float px = ix + 0.5f - x0;
            float u = px * ux + py * uy;
            if (u < -0.5f || u > len + 0.5f) continue;
            float endCov = 1.0f;
            if (u < 0.5f) endCov = u + 0.5f;
            else if (u > len - 0.5f) endCov = len + 0.5f - u;
            if (endCov <= 0.0f) continue;
            float perp = fabsf(px * nx + py * ny);
            float dRail = fabsf(perp - off) - halfW;
            if (dRail >= 0.5f) continue;
            float cov = (dRail <= -0.5f) ? 1.0f : (0.5f - dRail);
            float t = u * invLen;
            if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
            float dRoute = d0 + (d1 - d0) * t;
            float fade = 1.0f;
            if (dRoute > 14.0f) {
              fade = 1.0f - (dRoute - 14.0f) * (1.0f / 26.0f);
              if (fade <= 0.0f) continue;
              fade = fade * fade * (3.0f - 2.0f * fade);
            }
            int a = (int)(cov * endCov * fade * 256.0f + 0.5f);
            if (a <= 0) continue;
            row[ix] = (a >= 256) ? C_WHITE : blendF(row[ix], C_WHITE, a);
          }
        }
      }
    }
  }
  {                                                     // v6.1 风格特效（画在路线下面）
    int st = styleIdx();
    if (st == ST_DRAGON) DragonRadar::drawGrid(gfx, LCD_WIDTH, LCD_HEIGHT, nightOn);
    else if (st == ST_BLUEPRINT) drawBlueprintGrid(cx, cy, sc, cs, sn, viewR);
    else if (st == ST_RADAR) drawRadarSweep();
    else if (st == ST_COMPASS) drawHexGrid();
  }
  profMark(1);
  // 导航路线（带深色描边）；v3.0 车已经走过的部分变灰或不画
  // v7.6 巡航没有路线：上一次导航留下的路线、原路线、路况、红绿灯、终点都不画，道路保持原色
  if (!dragon && !cruiseOn) drawGhost(cx, cy, sc, cs, sn, viewR, fmaxf(3, 5 * wk));   // v4.4 原路线（导入的分享路线）
  if (!cruiseOn && routeN > 1 && routeFrame == posFrame) {
    updateRouteProgress(cx, cy);
    float split = routeProg >= 0 ? routeProg : 0;
    float w1 = styleIdx() == ST_BEELINE ? fmaxf(6, 11 * wk) : fmaxf(4, 9 * wk);
    float w0 = styleIdx() == ST_BEELINE ? w1 : fmaxf(6, 13 * wk);
    uint16_t rOutCol = styleIdx() == ST_BEELINE ? C_ROUTE : C_ROUTE2;
    if (split > 0 && trailMode == 1)
      drawRouteRange(0, split, cx, cy, sc, cs, sn, viewR, w0 * 0.8f, w1 * 0.75f, TH.done2, TH.done);
    const bool curvedCenter = !dragon && styleIdx() != ST_MINIMAL && styleIdx() != ST_BEELINE && !is3dMinimal(styleIdx()) && curveOn && routeCurv;
    drawRouteRangeEx(split, (float)(routeN - 1), cx, cy, sc, cs, sn, viewR, w0, w1, rOutCol, C_ROUTE, !curvedCenter);
    if (styleIdx() == ST_BEELINE && routeN > 2) {
      auto toScr = [&](int idx, float &ox, float &oy) {
        float dx = routeX[idx] - cx, dy = routeY[idx] - cy;
        ox = CX + (dx * scCs - dy * scSn);
        oy = MAP_PY - (dx * scSn + dy * scCs);
      };
      int kStart = max(1, (int)ceilf(split));
      bool hasCand = false;
      float candX = 0, candY = 0, candCos = 1.0f;
      float lastDotX = -1e5f, lastDotY = -1e5f;
      for (int k = kStart; k < routeN - 1; k++) {
        float sx, sy; toScr(k, sx, sy);
        if ((sx - CX) * (sx - CX) + (sy - CX) * (sy - CX) > 215.0f * 215.0f) {
          if (hasCand) { viceAACircle(candX, candY, 2.4f, C_BLACK); lastDotX = candX; lastDotY = candY; hasCand = false; }
          if (k > kStart + 12) break;
          continue;
        }
        float bx = sx, by = sy, fx = sx, fy = sy;
        bool okB = false, okF = false;
        for (int kb = k - 1; kb >= 0; kb--) {
          toScr(kb, bx, by);
          if ((sx - bx) * (sx - bx) + (sy - by) * (sy - by) >= 16.0f * 16.0f) { okB = true; break; }
        }
        for (int kf = k + 1; kf < routeN; kf++) {
          toScr(kf, fx, fy);
          if ((fx - sx) * (fx - sx) + (fy - sy) * (fy - sy) >= 16.0f * 16.0f) { okF = true; break; }
        }
        if (!okB || !okF) continue;
        float v1x = sx - bx, v1y = sy - by, v2x = fx - sx, v2y = fy - sy;
        float l12 = (v1x * v1x + v1y * v1y) * (v2x * v2x + v2y * v2y);
        if (l12 < 1.0f) continue;
        float cosT = (v1x * v2x + v1y * v2y) / sqrtf(l12);
        if (cosT < 0.86f) {
          if ((sx - lastDotX) * (sx - lastDotX) + (sy - lastDotY) * (sy - lastDotY) < 24.0f * 24.0f) continue;
          if (!hasCand) {
            hasCand = true; candX = sx; candY = sy; candCos = cosT;
          } else if ((sx - candX) * (sx - candX) + (sy - candY) * (sy - candY) < 24.0f * 24.0f) {
            if (cosT < candCos) { candX = sx; candY = sy; candCos = cosT; }
          } else {
            viceAACircle(candX, candY, 2.4f, C_BLACK);
            lastDotX = candX; lastDotY = candY;
            candX = sx; candY = sy; candCos = cosT;
          }
        } else if (hasCand && (sx - candX) * (sx - candX) + (sy - candY) * (sy - candY) >= 24.0f * 24.0f) {
          viceAACircle(candX, candY, 2.4f, C_BLACK);
          lastDotX = candX; lastDotY = candY;
          hasCand = false;
        }
      }
      if (hasCand) viceAACircle(candX, candY, 2.4f, C_BLACK);
    }
    if (curvedCenter) drawRouteCurved(split, (float)(routeN - 1), cx, cy, sc, cs, sn, viewR, w1);   // v6.1
    if (!dragon && styleIdx()!=ST_MINIMAL && styleIdx()!=ST_BEELINE && !is3dMinimal(styleIdx())) drawTraffic(cx, cy, sc, cs, sn, viewR, w0, w1, split);                       // v5.0 路况颜色
  }
  }
  profMark(2);
  obsN = 0;                                             // v3.8 占位框从头登记
  if (dragon) {
    bool hudCam = hasCam; hasCam = false; // This style hides the camera badge.
    addHudObstacles(); hasCam = hudCam;
  } else addHudObstacles();
  const bool isBeeline = (styleIdx() == ST_BEELINE);
  if (!dragon && !isBeeline && !cleanOn && !(useVtx1Sram && (styleIdx() == ST_GTA6 || styleIdx() == ST_DASHCAM))) drawMapLights(cx, cy, sc, cs, sn);   // v3.2 路线及巡航红绿灯（v4.9 清爽模式不画）
  if (!dragon && !isBeeline) drawMapCams(cx, cy, sc, cs, sn);                      // v3.5 电子眼
  if (!dragon && !isBeeline && !cruiseOn) drawMapWaypoints(cx, cy, sc, cs, sn);    // 途经点序号圆标
  if (!cruiseOn) drawDestBlip(cx, cy, sc, cs, sn);      // v2.9 目的地标记（v7.6 巡航没有目的地）
  drawPlayer(CX, (styleIdx() == ST_DASHCAM) ? 318 : ((is3dMinimal(styleIdx()) || styleIdx() == ST_GTA6) ? MAP_PY_3D : (isBeeline ? 270 : MAP_PY)));
  profMark(3);
  // 去掉周围暗圈，让地图铺满整个 466×466 圆形屏幕
  profMark(4);
  if (styleIdx() == ST_COMPASS) drawCompassRose(viewHdg);   // v6.1 罗盘刻度
  else if (!dragon && !isBeeline && styleIdx() != ST_HUD_3D) drawNorth(viewHdg);   // v2.9 北向标记
  if (!dragon && !isBeeline && !cleanOn && styleIdx() != ST_HUD_3D) drawCamIcons(cx, cy, sc, cs, sn);       // v3.8 电子眼图标（v4.9 清爽模式不画）
  profMark(5);
  unsigned long tMapDone = millis();                   // v2.6 统计：画地图用时
  mapMsAcc += tMapDone - t;

  // 边框和信息
  // v4.9 清爽模式：测速牌、超速红圈、底部行程信息（到达时间/里程/红绿灯数）都不显示
  bool saveCam = hasCam, saveTrip = tripOn;
  if (cleanOn || dragon) { hasCam = false; tripOn = false; }
  bool over = hasCam && camLimit > 0 && speedKmh > camLimit;
  if (!isBeeline) {                                     // v5.9 外圈一次画完
    bool isNear = navDist <= STAGE_NEAR_M;
    // v7.4 平时外圈是行程环；出现转弯倒计时就换成倒计时环（盖掉行程环）
    float tp = ringActive ? -1 : tripFrac();
    drawRingLayer(navDir != "S" && tp < 0, ringActive ? ringShown : 0, isNear ? 8 : 6, isNear ? C_ORANGE : C_YELLOW, over, tp);
  }
  profMark(6);
  if (isBeeline) {
    drawBeelineOverlay();
    profMark(7);
    profMark(8);
  } else if (styleIdx() == ST_HUD_3D) {
    drawHud3dOverlay(over);
    profMark(7);
    junctionDraw(true);
    drawMapLanes();
    profMark(8);
    profMark(9);
  } else {
    drawMapSpeed(over);
    profMark(7);
    junctionDraw();
    drawMapLanes();                                       // v3.3 车道（车速下面）
    drawMapRoadName();                                    // 正向当前街道/路名胶囊
    profMark(8);
    drawMapBadge();
    profMark(9);
  }
  hasCam = saveCam; tripOn = saveTrip;
  drawNavHints(300);                                    // v5.0 重新规划中 / 更快路线 / GPS 信号弱
  if (styleIdx() != ST_HUD_3D) {
    char bbuf[8];
    snprintf(bbuf, sizeof(bbuf), "%d", max(0, batPct));
    int totalW = 24 + 6 + SmoothFont::measureWidth(bbuf, 1);
    drawBattery(CX - totalW / 2, 26, true);               // 电量居中贴近外圈内沿，透明描边无黑框
  }
  drawAccident();
  drawSectionSpeed();
  if (navZoomToastUntil && (long)(millis() - navZoomToastUntil) < 0 && (mapWidthMeters >= 350 || mapWidthMeters == 0)) {
    char zbuf[20];
    if (mapWidthMeters >= 350) snprintf(zbuf, sizeof(zbuf), "%dm", mapWidthMeters);
    else snprintf(zbuf, sizeof(zbuf), "AUTO");
    dimRect(CX - 54, 186, 108, 36, 14, 58);
    printCentered(String(zbuf), CX, 194, 3, C_CYAN);
  } else {
    navZoomToastUntil = 0;
  }
  profMark(10);
  // v2.9 小地图里不画顶部的蓝牙小圆点（会和 N 标记重叠；能收到地图就说明连着）
  needFlush = true;
  mapFrames++;
  mapDrawMsAcc += millis() - t;
  ovlMsAcc += millis() - tMapDone;
}

// v2.2 每 2 秒统计一次帧率，发给手机显示
void updateStats() {
  unsigned long now = millis();
  if (now - statAt < 2000) return;
  float secs = (now - statAt) / 1000.0f;
  if (statAt != 0 && mapFrames > 0) {
    uint32_t fc = flushCnt, fm = flushMsAcc;
    pendingStat = "S," + String(mapFrames / secs, 1) + "," + String(mapDrawMsAcc / mapFrames) + "," +
                  String(fc ? fm / fc : 0) + "," + String(qspiMHz) + "," +
                  String(mapMsAcc / mapFrames) + "," + String(ovlMsAcc / mapFrames) + "," + String(fastDev ? 1 : 0) + "," +
                  String(rasMsAcc / mapFrames) + "," + String(helperTask ? 2 : 1);   // v5.7 底图用时、几个核心在画
    String q = "Q";                                    // v5.8 分步用时（0.1 毫秒/帧）
    for (int i = 0; i < PROF_N; i++) q += "," + String(profAcc[i] / 100 / mapFrames);
    pendingProf = q;
#if FPS_SERIAL_DIAGNOSTICS
    int histValidN = 0;
    for (int hi = 0; hi < rasterHistCap; hi++) if (rasterHistValid[hi]) histValidN++;
    Serial.printf("FPSSTAT %s | %s | deg=%d st=%d vice=%d pal=%d | frame_gap_max_ms=%u raster_work_max_us=%u | pos=(%.0f,%.0f) pF=%d rV=%d rF=%d r=(%ld,%ld,%dx%d) bk=%d hist=%d/%d b3=(id=%d,%u/%u,d=%d) pw=%d\n",
                  pendingStat.c_str(), q.c_str(), screenDeg, styleIdx(), rasterViceValid ? 1 : 0, rasHasPal ? 1 : 0,
                  (unsigned)mapFrameGapMaxMs, (unsigned)rasterWorkMaxUs,
                  posX, posY, posFrame, rasterValid ? 1 : 0, rasterFrame,
                  (long)rasX0, (long)rasY0, rasW, rasH,
                  rasterBackValid ? 1 : 0, histValidN, rasterHistCap,
                  bulks[3].id, (unsigned)bulks[3].got, (unsigned)bulks[3].parts, bulks[3].done ? 1 : 0,
                  pendingRasterWork.active ? 1 : 0);
#endif
  }
#if FPS_SERIAL_DIAGNOSTICS
  mapFrameGapMaxMs = 0;
#endif
  rasterWorkMaxUs = 0;
  for (int i = 0; i < PROF_N; i++) profAcc[i] = 0;
  statAt = now; mapFrames = 0; mapDrawMsAcc = 0; mapMsAcc = 0; ovlMsAcc = 0; flushCnt = 0; flushMsAcc = 0; rasMsAcc = 0;
}

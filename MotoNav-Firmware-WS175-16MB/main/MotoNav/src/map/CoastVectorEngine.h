#pragma once
// True Local 2.5D Vector Cartography Engine (Route B Production v7 / VTX1 — MotoNav Coast Vector Lab).
// Upgrades over v6:
// 1. Live VTX1 tile rendering integrated into real-time Coast A (2D) & Coast B (2.5D) navigation
//    with live GPS tracking, heading rotation, and live AMap golden navigation route!
// 2. Zero-jaggy 3-pass coastal shoreline: AA sunlit sandbank -> slope-AA water polygon -> smooth
//    linear AA shallow turquoise shelf (strictly excluding near-plane clipped artificial edges!).
// 3. Waveshare DCI-P3 AMOLED calibrated daylight & night coastal palette + large-footprint height cap.
// 4. GTA 6 / Design-Mockup horizontal highway shields + 2-bit anti-aliased Chinese anchor labels
//    with strict HUD safe-zone & bounding-box collision avoidance (<0.5 ms total!).
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "CoastVectorScene.h"
#include "CoastVectorTile.h"
#include "IcePerspective.h"
#include "NavigationLayoutA.h"

namespace CoastVector {

// Inline 2-cycle Xtensa FPU min/max/abs (zero libm calls!)
static inline float flMin(float a, float b) { return a < b ? a : b; }
static inline float flMax(float a, float b) { return a > b ? a : b; }
static inline float flAbs(float a) { return a < 0.f ? -a : a; }

static inline void fillSpan16(uint16_t *line, int x0, int x1, uint16_t col) {
  int x = x0;
  if (x <= x1 && (x & 1)) { line[x++] = col; }
  const uint32_t pair = uint32_t(col) | (uint32_t(col) << 16);
  uint32_t *p32 = (uint32_t *)(line + x);
  int pairs = (x1 - x + 1) >> 1;
  while (pairs-- > 0) *p32++ = pair;
  x = int((uint16_t *)p32 - line);
  if (x <= x1) line[x] = col;
}

static inline void shadowSpan16(uint16_t *line, int x0, int x1, uint16_t qShadow) {
  // Refined ~25% architectural ground shadow: 3/4 bg + 1/4 shadow (zero libm calls, soft Studio look!)
  for (int x = x0; x <= x1; x++) {
    const uint16_t bg = line[x];
    const uint16_t h = uint16_t((bg & 0xF7DEu) >> 1);
    const uint16_t q = uint16_t((h & 0xF7DEu) >> 1);
    line[x] = uint16_t(h + q + qShadow);
  }
}

struct Palette {
  uint16_t hud, land, lots, park, forest;
  uint16_t water, shelf, sand;
  uint16_t localRoad, casing, bridgeCasing, arterial, trunk;
  uint16_t qShadow, wallFront, wallSide, roof, roofAlt, roofEdge;
  uint16_t routeEdge, routeFill, routePassed, routePassedEdge;
  uint16_t shieldFill, shieldEdge, shieldInk;
  uint16_t labelHalo, labelLand, labelWater, labelPark;
};

// VTX6.1 Calibrated Sunlit Day + True-OLED Midnight Night Coast Atlas palette!
static inline Palette makePalette(bool night) {
  auto C = [](uint32_t rgb) { return Classic::color(rgb); };
  if (!night) {
    // VTX6.2 Physical-AMOLED Calibrated Sunlit Day: rich sage-slate land + crisp casings + high-relief 3D buildings (zero white-out!)
    const uint16_t sh = C(0x384c4a);
    const uint16_t qSh = uint16_t(((sh & 0xF7DEu) >> 1 & 0xF7DEu) >> 1);
    return {
      C(0x0b1f22), C(0x8da49d), C(0x95aca5), C(0x58a47e), C(0x428866),
      C(0x2aa8be), C(0x5ec6d4), C(0xbfbba2),
      C(0xd4e2dc), C(0x52686a), C(0x44585c), C(0xedf5f2), C(0xffffff),
      qSh, C(0x6a8182), C(0x475d62), C(0xebeae2), C(0xdcdcd4), C(0xffffff),
      C(0x463618), C(0xffd56a), C(0x7c8e88), C(0x465652),
      C(0x1e6682), C(0xe2f2f2), C(0xffffff),
      C(0x162c2e), C(0xf8fcfa), C(0xeefcff), C(0xeefcf4)
    };
  }
  // VTX6.1 True-OLED Midnight Night: glare-free obsidian land & midnight water so golden route & HUD glow!
  const uint16_t sh = C(0x070e13);
  const uint16_t qSh = uint16_t(((sh & 0xF7DEu) >> 1 & 0xF7DEu) >> 1);
  return {
    C(0x03080c), C(0x202f38), C(0x253540), C(0x132e2a), C(0x0d221f),
    C(0x0b2d3c), C(0x184e62), C(0x1a2830),
    C(0x344652), C(0x0d171f), C(0x12202a), C(0x586f7d), C(0x7a92a0),
    qSh, C(0x1d2b34), C(0x111c23), C(0x384b56), C(0x2e404a), C(0x516876),
    C(0x281c0a), C(0xf8c358), C(0x2a3a43), C(0x121c22),
    C(0x123e54), C(0x7aa4b4), C(0xeef6f8),
    C(0x040b10), C(0xe2edf2), C(0x9be2f6), C(0xb4e2cc)
  };
}

static inline Palette makePaletteForStyle(int st, bool night) {
  auto C = [](uint32_t rgb) { return Classic::color(rgb); };
  auto mkQ = [](uint16_t sh) { return uint16_t(((sh & 0xF7DEu) >> 1 & 0xF7DEu) >> 1); };
  if (st == 1) { // 罪恶都市
    if (!night) {
      const uint16_t qSh = mkQ(C(0x6e6254));
      return {
        C(0x181410), C(0xe4d9c8), C(0xded2bf), C(0x76c06a), C(0x5aa650),
        C(0x4cc4d8), C(0x7cd8e6), C(0xd6c8b0),
        C(0x48423c), C(0x2a2520), C(0x302b26), C(0x3a342e), C(0x24201c),
        qSh, C(0x948d85), C(0x7e7870), 0xB574, 0xB574, 0x9471,
        C(0x781c64), C(0xf24bc8), 0xA4B4, 0x62CC,
        C(0x302824), C(0xe4d9c8), C(0xffffff),
        C(0x201814), C(0xffffff), C(0x6ff8ff), C(0xf24bc8)
      };
    }
    const uint16_t qSh = mkQ(C(0x0e081a));
    return {
      C(0x120a24), C(0x22183a), C(0x281c44), C(0x14382e), C(0x0e2a22),
      C(0x0c3448), C(0x18526c), C(0x2c2046),
      C(0x584c78), C(0x18102a), C(0x201638), C(0x6a5c8e), C(0x8272aa),
      qSh, C(0x28203c), C(0x1e182e), 0x3129, 0x3129, 0x396B,
      C(0x50103a), C(0xf24bc8), 0x7370, 0x1063,
      C(0x2a1e44), C(0x9a88c0), C(0xffffff),
      C(0x100820), C(0xffffff), C(0x6ff8ff), C(0xf24bc8)
    };
  }
  if (st == 16 || st == 17 || st == 18) { // GTA6 罪恶海湾 3D / 第一视角 3D / 罪恶海湾 2D（晴朗粉蓝海湾 + 奶油主干道 + 淡蓝建筑）
    if (!night) {
      const uint16_t qSh = mkQ(C(0x889cb8));
      return {
        C(0x182838), C(0xdde5f0), C(0xd4dfec), C(0x86d094), C(0x6cc07c),
        C(0x29a5cc), C(0x66cae3), C(0xf4e9b6),
        C(0xf3f6fa), C(0xb9c7da), C(0x9eb1ca), C(0xfbf9ee), C(0xfaf4d8),
        qSh, C(0x7898be), C(0x5c7ca2), 0x9DD9, 0x9598, 0x5BB2,
        C(0x6e1648), C(0xf23ca0), 0x7BF1, 0x4229,
        C(0x2b5078), C(0xe6eff8), C(0xffffff),
        C(0x1c2c3e), C(0xffffff), C(0xfff4c2), C(0xf23ca0)
      };
    }
    const uint16_t qSh = mkQ(C(0x080c14));
    return {
      C(0x0c1016), C(0x161f2e), C(0x1b2538), C(0x163c32), C(0x102e26),
      C(0x0a344a), C(0x165a74), C(0x262c38),
      C(0x3e4c62), C(0x101620), C(0x182030), C(0x5a6880), C(0x7c8aa2),
      qSh, C(0x1e2b46), C(0x141d32), 0x29CB, 0x218A, 0x1083,
      C(0x481030), C(0xfa4ca0), 0x3187, 0x1082,
      C(0x1c2838), C(0x88a4c0), C(0xffffff),
      C(0x0e1218), C(0xffffff), C(0xffe080), C(0xfa4ca0)
    };
  }
  if (st == 13) { // 3D 纯白极简
    const uint16_t qSh = mkQ(C(0xd0d4d8));
    return {
      C(0xf4f6f8), C(0xf4f6f8), C(0xf4f6f8), C(0xf4f6f8), C(0xf4f6f8),
      C(0xf4f6f8), C(0xf4f6f8), C(0xf4f6f8),
      C(0x9ea4aa), C(0xdce0e4), C(0xc8ced4), C(0x848a90), C(0x6c7278),
      qSh, C(0xf4f6f8), C(0xf4f6f8), C(0xf4f6f8), C(0xf4f6f8), C(0xf4f6f8),
      C(0x0e3c88), C(0x1a78f0), 0x94B2, 0xDEDB,
      C(0x283440), C(0x9aa4ae), C(0xffffff),
      C(0xeef2f6), C(0x182028), C(0x1a78f0), C(0x1a78f0)
    };
  }
  if (st == 15) { // 黑白极简
    const uint16_t qSh = mkQ(C(0x000000));
    return {
      C(0x000000), C(0x000000), C(0x000000), C(0x000000), C(0x000000),
      C(0x000000), C(0x000000), C(0x000000),
      C(0x787878), C(0x242424), C(0x343434), C(0x9a9a9a), C(0xb8b8b8),
      qSh, C(0x000000), C(0x000000), C(0x000000), C(0x000000), C(0x000000),
      C(0x404040), C(0xffffff), 0x4208, 0x0000,
      C(0x202020), C(0x888888), C(0xffffff),
      C(0x000000), C(0xffffff), C(0xffffff), C(0xffffff)
    };
  }
  return makePalette(night);
}

static constexpr int MaxPolys = 1200;
static constexpr int MaxPolyEdges = 15360;
static constexpr int MaxWallQuads = 4400;
static constexpr int MaxWallEdges = 16384;
static constexpr int MaxSegs = 1400;
static constexpr int MaxWaterEdges = 420;
static constexpr int MaxRouteSegs = 220;
static constexpr int BandShift = 3;   // 8 scanlines per spatial band
static constexpr int NumBands = 59;   // 59 * 8 = 472 >= 466
static constexpr int MiniRows = 4;    // 4-row internal SRAM tile buffer per core (3,728 B)

static constexpr uint8_t Bayer4[4][4] = {
  { 0,  8,  2, 10},
  {12,  4, 14,  6},
  { 3, 11,  1,  9},
  {15,  7, 13,  5}
};

static constexpr float CapLut[33] = {
  1.0000f, 0.9843f, 0.9682f, 0.9520f, 0.9354f, 0.9186f, 0.9014f, 0.8839f,
  0.8660f, 0.8478f, 0.8292f, 0.8101f, 0.7906f, 0.7706f, 0.7500f, 0.7289f,
  0.7071f, 0.6847f, 0.6614f, 0.6374f, 0.6124f, 0.5863f, 0.5590f, 0.5303f,
  0.5000f, 0.4677f, 0.4330f, 0.3953f, 0.3536f, 0.3062f, 0.2500f, 0.1768f, 0.0000f
};

static inline int fastFloor(float x) { return int(x + 4096.f) - 4096; }
static inline int fastCeil(float x)  { return 4096 - int(4096.f - x); }

struct ScreenPt { float x, y; uint8_t clipped; };

struct PolyEdge {
  float y0, y1, x0, invDy;
  float xMin, xMax;
  float halfAA, stepAA;
};

struct ProjPoly {
  uint16_t edgeOff;
  uint16_t wallOff;
  uint8_t edgeN, wallN, kind, variant;
  int16_t minY, maxY;
  int16_t baseMaxY;
  int16_t roofMinY, roofMaxY;
  int16_t shMinY, shMaxY;
  float shOffX, shOffY;
  float sortDepth;
};

struct WallQuad {
  uint16_t edgeOff;
  uint8_t edgeN, shade;
  int16_t minY, maxY;
  float depthY;
  float baseX0, baseY0, baseSlope; // Ground-contact edge (ax, ay) -> (bx, by) for crisp base plinth & AO
  float liftY;
};

struct ProjSeg {
  float ax, ay, bx, by;
  float ux, uy;
  float invDy, invUx, secY;
  float aaSpan, stepA;
  float halfW, casingW;
  float invROut2, invRCas2;
  int16_t minY, maxY;
  uint8_t rank, bridge;
};

struct ProjShield {
  float x, y;
  char code[8];
};

struct Workspace {
  PolyEdge polyEdges[MaxPolyEdges];
  PolyEdge wallEdges[MaxWallEdges];
  WallQuad wallQuads[MaxWallQuads];
  ProjPoly polys[MaxPolys];
  uint16_t bldgOrder[MaxPolys];
  ProjSeg segs[MaxSegs];
  ProjSeg routeSegs[MaxRouteSegs];
  ProjSeg passedSegs[64];
  ProjSeg waterEdges[MaxWaterEdges];

  // Separate land-area bins (0,1,2) vs water-area bins (3,4) for zero-jaggy 3-pass coastal shoreline!
  uint16_t landBin[NumBands][32];
  uint16_t waterPolyBin[NumBands][20];
  uint16_t waterEdgeBin[NumBands][64];
  uint16_t localBin[NumBands][112];
  uint16_t majorBin[NumBands][112];
  uint16_t bldgBin[NumBands][280];
  uint16_t routeBin[NumBands][48];
  uint16_t passedBin[NumBands][32];
  uint8_t landBinN[NumBands];
  uint8_t waterPolyBinN[NumBands];
  uint8_t waterEdgeBinN[NumBands];
  uint8_t localBinN[NumBands];
  uint8_t majorBinN[NumBands];
  uint16_t bldgBinN[NumBands];
  uint8_t routeBinN[NumBands];
  uint8_t passedBinN[NumBands];

  uint8_t vigLut8[466];
  int8_t vigTilted;
  int8_t vigNight;

  int polyEdgeN, wallEdgeN, wallQuadN, polyN, bldgN, segN, routeSegN, passedSegN, waterEdgeN;
  Palette pal;
  IcePerspective::View view;
  uint16_t *fb;
  uint16_t *bandBuf[2];
  bool tilted;
  bool night;
  int styleId;
  ProjShield autoShield;
  bool autoShieldValid;
  uint32_t profPrepUs, profRowsUs, profHudUs;
};

static Workspace *ws = nullptr;

static bool ensureWorkspace() {
  if (ws) return true;
  ws = (Workspace *)ps_malloc(sizeof(Workspace));
  if (!ws && !pendingRasterWork.active) {
    if (rasterWorkBuf) {
      free(rasterWorkBuf);
      rasterWorkBuf = nullptr;
      ws = (Workspace *)ps_malloc(sizeof(Workspace));
    }
    while (!ws && rasterHistCap > 0) {
      int hi = --rasterHistCap;
      if (rasterHistBuf[hi]) { free(rasterHistBuf[hi]); rasterHistBuf[hi] = nullptr; }
      rasterHistValid[hi] = false;
      ws = (Workspace *)ps_malloc(sizeof(Workspace));
    }
    if (!ws && rasterBackBuf) {
      rasterBackValid = false;
      free(rasterBackBuf);
      rasterBackBuf = nullptr;
      ws = (Workspace *)ps_malloc(sizeof(Workspace));
    }
  }
  if (!ws) return false;
  ws->vigTilted = -1;
  ws->vigNight = -1;
  ws->bandBuf[0] = ws->bandBuf[1] = nullptr;
  const size_t bandBytes = size_t(MiniRows) * 466u * sizeof(uint16_t);
  for (int c = 0; c < 2; c++) {
#ifdef ARDUINO
    ws->bandBuf[c] = (uint16_t *)heap_caps_malloc(bandBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!ws->bandBuf[c]) ws->bandBuf[c] = (uint16_t *)ps_malloc(bandBytes);
#else
    ws->bandBuf[c] = (uint16_t *)malloc(bandBytes);
#endif
    if (!ws->bandBuf[c]) {
      for (int k = 0; k < c; k++) free(ws->bandBuf[k]);
      free(ws); ws = nullptr;
      return false;
    }
  }
  return true;
}

void releaseWorkspace() {
  if (ws) {
    if (ws->bandBuf[0]) free(ws->bandBuf[0]);
    if (ws->bandBuf[1]) free(ws->bandBuf[1]);
    free(ws);
    ws = nullptr;
  }
}

static inline uint16_t blend5(uint16_t bg, uint16_t fg, uint32_t a5) {
  if (a5 == 0) return bg;
  if (a5 >= 32) return fg;
  const uint32_t mix = ((AtlasFine::spread565(bg) * (32u - a5) + AtlasFine::spread565(fg) * a5) >> 5) & 0x07E0F81Fu;
  return uint16_t(mix | (mix >> 16));
}

static void prepareVignetteLut(bool tilt, bool night = true) {
  const int8_t tKey = tilt ? 1 : 0, nKey = night ? 1 : 0;
  if (ws->vigTilted == tKey && ws->vigNight == nKey) return;
  ws->vigTilted = tKey;
  ws->vigNight = nKey;
  // Full-disc edge-to-edge map: disable dark top/bottom vignette ring
  memset(ws->vigLut8, 0, sizeof(ws->vigLut8));
}

static inline void makePolyEdge(PolyEdge &e, float x0, float y0, float x1, float y1, bool slopeAA) {
  if (y1 < y0) {
    float tx = x0; x0 = x1; x1 = tx;
    float ty = y0; y0 = y1; y1 = ty;
  }
  const float dy = y1 - y0;
  const float invDy = (dy > 1e-6f) ? ((x1 - x0) / dy) : 0.f;
  e.y0 = y0; e.y1 = y1; e.x0 = x0; e.invDy = invDy;
  e.xMin = flMin(x0, x1);
  e.xMax = flMax(x0, x1);
  if (slopeAA) {
    // Smooth subpixel slope-coverage AA (capped at 2.0px half-width to avoid wide blurry 3D roof/wall seam shimmer)
    const float absS = flAbs(invDy);
    e.halfAA = flMax(0.72f, flMin(2.0f, 0.52f + 0.48f * absS));
    e.stepAA = 16.f / e.halfAA;
    return;
  }
  e.halfAA = 0.f;
  e.stepAA = 32.f;
}

static inline void buildProjSeg(ProjSeg &s, float x0, float y0, float x1, float y1,
                                float hw, float cw, int16_t minY, int16_t maxY,
                                uint8_t rank, uint8_t bridge) {
  if (y0 > y1) {
    float tx = x0; x0 = x1; x1 = tx;
    float ty = y0; y0 = y1; y1 = ty;
  }
  const float dx = x1 - x0, dy = y1 - y0;
  const float len = sqrtf(dx * dx + dy * dy);
  const float invLen = (len > 1e-4f) ? (1.f / len) : 0.f;
  s.ax = x0; s.ay = y0; s.bx = x1; s.by = y1;
  s.ux = dx * invLen;
  s.uy = dy * invLen;
  const bool horiz = (dy <= 1e-3f || s.uy <= 1e-3f);
  s.invDy = horiz ? 0.f : (dx / dy);
  s.invUx = (flAbs(s.ux) > 1e-3f) ? (s.uy / s.ux) : 0.f;
  s.secY = horiz ? 1e6f : (1.f / s.uy);
  if (horiz) s.uy = 0.f;
  s.aaSpan = 1.45f * s.secY;
  s.stepA = 22.069f * s.uy;
  s.halfW = hw; s.casingW = cw;
  const float rO = hw + 0.65f, rC = cw + 0.65f;
  s.invROut2 = 32.f / (rO * rO);
  s.invRCas2 = (cw > 0.f) ? (32.f / (rC * rC)) : 0.f;
  s.minY = minY; s.maxY = maxY;
  s.rank = rank; s.bridge = bridge;
}

template <int Cap, typename CountT>
static inline void binAdd(uint16_t bins[NumBands][Cap], CountT counts[NumBands],
                          int minY, int maxY, uint16_t idx) {
  int b0 = minY >> BandShift;
  int b1 = maxY >> BandShift;
  if (b0 < 0) b0 = 0;
  if (b1 >= NumBands) b1 = NumBands - 1;
  for (int b = b0; b <= b1; b++) {
    CountT &n = counts[b];
    if (n < Cap) bins[b][n++] = idx;
  }
}

static inline bool projectWorldPoint(float wx, float wy, const IcePerspective::View &v, float &sx, float &sy) {
  const float dx = wx - v.cx, dy = wy - v.cy;
  const float r = dx * v.cs - dy * v.sn;
  const float f = dx * v.sn + dy * v.cs;
  const float invSc = v.tilted ? 1.f : (1.f / flMax(0.20f, v.nearScale));
  const float minFwd = v.tilted ? (-v.depth() * 0.52f) : (-(480.f - v.playerY) * invSc - 120.f);
  const float maxFwd = v.tilted ? 1100.f : ((v.playerY + 20.f) * invSc + 120.f);
  if (f < minFwd || f > maxFwd) return false;
  const float sl = v.slope();
  if (v.tilted) {
    const float invD = 1.f / (1.f + f / v.depth());
    sx = IcePerspective::Center + v.nearScale * r * invD;
    sy = v.playerY - sl * f * invD;
  } else {
    sx = IcePerspective::Center + v.nearScale * r;
    sy = v.playerY - sl * f;
  }
  return true;
}

template <typename PtT>
static int projectPolygonT(const PtT *src, int n, float originX, float originY,
                           const IcePerspective::View &v, ScreenPt *dst, int cap,
                           float &avgDen, float &worldArea2, float &sortDepth, bool isBuilding) {
  float lr[56], lf[56];
  if (n > 50) n = 50;
  const float invSc = v.tilted ? 1.f : (1.f / flMax(0.20f, v.nearScale));
  const float minFwd = v.tilted ? (-v.depth() * 0.50f) : (-(480.f - v.playerY) * invSc - 160.f);
  const float maxFwd = v.tilted ? 1250.f : ((v.playerY + 20.f) * invSc + 160.f);
  const float maxSide = v.tilted ? 1150.f : (260.f * invSc + 160.f);
  float minR = 1e9f, maxR = -1e9f, minF = 1e9f, maxF = -1e9f;
  float fSum = 0.f;
  float a2 = 0.f;
  for (int i = 0; i < n; i++) {
    const float wx = originX + src[i].x * 0.5f - v.cx;
    const float wy = originY + src[i].y * 0.5f - v.cy;
    const float r = wx * v.cs - wy * v.sn;
    const float f = wx * v.sn + wy * v.cs;
    lr[i] = r; lf[i] = f;
    fSum += f;
    if (r < minR) minR = r;
    if (r > maxR) maxR = r;
    if (f < minF) minF = f;
    if (f > maxF) maxF = f;
  }
  if (maxF < minFwd || minF > maxFwd) return 0;
  if (isBuilding && (maxR < -maxSide || minR > maxSide)) return 0;
  const float avgF = fSum / float(n);
  // Unclipped camera-space depth (larger f = farther = drawn first): immune to near-plane clipping & y=465 clamp!
  sortDepth = 0.72f * minF + 0.28f * avgF;
  for (int i = 0, p = n - 1; i < n; p = i++) a2 += lr[p] * lf[i] - lr[i] * lf[p];
  worldArea2 = flAbs(a2);

  float cr[56], cf[56];
  uint8_t cClip[56];
  int cn = 0;
  if (v.tilted && minF < minFwd) {
    float pr = lr[n - 1], pf = lf[n - 1];
    bool pin = pf >= minFwd;
    for (int i = 0; i < n && cn < 54; i++) {
      const float r = lr[i], f = lf[i];
      const bool in = f >= minFwd;
      if (in != pin) {
        const float t = (minFwd - pf) / (f - pf);
        cr[cn] = pr + (r - pr) * t;
        cf[cn] = minFwd;
        cClip[cn] = 1; // Mark artificial near-plane clipped vertex!
        cn++;
      }
      if (in) { cr[cn] = r; cf[cn] = f; cClip[cn] = 0; cn++; }
      pr = r; pf = f; pin = in;
    }
  } else {
    for (int i = 0; i < n; i++) { cr[i] = lr[i]; cf[i] = lf[i]; cClip[i] = 0; }
    cn = n;
  }
  if (cn < 3 || cn > cap) return 0;
  const float invDepth = v.tilted ? (1.f / v.depth()) : 0.f;
  const float sl = v.slope();
  if (v.tilted) {
    for (int i = 0; i < cn; i++) {
      const float den = 1.f + cf[i] * invDepth;
      const float invD = 1.f / den;
      dst[i].x = IcePerspective::Center + v.nearScale * cr[i] * invD;
      dst[i].y = v.playerY - sl * cf[i] * invD;
      dst[i].clipped = cClip[i];
    }
    // Use unclipped centroid forward distance for avgDen -> zero height jump when vertices cross minFwd!
    avgDen = flMax(0.75f, 1.f + avgF * invDepth);
  } else {
    for (int i = 0; i < cn; i++) {
      dst[i].x = IcePerspective::Center + v.nearScale * cr[i];
      dst[i].y = v.playerY - sl * cf[i];
      dst[i].clipped = 0;
    }
    avgDen = 1.f;
  }
  return cn;
}

static bool projectSegment(float ax, float ay, float bx, float by, const IcePerspective::View &v,
                           float &sx0, float &sy0, float &sx1, float &sy1, float &denMid) {
  float dx = ax - v.cx, dy = ay - v.cy;
  float r0 = dx * v.cs - dy * v.sn, f0 = dx * v.sn + dy * v.cs;
  dx = bx - v.cx; dy = by - v.cy;
  float r1 = dx * v.cs - dy * v.sn, f1 = dx * v.sn + dy * v.cs;
  const float invSc = v.tilted ? 1.f : (1.f / flMax(0.20f, v.nearScale));
  const float minFwd = v.tilted ? (-v.depth() * 0.50f) : (-(480.f - v.playerY) * invSc - 160.f);
  const float maxFwd = v.tilted ? 3400.f : ((v.playerY + 20.f) * invSc + 160.f);
  if ((f0 < minFwd && f1 < minFwd) || (f0 > maxFwd && f1 > maxFwd)) return false;
  if (f0 < minFwd) { const float t = (minFwd - f0) / (f1 - f0); r0 += (r1 - r0) * t; f0 = minFwd; }
  if (f1 < minFwd) { const float t = (minFwd - f1) / (f0 - f1); r1 += (r0 - r1) * t; f1 = minFwd; }
  if (f0 > maxFwd) { const float t = (maxFwd - f0) / (f1 - f0); r0 += (r1 - r0) * t; f0 = maxFwd; }
  if (f1 > maxFwd) { const float t = (maxFwd - f1) / (f0 - f1); r1 += (r0 - r1) * t; f1 = maxFwd; }
  const float sl = v.slope();
  if (v.tilted) {
    const float invDepth = 1.f / v.depth();
    const float d0 = 1.f + f0 * invDepth, d1 = 1.f + f1 * invDepth;
    const float id0 = 1.f / d0, id1 = 1.f / d1;
    sx0 = IcePerspective::Center + v.nearScale * r0 * id0;
    sy0 = v.playerY - sl * f0 * id0;
    sx1 = IcePerspective::Center + v.nearScale * r1 * id1;
    sy1 = v.playerY - sl * f1 * id1;
    denMid = 0.5f * (d0 + d1);
  } else {
    sx0 = IcePerspective::Center + v.nearScale * r0;
    sy0 = v.playerY - sl * f0;
    sx1 = IcePerspective::Center + v.nearScale * r1;
    sy1 = v.playerY - sl * f1;
    denMid = 1.f;
  }
  return true;
}

static inline void resetFrameState(const IcePerspective::View &v, bool night, uint16_t *fb, int styleId = 21) {
  prepareVignetteLut(v.tilted, night);
  ws->pal = makePaletteForStyle(styleId, night);
  ws->view = v;
  ws->fb = fb;
  ws->tilted = v.tilted;
  ws->night = night;
  ws->styleId = styleId;
  ws->polyEdgeN = ws->wallEdgeN = ws->wallQuadN = ws->polyN = ws->bldgN = 0;
  ws->segN = ws->routeSegN = ws->passedSegN = ws->waterEdgeN = 0;
  ws->autoShieldValid = false;
  memset(ws->landBinN, 0, sizeof(ws->landBinN));
  memset(ws->waterPolyBinN, 0, sizeof(ws->waterPolyBinN));
  memset(ws->waterEdgeBinN, 0, sizeof(ws->waterEdgeBinN));
  memset(ws->localBinN, 0, sizeof(ws->localBinN));
  memset(ws->majorBinN, 0, sizeof(ws->majorBinN));
  memset(ws->bldgBinN, 0, sizeof(ws->bldgBinN));
  memset(ws->routeBinN, 0, sizeof(ws->routeBinN));
  memset(ws->passedBinN, 0, sizeof(ws->passedBinN));
}

template <typename PolyT, typename PtT>
static void __attribute__((optimize("O3"))) ingestPolys(
    const PolyT *polys, int polyCount, const PtT *verts,
    float originX, float originY, const IcePerspective::View &v) {
  ScreenPt tmpVerts[56];
  for (int i = 0; i < polyCount && ws->polyN < MaxPolys; i++) {
    const auto &pd = polys[i];
    if (pd.kind == 0) continue; // Skip subtle lots slab (frees CPU + polygon budget for stable 3D buildings!)
    if (ws->polyEdgeN + pd.n + 6 >= MaxPolyEdges) continue;
    float avgDen = 1.f, worldArea2 = 0.f, sortDepth = 0.f;
    const bool isBldg = (pd.kind == 5);
    const bool isWater = (pd.kind == 3 || pd.kind == 4);
    int cn = projectPolygonT(verts + pd.off, pd.n, originX, originY, v, tmpVerts, 56, avgDen, worldArea2, sortDepth, isBldg);
    if (cn < 3) continue;
    float minX = tmpVerts[0].x, maxX = minX, minY = tmpVerts[0].y, maxY = minY;
    for (int k = 1; k < cn; k++) {
      if (tmpVerts[k].x < minX) minX = tmpVerts[k].x;
      if (tmpVerts[k].x > maxX) maxX = tmpVerts[k].x;
      if (tmpVerts[k].y < minY) minY = tmpVerts[k].y;
      if (tmpVerts[k].y > maxY) maxY = tmpVerts[k].y;
    }
    const float topCullY = (ws->styleId == 17) ? 124.f : (v.tilted ? 24.f : -8.f);
    if (maxX < -8.f || minX > 474.f || maxY < topCullY || minY > 474.f) continue;
    if (isBldg) {
      const float bw = maxX - minX, bh = maxY - minY;
      const float minDim = v.tilted ? 1.8f : 2.2f;
      const float minLong = v.tilted ? 3.5f : 3.0f;
      const float bldgMinY = (ws->styleId == 17) ? 132.f : ((ws->styleId == 16) ? 52.f : 106.f);
      if ((bw < minDim && bh < minDim) || flMax(bw, bh) < minLong || (bw * bh < 5.0f) || (v.tilted && maxY < bldgMinY)) continue;
      if (!v.tilted) {
        const float cx = flMax(minX, flMin(233.f, maxX)) - 233.f;
        const float cy = flMax(minY, flMin(233.f, maxY)) - 233.f;
        if (cx * cx + cy * cy > 236.f * 236.f) continue;
      }
    }

    // Screen-space de-corrugation for 3D buildings: straighten micro staircase/balcony jags before roof & wall extrusion
    if (isBldg && v.tilted && cn > 4) {
      for (int pass = 0; pass < 3 && cn > 4; pass++) {
        bool removed = false;
        int outN = 0;
        for (int k = 0; k < cn; k++) {
          const ScreenPt &a = (outN > 0) ? tmpVerts[outN - 1] : tmpVerts[cn - 1];
          const ScreenPt &b = tmpVerts[k];
          const ScreenPt &c = tmpVerts[(k + 1 < cn) ? (k + 1) : 0];
          if (!b.clipped && (cn - (k - outN)) > 4) {
            const float abx = b.x - a.x, aby = b.y - a.y;
            const float bcx = c.x - b.x, bcy = c.y - b.y;
            const float acx = c.x - a.x, acy = c.y - a.y;
            const float l1Sq = abx * abx + aby * aby;
            const float l2Sq = bcx * bcx + bcy * bcy;
            const float acSq = acx * acx + acy * acy;
            const float cross = abx * acy - aby * acx;
            const float minEdgeSq = flMin(l1Sq, l2Sq);
            if (acSq < 1e-3f || cross * cross < 4.84f * acSq ||
                (minEdgeSq < 30.25f && cross * cross < 12.96f * acSq)) {
              removed = true;
              continue;
            }
          }
          tmpVerts[outN++] = b;
        }
        cn = outN;
        if (!removed) break;
      }
      if (cn < 3) continue;
    }

    // Smooth horizon emergence: buildings smoothly grow from flat at horizon to full 3D height (zero pop-in!)
    float liftY = 0.f;
    if (isBldg && v.tilted) {
      const bool dash3d = (ws->styleId == 17);
      const bool gta3d = (ws->styleId == 16);
      const float maxH = dash3d ? ((worldArea2 > 7200.f) ? 34.0f : 58.0f)
                                : (gta3d ? ((worldArea2 > 7200.f) ? 13.0f : 22.0f)
                                         : ((worldArea2 > 7200.f) ? 4.4f : 9.6f));
      const float emergeY0 = dash3d ? 132.f : (gta3d ? 52.f : 104.f);
      const float emerge = flMax(0.f, flMin(1.f, (maxY - emergeY0) * (1.f / 62.f)));
      const float hMul = dash3d ? 5.2f : (gta3d ? 2.2f : 1.05f);
      liftY = flMax(0.f, flMin(maxH, pd.height * hMul / flMax(0.75f, avgDen))) * emerge;
    }
    const float shiftX = (ws->styleId == 16 || ws->styleId == 17) ? 0.f : (liftY * 0.26f);

    const int eStart = ws->polyEdgeN;
    int j = cn - 1;
    // Universal analytical slope-coverage AA on ALL polygons (buildings, water, islands, parks, lots)!
    const bool useSlopeAA = true;
    for (int k = 0; k < cn && ws->polyEdgeN < MaxPolyEdges; k++) {
      const float y0 = tmpVerts[j].y - liftY, y1 = tmpVerts[k].y - liftY;
      const float x0 = tmpVerts[j].x, x1 = tmpVerts[k].x;
      j = k;
      if (y0 == y1) continue;
      makePolyEdge(ws->polyEdges[ws->polyEdgeN++], x0, y0, x1, y1, useSlopeAA);
    }
    const int eCount = ws->polyEdgeN - eStart;
    if (eCount < 2) { ws->polyEdgeN = eStart; continue; }

    ProjPoly pp{};
    pp.edgeOff = uint16_t(eStart);
    pp.edgeN = uint8_t(eCount);
    pp.kind = pd.kind;
    pp.variant = uint8_t(((int(originX + verts[pd.off].x * 0.5f) >> 4) ^ (int(originY + verts[pd.off].y * 0.5f) >> 4)) & 1);
    pp.baseMaxY = int16_t(min(465, fastCeil(flMin(470.f, maxY)) + 1));
    pp.roofMinY = int16_t(max(0, fastFloor(flMax(-10.f, minY - liftY)) - 1));
    pp.roofMaxY = int16_t(min(465, fastCeil(flMin(470.f, maxY - liftY)) + 1));

    const bool isDash = (ws->styleId == 17);
    const float shMinMaxY = isDash ? 148.f : 205.f;
    if (isBldg && v.tilted && maxY > shMinMaxY && (maxX - minX >= 8.f || maxY - minY >= 8.f)) {
      // Tight ground-hugging contact shadow in Dashcam 3D (prevents detached floating-shadow illusion!)
      const float sx = isDash ? (flMin(7.5f, liftY * 0.11f) + 1.4f) : (shiftX + liftY * 0.36f + 1.4f);
      const float sy = isDash ? (liftY + flMin(2.4f, liftY * 0.038f) + 0.6f) : (liftY + liftY * 0.22f + 1.0f);
      pp.shOffX = sx;
      pp.shOffY = sy;
      pp.shMinY = int16_t(max(0, fastFloor(flMax(-10.f, minY - liftY + sy))));
      pp.shMaxY = int16_t(min(465, fastCeil(flMin(470.f, maxY - liftY + sy))));
    } else {
      pp.shOffX = pp.shOffY = 0.f;
      pp.shMinY = 1; pp.shMaxY = 0;
    }
    pp.minY = pp.roofMinY;
    pp.maxY = max(pp.baseMaxY, pp.shMaxY);
    pp.sortDepth = sortDepth;
    pp.wallOff = uint16_t(ws->wallQuadN);
    pp.wallN = 0;

    if (isBldg && liftY >= 0.5f && ws->wallQuadN < MaxWallQuads) {
      float area2 = 0.f;
      for (int k = 0, p = cn - 1; k < cn; p = k++) {
        area2 += tmpVerts[p].x * tmpVerts[k].y - tmpVerts[k].x * tmpVerts[p].y;
      }
      const float orient = (area2 >= 0.f) ? 1.f : -1.f;
      for (int k = 0, p = cn - 1; k < cn && ws->wallQuadN < MaxWallQuads && ws->wallEdgeN + 4 < MaxWallEdges; p = k++) {
        const ScreenPt &a = tmpVerts[p], &b = tmpVerts[k];
        if (a.clipped && b.clipped) continue; // Never extrude an artificial near-plane cut wall!
        const float dx = b.x - a.x, dy = b.y - a.y;
        const float nx = orient * dy, ny = -orient * dx;
        if (nx * shiftX + ny * liftY <= 0.35f * liftY) continue;
        if (shiftX == 0.f && flAbs(dx) < 1.15f) continue; // Suppress 1px edge-on sliver flicker!
        const float qx[4] = { a.x, b.x, b.x + shiftX, a.x + shiftX };
        const float qy[4] = { a.y - liftY, b.y - liftY, b.y, a.y };
        const int weStart = ws->wallEdgeN;
        for (int e = 0, ep = 3; e < 4; ep = e++) {
          if (qy[e] == qy[ep]) continue;
          makePolyEdge(ws->wallEdges[ws->wallEdgeN++], qx[ep], qy[ep], qx[e], qy[e], true);
        }
        const int weN = ws->wallEdgeN - weStart;
        if (weN < 2) { ws->wallEdgeN = weStart; continue; }
        const float qMinY = flMin(qy[0], qy[1]), qMaxY = flMax(qy[2], qy[3]);
        WallQuad wq;
        wq.edgeOff = uint16_t(weStart);
        wq.edgeN = uint8_t(weN);
        // Smooth directional wall shading (0..32) instead of binary 0/1 flip -> zero rotation flicker!
        const float nLen = sqrtf(nx * nx + ny * ny);
        const float sun = (nLen > 1e-4f) ? ((nx / nLen) * 0.5f + 0.5f) : 0.5f;
        wq.shade = uint8_t(flMax(0.f, flMin(32.f, sun * 32.f)));
        wq.minY = int16_t(max(0, fastFloor(flMax(-10.f, qMinY)) - 1));
        wq.maxY = int16_t(min(465, fastCeil(flMin(470.f, qMaxY)) + 1));
        wq.depthY = 0.5f * (qy[2] + qy[3]);
        wq.baseX0 = qx[3];
        wq.baseY0 = qy[3];
        wq.baseSlope = (flAbs(qx[2] - qx[3]) > 1e-3f) ? ((qy[2] - qy[3]) / (qx[2] - qx[3])) : 0.f;
        wq.liftY = liftY;
        ws->wallQuads[ws->wallQuadN++] = wq;
        pp.wallN++;
      }
      // Sort walls of concave/L-shaped buildings back-to-front (ascending base midpoint Y) so inner walls never draw over front walls!
      if (pp.wallN > 1) {
        WallQuad *wArr = ws->wallQuads + pp.wallOff;
        for (int wi = 1; wi < pp.wallN; wi++) {
          const WallQuad keyW = wArr[wi];
          int wj = wi - 1;
          while (wj >= 0 && wArr[wj].depthY > keyW.depthY) {
            wArr[wj + 1] = wArr[wj];
            wj--;
          }
          wArr[wj + 1] = keyW;
        }
      }
    }

    const int idx = ws->polyN++;
    ws->polys[idx] = pp;
    if (isBldg) {
      ws->bldgOrder[ws->bldgN++] = uint16_t(idx);
    } else if (isWater) {
      binAdd<20>(ws->waterPolyBin, ws->waterPolyBinN, pp.minY, pp.maxY, uint16_t(idx));
      if (worldArea2 > 26000.f) for (int k = 0; k < cn && ws->waterEdgeN < MaxWaterEdges; k++) {
        const ScreenPt &a = tmpVerts[k], &b = tmpVerts[(k + 1) % cn];
        if (a.clipped && b.clipped) continue; // Eliminates artificial straight cyan line across lake!
        const float dx = b.x - a.x, dy = b.y - a.y, l2 = dx * dx + dy * dy;
        if (l2 < 4.f) continue;
        if ((a.x < -4.f && b.x < -4.f) || (a.x > 470.f && b.x > 470.f)) continue;
        const float waterTopY = v.tilted ? 20.f : -8.f;
        if ((a.y < waterTopY && b.y < waterTopY) || (a.y > 470.f && b.y > 470.f)) continue;
        const int16_t wMinY = int16_t(max(0, fastFloor(flMax(-10.f, flMin(a.y, b.y) - 3.6f))));
        const int16_t wMaxY = int16_t(min(465, fastCeil(flMin(470.f, flMax(a.y, b.y) + 3.6f))));
        const int wIdx = ws->waterEdgeN++;
        buildProjSeg(ws->waterEdges[wIdx], a.x, a.y, b.x, b.y, 2.1f, 3.0f, wMinY, wMaxY, 0, 0);
        binAdd<64>(ws->waterEdgeBin, ws->waterEdgeBinN, wMinY, wMaxY, uint16_t(wIdx));
      }
    } else {
      binAdd<32>(ws->landBin, ws->landBinN, pp.minY, pp.maxY, uint16_t(idx));
    }
  }

  // Painter's sort by unclipped camera-space depth DESCENDING (farthest first, closest last -> zero foreground z-fighting!)
  for (int i = 1; i < ws->bldgN; i++) {
    const uint16_t key = ws->bldgOrder[i];
    const float kd = ws->polys[key].sortDepth;
    int j = i - 1;
    while (j >= 0 && ws->polys[ws->bldgOrder[j]].sortDepth < kd) {
      ws->bldgOrder[j + 1] = ws->bldgOrder[j];
      j--;
    }
    ws->bldgOrder[j + 1] = key;
  }
  for (int bi = 0; bi < ws->bldgN; bi++) {
    const uint16_t idx = ws->bldgOrder[bi];
    const auto &pp = ws->polys[idx];
    binAdd<280>(ws->bldgBin, ws->bldgBinN, pp.minY, pp.maxY, idx);
  }
}

template <typename RoadT, typename PtT>
static void __attribute__((optimize("O3"))) ingestRoads(
    const RoadT *roads, int roadCount, const PtT *verts,
    float originX, float originY, const IcePerspective::View &v) {
  for (int i = 0; i < roadCount && ws->segN < MaxSegs; i++) {
    const auto &rd = roads[i];
    for (int k = 0; k < rd.n - 1 && ws->segN < MaxSegs; k++) {
      const auto &pa = verts[rd.off + k];
      const auto &pb = verts[rd.off + k + 1];
      const float wax = originX + pa.x * 0.5f, way = originY + pa.y * 0.5f;
      const float wbx = originX + pb.x * 0.5f, wby = originY + pb.y * 0.5f;
      // Subdivide only very long major highway segments (>140m, max 3 subs) -> seamless taper with 45% fewer segs!
      int subs = 1;
      if (v.tilted && rd.rank >= 2) {
        const float wLen = flAbs(wbx - wax) + flAbs(wby - way);
        if (wLen > 140.f) subs = min(3, int(wLen * (1.f / 120.f)) + 1);
      }
      const float invSubs = 1.f / float(subs);
      for (int si = 0; si < subs && ws->segN < MaxSegs; si++) {
        const float t0 = float(si) * invSubs, t1 = float(si + 1) * invSubs;
        float x0, y0, x1, y1, den;
        if (!projectSegment(wax + (wbx - wax) * t0, way + (wby - way) * t0,
                            wax + (wbx - wax) * t1, way + (wby - way) * t1, v, x0, y0, x1, y1, den)) continue;
        const float baseW = (rd.rank == 3) ? 2.80f : (rd.rank == 2 ? 2.10f : 1.35f);
        const float scaleF = flMax(0.48f, flMin(1.26f, 1.f / den));
        const float hw = flMax((rd.rank == 1) ? 0.90f : 0.70f, baseW * scaleF);
        // Smooth unified casing width across bridge/non-bridge joints (zero thickness jump!)
        const float cw = (rd.rank >= 2 || rd.bridge) ? (hw + 1.22f * flMax(0.65f, scaleF)) : 0.f;
        const float pad = flMax(hw, cw) + 1.2f;
        const float minX = flMin(x0, x1) - pad, maxX = flMax(x0, x1) + pad;
        const float minY = flMin(y0, y1) - pad, maxY = flMax(y0, y1) + pad;
        const float roadTopY = v.tilted ? 28.f : -8.f;
        if (maxX < 0.f || minX > 466.f || maxY < roadTopY || minY > 466.f) continue;
        if (v.tilted && rd.rank == 1 && maxY < 130.f) continue;
        const float dx = x1 - x0, dy = y1 - y0;
        if (dx * dx + dy * dy < 0.8f) continue;
        const int16_t sMinY = int16_t(max(0, fastFloor(flMax(-10.f, minY))));
        const int16_t sMaxY = int16_t(min(465, fastCeil(flMin(470.f, maxY))));
        const int sIdx = ws->segN++;
        buildProjSeg(ws->segs[sIdx], x0, y0, x1, y1, hw, cw, sMinY, sMaxY, rd.rank, rd.bridge);
        if (rd.rank == 1) binAdd<112>(ws->localBin, ws->localBinN, sMinY, sMaxY, uint16_t(sIdx));
        else binAdd<112>(ws->majorBin, ws->majorBinN, sMinY, sMaxY, uint16_t(sIdx));

        if (!ws->autoShieldValid && rd.rank == 3) {
          const float mx = 0.5f * (x0 + x1), my = 0.5f * (y0 + y1);
          if (mx > 130.f && mx < 340.f && my > 175.f && my < 280.f) {
            ws->autoShield.x = mx; ws->autoShield.y = my;
            memcpy(ws->autoShield.code, "G42", 4);
            ws->autoShieldValid = true;
          }
        }
      }
    }
  }
}

static inline void ingestRouteSegmentOne(float ax, float ay, float bx, float by, const IcePerspective::View &v, bool passed, uint8_t trafStatus = 0) {
  float x0, y0, x1, y1, den;
  if (!projectSegment(ax, ay, bx, by, v, x0, y0, x1, y1, den)) return;
  const float scaleF = flMax(0.60f, flMin(1.26f, 1.f / den));
  const float hw = passed ? flMax(2.35f, 3.3f * scaleF) : flMax(3.1f, 4.4f * scaleF);
  const float cw = passed ? (hw + flMax(1.35f, 1.60f * scaleF)) : (hw + flMax(1.65f, 1.95f * scaleF));
  const float pad = flMax(hw, cw) + 1.5f;
  if (flMax(x0, x1) + pad < 0.f || flMin(x0, x1) - pad > 466.f) return;
  const int routeTopY = (ws->styleId == 17) ? 128 : 0;
  const int routeBotY = 465;
  const int16_t rMinY = int16_t(max(routeTopY, fastFloor(flMax(0.f, flMin(y0, y1) - pad))));
  const int16_t rMaxY = int16_t(min(routeBotY, fastCeil(flMin(470.f, flMax(y0, y1) + pad))));
  const float dx = x1 - x0, dy = y1 - y0;
  if (rMinY > rMaxY || dx * dx + dy * dy < 0.5f) return;
  if (passed) {
    if (ws->passedSegN >= 64) return;
    const int idx = ws->passedSegN++;
    buildProjSeg(ws->passedSegs[idx], x0, y0, x1, y1, hw, cw, rMinY, rMaxY, 4, 0);
    binAdd<32>(ws->passedBin, ws->passedBinN, rMinY, rMaxY, uint16_t(idx));
  } else {
    if (ws->routeSegN >= MaxRouteSegs) return;
    const int idx = ws->routeSegN++;
    buildProjSeg(ws->routeSegs[idx], x0, y0, x1, y1, hw, cw, rMinY, rMaxY, 4, trafStatus);
    binAdd<48>(ws->routeBin, ws->routeBinN, rMinY, rMaxY, uint16_t(idx));
  }
}

static inline void ingestRouteSegment(float ax, float ay, float bx, float by, const IcePerspective::View &v, bool passed, uint8_t trafStatus = 0) {
  const float wdx = bx - ax, wdy = by - ay;
  const float wLen2 = wdx * wdx + wdy * wdy;
  if (wLen2 > 5000.f * 5000.f) return;
  int subs = 1;
  if (v.tilted && wLen2 > 120.f * 120.f) {
    subs = min(6, int(sqrtf(wLen2) * (1.f / 110.f)) + 1);
  }
  if (subs == 1) {
    ingestRouteSegmentOne(ax, ay, bx, by, v, passed, trafStatus);
    return;
  }
  const float invS = 1.f / float(subs);
  for (int i = 0; i < subs; i++) {
    const float t0 = float(i) * invS, t1 = float(i + 1) * invS;
    ingestRouteSegmentOne(ax + wdx * t0, ay + wdy * t0, ax + wdx * t1, ay + wdy * t1, v, passed, trafStatus);
  }
}

static void __attribute__((noinline, optimize("O3"))) fillShadowBand(
    uint16_t *band, int yBase, int nRows, const int *lefts, const int *rights,
    const PolyEdge *psramEdges, int edgeN, int shMinY, int shMaxY,
    float offX, float offY, uint16_t halfShadow) {
  int r0 = shMinY - yBase; if (r0 < 0) r0 = 0;
  int r1 = shMaxY - yBase; if (r1 >= nRows) r1 = nRows - 1;
  if (r0 > r1) return;

  const float qMin = yBase + r0 + 0.5f - offY, qMax = yBase + r1 + 0.5f - offY;
  PolyEdge locE[56];
  int activeN = 0;
  for (int i = 0; i < edgeN && activeN < 56; i++) {
    const PolyEdge e = psramEdges[i];
    if (e.y1 <= qMin || e.y0 > qMax) continue;
    locE[activeN++] = e;
  }
  if (activeN < 2) return;

  for (int r = r0; r <= r1; r++) {
    const int left = lefts[r], right = rights[r];
    if (left > right) continue;
    const float qy = yBase + r + 0.5f - offY;
    float xs[56];
    int xn = 0;
    for (int i = 0; i < activeN && xn < 56; i++) {
      const auto &e = locE[i];
      if (qy >= e.y0 && qy < e.y1) {
        const float xRaw = e.x0 + offX + (qy - e.y0) * e.invDy;
        xs[xn++] = flMax(e.xMin + offX, flMin(e.xMax + offX, xRaw));
      }
    }
    if (xn < 2) continue;
    if (xn == 2) {
      if (xs[0] > xs[1]) { float t = xs[0]; xs[0] = xs[1]; xs[1] = t; }
    } else {
      for (int i = 1; i < xn; i++) {
        const float kx = xs[i]; int k = i - 1;
        while (k >= 0 && xs[k] > kx) { xs[k + 1] = xs[k]; k--; }
        xs[k + 1] = kx;
      }
    }
    uint16_t *line = band + r * 466;
    const float fLeft = float(left - 2), fRight = float(right + 2);
    for (int i = 0; i + 1 < xn; i += 2) {
      const float fx0 = xs[i], fx1 = xs[i + 1];
      if (fx1 <= left || fx0 >= right) continue;
      const float cx0 = flMax(fLeft, flMin(fRight, fx0));
      const float cx1 = flMax(fLeft, flMin(fRight, fx1));
      const int ixL = fastFloor(cx0);
      const int ixR = fastFloor(cx1);
      const int ix0 = max(left, ixL + 1);
      const int ix1 = min(right, ixR - 1);
      if (ix0 <= ix1) shadowSpan16(line, ix0, ix1, halfShadow);
      auto softShadowPx = [&](int px, float cov) {
        if (px < left || px > right || cov <= 0.12f) return;
        const uint16_t bg = line[px];
        const uint16_t h = uint16_t((bg & 0xF7DEu) >> 1);
        const uint16_t q = uint16_t((h & 0xF7DEu) >> 1);
        const uint16_t fullSh = uint16_t(h + q + halfShadow);
        const uint32_t a5 = uint32_t(flMin(32.f, cov * 32.f));
        line[px] = blend5(bg, fullSh, a5);
      };
      if (ixL == ixR) {
        softShadowPx(ixL, cx1 - cx0);
      } else {
        softShadowPx(ixL, float(ixL + 1) - cx0);
        softShadowPx(ixR, cx1 - float(ixR));
      }
    }
  }
}

static void __attribute__((noinline, optimize("O3"))) fillWallBandFast(
    uint16_t *band, int yBase, int nRows, const int *lefts, const int *rights,
    const PolyEdge *psramEdges, const WallQuad &wq,
    uint16_t col, bool groundAO = false, uint16_t lowCol = 0, uint16_t baseCol = 0) {
  int r0 = wq.minY - yBase; if (r0 < 0) r0 = 0;
  int r1 = wq.maxY - yBase; if (r1 >= nRows) r1 = nRows - 1;
  if (r0 > r1) return;
  const float fyMin = yBase + r0 + 0.5f, fyMax = yBase + r1 + 0.5f;
  PolyEdge locE[8];
  int activeN = 0;
  for (int i = 0; i < wq.edgeN && activeN < 8; i++) {
    const PolyEdge e = psramEdges[i];
    if (e.y1 <= fyMin || e.y0 > fyMax) continue;
    locE[activeN++] = e;
  }
  if (activeN < 2) return;
  const float aoBand = flMax(3.5f, flMin(14.f, wq.liftY * 0.28f));
  const float seamBand = flMax(1.6f, flMin(2.8f, wq.liftY * 0.06f));
  const bool slantedBase = groundAO && (flAbs(wq.baseSlope) > 0.03f);
  const float invSlope = slantedBase ? (1.f / wq.baseSlope) : 0.f;
  for (int r = r0; r <= r1; r++) {
    const int left = lefts[r], right = rights[r];
    if (left > right) continue;
    const float fy = yBase + r + 0.5f;
    float x0 = 1e9f, x1 = -1e9f;
    float h0 = 0.72f, s0 = 22.2f, h1 = 0.72f, s1 = 22.2f;
    int xn = 0;
    for (int i = 0; i < activeN; i++) {
      const auto &e = locE[i];
      if (fy >= e.y0 && fy < e.y1) {
        const float x = flMax(e.xMin, flMin(e.xMax, e.x0 + (fy - e.y0) * e.invDy));
        if (x < x0) { x0 = x; h0 = e.halfAA; s0 = e.stepAA; }
        if (x > x1) { x1 = x; h1 = e.halfAA; s1 = e.stepAA; }
        xn++;
      }
    }
    if (xn < 2 || x1 <= left || x0 >= right) continue;
    const float fLeft = float(left - 2), fRight = float(right + 2);
    uint16_t *line = band + r * 466;
    auto wallColAt = [&](float px) -> uint16_t {
      if (!groundAO) return col;
      const float dGround = slantedBase ? (wq.baseY0 + (px - wq.baseX0) * wq.baseSlope - fy) : (wq.baseY0 - fy);
      return (dGround <= seamBand) ? baseCol : ((dGround <= aoBand) ? lowCol : col);
    };
    const float coreL = x0 + h0, coreR = x1 - h1;
    if (coreL >= coreR) {
      const float xA = x0 - h0, xB = x1 + h1;
      const int ixA = max(left, fastFloor(flMax(fLeft, xA)));
      const int ixB = min(right, fastCeil(flMin(fRight, xB)));
      float aL = (ixA + 0.5f - xA) * s0;
      float aR = (xB - (ixA + 0.5f)) * s1;
      for (int x = ixA; x <= ixB; x++, aL += s0, aR -= s1) {
        const float cL = flMax(0.f, flMin(32.f, aL));
        const float cR = flMax(0.f, flMin(32.f, aR));
        const float cov = cL + cR - 32.f;
        if (cov > 0.5f) {
          const uint16_t wc = wallColAt(x + 0.5f);
          line[x] = (cov >= 31.5f) ? wc : blend5(line[x], wc, uint32_t(cov));
        }
      }
      continue;
    }
    const int ixLA = max(left, fastFloor(flMax(fLeft, x0 - h0)));
    const int ixLB = min(right, fastFloor(flMin(fRight, coreL)));
    const int ixRA = max(left, fastCeil(flMax(fLeft, coreR)));
    const int ixRB = min(right, fastCeil(flMin(fRight, x1 + h1)));
    if (ixLA <= ixLB) {
      float a = (ixLA + 0.5f - (x0 - h0)) * s0;
      for (int x = ixLA; x <= ixLB; x++, a += s0) {
        if (a > 0.5f) {
          const uint16_t wc = wallColAt(x + 0.5f);
          line[x] = (a >= 31.5f) ? wc : blend5(line[x], wc, uint32_t(a));
        }
      }
    }
    const int ix0 = max(left, ixLB + 1);
    const int ix1 = min(right, ixRA - 1);
    if (ix0 <= ix1) {
      if (!groundAO) {
        fillSpan16(line, ix0, ix1, col);
      } else if (!slantedBase) {
        const float dGround = wq.baseY0 - fy;
        const uint16_t rc = (dGround <= seamBand) ? baseCol : ((dGround <= aoBand) ? lowCol : col);
        fillSpan16(line, ix0, ix1, rc);
      } else {
        // Exact ground-edge distance along slanted street-facing walls
        const float xMinC = float(ix0 - 1), xMaxC = float(ix1);
        const float xSeam = flMax(xMinC, flMin(xMaxC, wq.baseX0 + (fy + seamBand - wq.baseY0) * invSlope));
        const float xAo   = flMax(xMinC, flMin(xMaxC, wq.baseX0 + (fy + aoBand   - wq.baseY0) * invSlope));
        const int iSeam = min(ix1, max(ix0 - 1, fastFloor(xSeam)));
        const int iAo   = min(ix1, max(ix0 - 1, fastFloor(xAo)));
        if (wq.baseSlope > 0.f) {
          if (ix0 <= iSeam) fillSpan16(line, ix0, iSeam, baseCol);
          const int l0 = max(ix0, iSeam + 1);
          if (l0 <= iAo) fillSpan16(line, l0, iAo, lowCol);
          const int c0 = max(ix0, iAo + 1);
          if (c0 <= ix1) fillSpan16(line, c0, ix1, col);
        } else {
          if (ix0 <= iAo) fillSpan16(line, ix0, iAo, col);
          const int l0 = max(ix0, iAo + 1);
          if (l0 <= iSeam) fillSpan16(line, l0, iSeam, lowCol);
          const int b0 = max(ix0, iSeam + 1);
          if (b0 <= ix1) fillSpan16(line, b0, ix1, baseCol);
        }
      }
    }
    if (ixRA <= ixRB) {
      float a = ((x1 + h1) - (ixRA + 0.5f)) * s1;
      for (int x = ixRA; x <= ixRB; x++, a -= s1) {
        if (a > 0.5f) {
          const uint16_t wc = wallColAt(x + 0.5f);
          line[x] = (a >= 31.5f) ? wc : blend5(line[x], wc, uint32_t(a));
        }
      }
    }
  }
}

static void __attribute__((noinline, optimize("O3"))) fillPolyBand(
    uint16_t *band, int yBase, int nRows, const int *lefts, const int *rights,
    const PolyEdge *psramEdges, int edgeN, int polyMinY, int polyMaxY,
    uint16_t col, bool drawEdgeRim = false, uint16_t rimCol = 0) {
  int r0 = polyMinY - yBase; if (r0 < 0) r0 = 0;
  int r1 = polyMaxY - yBase; if (r1 >= nRows) r1 = nRows - 1;
  if (r0 > r1) return;

  const float fyMin = yBase + r0 + 0.5f, fyMax = yBase + r1 + 0.5f;
  PolyEdge locE[56];
  int activeN = 0;
  for (int i = 0; i < edgeN && activeN < 56; i++) {
    const PolyEdge e = psramEdges[i];
    if (e.y1 <= fyMin || e.y0 > fyMax) continue;
    locE[activeN++] = e;
  }
  if (activeN < 2) return;

  for (int r = r0; r <= r1; r++) {
    const int left = lefts[r], right = rights[r];
    if (left > right) continue;
    const float fy = yBase + r + 0.5f;
    float xs[56], hAA[56], sAA[56];
    int xn = 0;
    for (int i = 0; i < activeN && xn < 56; i++) {
      const auto &e = locE[i];
      if (fy >= e.y0 && fy < e.y1) {
        xs[xn] = flMax(e.xMin, flMin(e.xMax, e.x0 + (fy - e.y0) * e.invDy));
        hAA[xn] = e.halfAA;
        sAA[xn] = e.stepAA;
        xn++;
      }
    }
    if (xn < 2) continue;
    if (xn == 2) {
      if (xs[0] > xs[1]) {
        float t = xs[0]; xs[0] = xs[1]; xs[1] = t;
        t = hAA[0]; hAA[0] = hAA[1]; hAA[1] = t;
        t = sAA[0]; sAA[0] = sAA[1]; sAA[1] = t;
      }
    } else {
      for (int i = 1; i < xn; i++) {
        const float kx = xs[i], kh = hAA[i], ks = sAA[i];
        int k = i - 1;
        while (k >= 0 && xs[k] > kx) {
          xs[k + 1] = xs[k]; hAA[k + 1] = hAA[k]; sAA[k + 1] = sAA[k]; k--;
        }
        xs[k + 1] = kx; hAA[k + 1] = kh; sAA[k + 1] = ks;
      }
    }
    uint16_t *line = band + r * 466;
    const float fLeft = float(left - 2), fRight = float(right + 2);
    for (int i = 0; i + 1 < xn; i += 2) {
      const float fx0 = xs[i], fx1 = xs[i + 1];
      if (fx1 <= left || fx0 >= right) continue;
      const float h0 = hAA[i], h1 = hAA[i + 1];
      const float coreL = fx0 + h0, coreR = fx1 - h1;
      if (coreL >= coreR) {
        const float xA = fx0 - h0, xB = fx1 + h1;
        const int ixA = max(left, fastFloor(flMax(fLeft, xA)));
        const int ixB = min(right, fastCeil(flMin(fRight, xB)));
        const float stL = sAA[i], stR = sAA[i + 1];
        float aL = (ixA + 0.5f - xA) * stL;
        float aR = (xB - (ixA + 0.5f)) * stR;
        for (int x = ixA; x <= ixB; x++, aL += stL, aR -= stR) {
          const float cL = flMax(0.f, flMin(32.f, aL));
          const float cR = flMax(0.f, flMin(32.f, aR));
          const float cov = cL + cR - 32.f;
          if (cov > 0.5f) line[x] = blend5(line[x], col, uint32_t(flMin(32.f, cov)));
        }
        continue;
      }
      const int ixLA = max(left, fastFloor(flMax(fLeft, fx0 - h0)));
      const int ixLB = min(right, fastFloor(flMin(fRight, coreL)));
      const int ixRA = max(left, fastCeil(flMax(fLeft, coreR)));
      const int ixRB = min(right, fastCeil(flMin(fRight, fx1 + h1)));
      if (ixLA <= ixLB) {
        const float step = sAA[i];
        float a = (ixLA + 0.5f - (fx0 - h0)) * step;
        for (int x = ixLA; x <= ixLB; x++, a += step) {
          if (a > 0.5f) line[x] = blend5(line[x], col, uint32_t(flMin(32.f, a)));
        }
      }
      const int ix0 = max(left, ixLB + 1);
      const int ix1 = min(right, ixRA - 1);
      if (ix0 <= ix1) {
        if (drawEdgeRim && !ws->tilted && ((yBase + r) <= polyMinY + 1 || (yBase + r) >= polyMaxY - 1)) {
          fillSpan16(line, ix0, ix1, blend5(col, rimCol, 22));
        } else {
          fillSpan16(line, ix0, ix1, col);
          if (drawEdgeRim && !ws->tilted && ix1 - ix0 >= 2) {
            line[ix0] = blend5(line[ix0], rimCol, 22);
            line[ix1] = blend5(line[ix1], rimCol, 22);
          }
        }
      }
      if (ixRA <= ixRB) {
        const float step = sAA[i + 1];
        float a = ((fx1 + h1) - (ixRA + 0.5f)) * step;
        for (int x = ixRA; x <= ixRB; x++, a -= step) {
          if (a > 0.5f) line[x] = blend5(line[x], col, uint32_t(flMin(32.f, a)));
        }
      }
    }
  }
}

static inline bool capsuleSpanFast(float fy, const ProjSeg &s, float R, float invR2x32, float &xL, float &xR) {
  if (fy < s.ay - R || fy > s.by + R) return false;
  float lo = 1e9f, hi = -1e9f;
  if (s.uy < 1e-3f) {
    if (flAbs(fy - s.ay) <= R) {
      lo = flMin(s.ax, s.bx);
      hi = flMax(s.ax, s.bx);
    }
  } else {
    const float xc = s.ax + (fy - s.ay) * s.invDy;
    const float hs = R * s.secY;
    float bL = xc - hs, bR = xc + hs;
    if (s.ux > 1e-3f) {
      const float t0 = s.ax - (fy - s.ay) * s.invUx;
      const float t1 = s.bx - (fy - s.by) * s.invUx;
      if (t0 > bL) bL = t0;
      if (t1 < bR) bR = t1;
    } else if (s.ux < -1e-3f) {
      const float t0 = s.ax - (fy - s.ay) * s.invUx;
      const float t1 = s.bx - (fy - s.by) * s.invUx;
      if (t1 > bL) bL = t1;
      if (t0 < bR) bR = t0;
    } else {
      if (fy < s.ay || fy > s.by) { bL = 1e9f; bR = -1e9f; }
    }
    if (bL <= bR) { lo = bL; hi = bR; }
  }
  const float dyA = fy - s.ay;
  const int idxA = int(dyA * dyA * invR2x32);
  if (idxA < 32) {
    const float dxA = R * CapLut[idxA];
    if (s.ax - dxA < lo) lo = s.ax - dxA;
    if (s.ax + dxA > hi) hi = s.ax + dxA;
  }
  const float dyB = fy - s.by;
  const int idxB = int(dyB * dyB * invR2x32);
  if (idxB < 32) {
    const float dxB = R * CapLut[idxB];
    if (s.bx - dxB < lo) lo = s.bx - dxB;
    if (s.bx + dxB > hi) hi = s.bx + dxB;
  }
  if (lo > hi) return false;
  xL = lo; xR = hi;
  return true;
}

static void __attribute__((noinline, optimize("O3"))) drawSegBand(
    uint16_t *band, int yBase, int nRows, const int *lefts, const int *rights,
    const ProjSeg &psramSeg, float hw, float invR2x32, uint16_t col, uint32_t maxAlpha5 = 32u) {
  const ProjSeg s = psramSeg;
  int r0 = s.minY - yBase; if (r0 < 0) r0 = 0;
  int r1 = s.maxY - yBase; if (r1 >= nRows) r1 = nRows - 1;
  if (r0 > r1) return;
  const float rOut = hw + 0.65f;
  const float rIn = hw - 0.55f;
  const float alphaScale = float(maxAlpha5) * (1.f / 32.f);
  // Precompute exact capsule constants ONCE outside the scanline loop (ZERO float division per pixel -> 3x faster!)
  const float segDx = s.bx - s.ax, segDy = s.by - s.ay;
  const float segLen = segDx * s.ux + segDy * s.uy;
  const float rOut2 = rOut * rOut;
  const float rInPos = flMax(0.f, rIn);
  const float rIn2 = rInPos * rInPos;
  const float radGain = (32.f * alphaScale) / (flMax(0.25f, rOut - rInPos) * (rOut + rInPos));
  const bool exactCaps = (s.rank >= 2); // Exact pure end-caps for golden route & major highways; fast shaft for thin local streets!

  for (int r = r0; r <= r1; r++) {
    const int left = lefts[r], right = rights[r];
    if (left > right) continue;
    const float fy = yBase + r + 0.5f;
    float oL, oR;
    if (!capsuleSpanFast(fy, s, rOut, invR2x32, oL, oR)) continue;
    if (oR < left || oL > right) continue;
    const float fLeft = float(left - 2), fRight = float(right + 2);
    const int ixO0 = max(left, fastFloor(flMax(fLeft, oL)));
    const int ixO1 = min(right, fastCeil(flMin(fRight, oR)));
    if (ixO0 > ixO1) continue;
    uint16_t *line = band + r * 466;

    const float cL = oL + s.aaSpan;
    const float cR = oR - s.aaSpan;
    const bool inShaft = exactCaps ? (fy >= s.ay + rOut && fy <= s.by - rOut) : (fy >= s.ay - rIn && fy <= s.by + rIn);
    if (rIn > 0.f && cL <= cR && inShaft) {
      const int ixC0 = max(ixO0, min(ixO1 + 1, fastCeil(flMax(fLeft, flMin(fRight, cL)))));
      const int ixC1 = min(ixO1, max(ixO0 - 1, fastFloor(flMax(fLeft, flMin(fRight, cR)))));
      const float stepS = s.stepA * alphaScale;
      if (ixO0 < ixC0) {
        float a = (ixO0 + 0.5f - oL) * stepS;
        for (int x = ixO0; x < ixC0; x++, a += stepS) {
          if (a > 0.5f) line[x] = blend5(line[x], col, uint32_t(flMin(float(maxAlpha5), a)));
        }
      }
      if (ixC0 <= ixC1) {
        if (maxAlpha5 >= 32u) fillSpan16(line, ixC0, ixC1, col);
        else for (int x = ixC0; x <= ixC1; x++) line[x] = blend5(line[x], col, maxAlpha5);
      }
      if (ixC1 < ixO1) {
        float a = (oR - (ixC1 + 1.5f)) * stepS;
        for (int x = ixC1 + 1; x <= ixO1; x++, a -= stepS) {
          if (a > 0.5f) line[x] = blend5(line[x], col, uint32_t(flMin(float(maxAlpha5), a)));
        }
      }
      continue;
    }

    // Zero-division exact Euclidean point-to-segment capsule distance (pure 32/32 gold core, zero black dots!)
    const float dyA = fy - s.ay;
    for (int x = ixO0; x <= ixO1; x++) {
      const float dxA = (x + 0.5f) - s.ax;
      float proj = dxA * s.ux + dyA * s.uy;
      if (proj < 0.f) proj = 0.f;
      else if (proj > segLen) proj = segLen;
      const float rx = dxA - proj * s.ux;
      const float ry = dyA - proj * s.uy;
      const float d2 = rx * rx + ry * ry;
      if (d2 >= rOut2) continue;
      if (d2 <= rIn2) {
        line[x] = (maxAlpha5 >= 32u) ? col : blend5(line[x], col, maxAlpha5);
      } else {
        const float a = (rOut2 - d2) * radGain;
        if (a > 0.5f) line[x] = blend5(line[x], col, uint32_t(flMin(float(maxAlpha5), a)));
      }
    }
  }
}

static void __attribute__((optimize("O3"))) rows(int begin, int end, int step) {
  (void)step;
  const Workspace &w = *ws;
  const Palette &pal = w.pal;
#ifdef ARDUINO
  const int cid = (xPortGetCoreID() & 1);
#else
  const int cid = 0;
#endif
  uint16_t *band = w.bandBuf[cid];

  for (int yBase = begin, nRows = 0; yBase < end; yBase += nRows) {
    const int binEnd = ((yBase >> BandShift) + 1) << BandShift;
    nRows = min(MiniRows, min(end, binEnd) - yBase);
    if (nRows <= 0) break;

    int lefts[MiniRows], rights[MiniRows], vA8s[MiniRows];
    int activeRows = 0;
    for (int r = 0; r < nRows; r++) {
      const int y = yBase + r;
      const int vA8 = w.vigLut8[y];
      vA8s[r] = vA8;
      if (vA8 >= 254) {
        IcePerspective::backgroundSpan(w.fb + y * 466, 0, 466, pal.hud);
        lefts[r] = 1; rights[r] = 0;
      } else {
        lefts[r] = IcePerspective::discLeft[y];
        rights[r] = IcePerspective::discRight[y];
        activeRows++;
      }
    }
    if (activeRows == 0) continue;

    // 1. Bright sunlit coastal land (or sky gradient above horizon for first-person dashcam 3D!) in internal SRAM
    for (int r = 0; r < nRows; r++) {
      if (lefts[r] > rights[r]) continue;
      uint16_t rowBg = pal.land;
      if (w.styleId == 17) {
        const int y = yBase + r;
        if (y < 128) {
          const uint32_t t5 = uint32_t(min(32, (y * 32) / 128));
          const uint16_t skyTop = w.night ? Classic::color(0x060d1e) : Classic::color(0x429ce8);
          const uint16_t skyHor = w.night ? Classic::color(0x244b75) : Classic::color(0xdcf0fc);
          rowBg = blend5(skyTop, skyHor, t5);
        }
      }
      fillSpan16(band + r * 466, lefts[r], rights[r], rowBg);
    }

    const int b = yBase >> BandShift;

    // 2A. Land areas (urban lots -> parks -> forests)
    const int laN = w.landBinN[b];
    const uint16_t *laList = w.landBin[b];
    for (int i = 0; i < laN; i++) {
      const auto &pp = w.polys[laList[i]];
      if (pp.maxY < yBase || pp.minY >= yBase + nRows) continue;
      const uint16_t col = (pp.kind == 0) ? pal.lots : ((pp.kind == 1) ? pal.park : pal.forest);
      fillPolyBand(band, yBase, nRows, lefts, rights, w.polyEdges + pp.edgeOff, pp.edgeN, pp.minY, pp.maxY, col);
    }

    // 2B. ZERO-JAGGY 3-PASS COASTAL SHORELINE:
    // Pass 1: Delicate AA coastal sandbank (subtle alpha=14 prevents jagged double-ridge on narrow streams!)
    const int weN = w.waterEdgeBinN[b];
    const uint16_t *weList = w.waterEdgeBin[b];
    // Pure silky AA shoreline (no harsh sand ridge)
    // Pass 2: Universal subpixel-AA water & island polygons cleanly cover inner half
    const int wpN = w.waterPolyBinN[b];
    const uint16_t *wpList = w.waterPolyBin[b];
    for (int i = 0; i < wpN; i++) {
      const auto &pp = w.polys[wpList[i]];
      if (pp.maxY < yBase || pp.minY >= yBase + nRows) continue;
      const uint16_t col = (pp.kind == 3) ? pal.water : pal.park;
      fillPolyBand(band, yBase, nRows, lefts, rights, w.polyEdges + pp.edgeOff, pp.edgeN, pp.minY, pp.maxY, col);
    }
    // Pass 3: Whisper-soft translucent turquoise shallow coastal glow
    for (int i = 0; i < weN; i++) {
      const auto &we = w.waterEdges[weList[i]];
      if (we.maxY < yBase || we.minY >= yBase + nRows) continue;
      drawSegBand(band, yBase, nRows, lefts, rights, we, 2.1f, 5.2f, pal.shelf, 8u);
    }

    // 3. 4-Level Anti-Aliased Cased Roads
    const int lN = w.localBinN[b];
    const uint16_t *lList = w.localBin[b];
    for (int i = 0; i < lN; i++) {
      const auto &s = w.segs[lList[i]];
      if (s.maxY < yBase || s.minY >= yBase + nRows) continue;
      drawSegBand(band, yBase, nRows, lefts, rights, s, s.halfW, s.invROut2, pal.localRoad);
    }
    const int mN = w.majorBinN[b];
    const uint16_t *mList = w.majorBin[b];
    for (int i = 0; i < mN; i++) {
      const auto &s = w.segs[mList[i]];
      if (s.maxY < yBase || s.minY >= yBase + nRows) continue;
      drawSegBand(band, yBase, nRows, lefts, rights, s, s.casingW, s.invRCas2, s.bridge ? pal.bridgeCasing : pal.casing);
    }
    for (int i = 0; i < mN; i++) {
      const auto &s = w.segs[mList[i]];
      if (s.maxY < yBase || s.minY >= yBase + nRows) continue;
      drawSegBand(band, yBase, nRows, lefts, rights, s, s.halfW, s.invROut2, s.rank == 3 ? pal.trunk : pal.arterial);
    }

    auto drawRouteLayers = [&]() {
      const int pN = w.passedBinN[b];
      const uint16_t *pList = w.passedBin[b];
      if (pN > 0) {
        for (int i = 0; i < pN; i++) {
          const auto &s = w.passedSegs[pList[i]];
          if (s.maxY < yBase || s.minY >= yBase + nRows) continue;
          drawSegBand(band, yBase, nRows, lefts, rights, s, s.casingW, s.invRCas2, pal.routePassedEdge);
        }
        for (int i = 0; i < pN; i++) {
          const auto &s = w.passedSegs[pList[i]];
          if (s.maxY < yBase || s.minY >= yBase + nRows) continue;
          drawSegBand(band, yBase, nRows, lefts, rights, s, s.halfW, s.invROut2, pal.routePassed);
        }
      }
      const int rN = w.routeBinN[b];
      const uint16_t *rList = w.routeBin[b];
      if (rN > 0) {
        uint16_t rEdgeC = pal.routeEdge, rFillC = pal.routeFill;
        if (w.tilted && w.styleId != 16 && yBase < 118) {
          const uint32_t f5 = uint32_t(min(18, (118 - yBase) * 18 / 58));
          rEdgeC = blend5(rEdgeC, pal.hud, f5);
          rFillC = blend5(rFillC, pal.hud, f5);
        }
        const uint16_t cSlowFill = Classic::color(0xFFAE19), cSlowEdge = Classic::color(0x6E4200);
        const uint16_t cJamFill  = Classic::color(0xEE2B2B), cJamEdge  = Classic::color(0x5A0A0A);
        const uint16_t cSevFill  = Classic::color(0x9C1028), cSevEdge  = Classic::color(0x460612);
        for (int i = 0; i < rN; i++) {
          const auto &s = w.routeSegs[rList[i]];
          if (s.maxY < yBase || s.minY >= yBase + nRows) continue;
          const uint16_t ec = (s.bridge >= 4) ? cSevEdge : ((s.bridge == 3) ? cJamEdge : ((s.bridge == 2) ? cSlowEdge : rEdgeC));
          drawSegBand(band, yBase, nRows, lefts, rights, s, s.casingW, s.invRCas2, ec);
        }
        for (int i = 0; i < rN; i++) {
          const auto &s = w.routeSegs[rList[i]];
          if (s.maxY < yBase || s.minY >= yBase + nRows) continue;
          const uint16_t fc = (s.bridge >= 4) ? cSevFill : ((s.bridge == 3) ? cJamFill : ((s.bridge == 2) ? cSlowFill : rFillC));
          drawSegBand(band, yBase, nRows, lefts, rights, s, s.halfW, s.invROut2, fc);
        }
      }
    };

    // 4. GTA 6 3D Architectural Buildings (Cast Ground Shadows -> Two-Tone Walls -> Sunlit Roofs)
    const int bN = w.bldgBinN[b];
    const uint16_t *bList = w.bldgBin[b];
    for (int i = 0; i < bN; i++) {
      const auto &pp = w.polys[bList[i]];
      if (pp.shMinY > pp.shMaxY || pp.shMaxY < yBase || pp.shMinY >= yBase + nRows) continue;
      fillShadowBand(band, yBase, nRows, lefts, rights, w.polyEdges + pp.edgeOff, pp.edgeN,
                     pp.shMinY, pp.shMaxY, pp.shOffX, pp.shOffY, pal.qShadow);
    }
    for (int i = 0; i < bN; i++) {
      const auto &pp = w.polys[bList[i]];
      if (pp.maxY < yBase || pp.minY >= yBase + nRows) continue;
      const bool useGroundAO = (w.styleId == 17 || w.styleId == 16);
      for (int wi = 0; wi < pp.wallN; wi++) {
        const auto &wq = w.wallQuads[pp.wallOff + wi];
        if (wq.maxY < yBase || wq.minY >= yBase + nRows) continue;
        const uint16_t wCol = blend5(pal.wallFront, pal.wallSide, wq.shade);
        const uint16_t lowCol = useGroundAO ? blend5(wCol, pal.hud, (w.styleId == 17) ? 3u : 2u) : wCol;
        const uint16_t baseCol = useGroundAO ? blend5(wCol, pal.hud, (w.styleId == 17) ? 6u : 4u) : wCol;
        fillWallBandFast(band, yBase, nRows, lefts, rights, w.wallEdges + wq.edgeOff, wq,
                         wCol, useGroundAO, lowCol, baseCol);
      }
      if (pp.roofMaxY >= yBase && pp.roofMinY < yBase + nRows) {
        const uint16_t roofC = pp.variant ? pal.roofAlt : pal.roof;
        fillPolyBand(band, yBase, nRows, lefts, rights, w.polyEdges + pp.edgeOff, pp.edgeN,
                     pp.roofMinY, pp.roofMaxY, roofC, true, pal.roofEdge);
      }
    }

    // 5. Silky Band-Free Bayer-Dithered Coastal Vignette (skip on sunlit GTA6/Dashcam 3D for bright sky + extra FPS!)
    if ((w.styleId != 16 && w.styleId != 17) || w.night) {
    const uint32_t hudSp1 = AtlasFine::spread565(pal.hud);
    for (int r = 0; r < nRows; r++) {
      if (lefts[r] > rights[r]) continue;
      const int vA8 = vA8s[r];
      if (vA8 <= 0) continue;
      const int y = yBase + r, l = lefts[r], rg = rights[r];
      uint16_t *line = band + r * 466;
      const uint8_t *brow = Bayer4[y & 3];
      for (int x = l; x <= rg; x++) {
        uint32_t a5 = uint32_t(vA8 + (brow[x & 3] >> 1)) >> 3;
        if (a5 > 32u) a5 = 32u;
        const uint32_t mix = ((AtlasFine::spread565(line[x]) * (32u - a5) + hudSp1 * a5) >> 5) & 0x07E0F81Fu;
        line[x] = uint16_t(mix | (mix >> 16));
      }
    }
    }

    // 6. Passed trail + LUMINOUS Navigation Route (always visible, never occluded by 3D buildings)
    drawRouteLayers();

    // 7. Single sequential burst write to PSRAM framebuffer!
    for (int r = 0; r < nRows; r++) {
      if (lefts[r] > rights[r]) continue;
      const int y = yBase + r, l = lefts[r], rg = rights[r];
      uint16_t *dst = w.fb + y * 466;
      IcePerspective::backgroundSpan(dst, 0, l, pal.hud);
      memcpy(dst + l, band + r * 466 + l, size_t(rg - l + 1) * sizeof(uint16_t));
      IcePerspective::backgroundSpan(dst, rg + 1, 466, pal.hud);
    }
  }
}

// Strict HUD & route-corridor safe-zone check so map labels never collide with Speed/Limit/Countdown/Compass!
static inline bool labelFitsSafeZone(int x0, int y0, int x1, int y1) {
  if (x0 < 120 || x1 > 336 || y0 < 204 || y1 > 310) return false;
  // Player chevron zone (cx=233, cy=305)
  if (x1 > 198 && x0 < 268 && y1 > 268) return false;
  return true;
}

bool projectActivePoint(float wx, float wy, float &sx, float &sy) {
  if (!ws || !ws->tilted) return false;
  return projectWorldPoint(wx, wy, ws->view, sx, sy);
}

// Project upcoming route traffic lights onto the 2.5D Coast perspective road (smooth SDF capsule, zero jaggies!)
static void drawRouteTrafficLights(int count, float routeProgress,
                                   const int32_t *lx, const int32_t *ly, const float *lu) {
  if (!ws || count <= 0 || !lx || !ly || !lu) return;
  int drawn = 0;
  float prevX[4], prevY[4];
  const bool gta3d = (ws->styleId == 16 || ws->styleId == 17);
  const float xMin = gta3d ? 72.f : 118.f, xMax = gta3d ? 394.f : 342.f;
  const float yMin = (ws->styleId == 17) ? 132.f : (gta3d ? 115.f : 194.f), yMax = (ws->styleId == 17) ? 318.f : (gta3d ? 330.f : 306.f);
  for (int i = 0; i < count && drawn < 4; i++) {
    if (routeProgress >= 0.f && lu[i] <= routeProgress + 0.02f) continue;
    float sx, sy;
    if (!projectWorldPoint(float(lx[i]), float(ly[i]), ws->view, sx, sy)) continue;
    const float cx = sx, cy = sy - 14.f;
    if (cx < xMin || cx > xMax || cy < yMin || cy > yMax) continue;
    bool crowded = false;
    for (int k = 0; k < drawn; k++) {
      if (fabsf(cx - prevX[k]) < 22.f && fabsf(cy - prevY[k]) < 32.f) { crowded = true; break; }
    }
    if (crowded) continue;
    IceMap::smoothCapsule(cx, cy + 1.5f, 15.f, 27.f, Classic::color(0x04090c), Classic::color(0x04090c), 110, 110);
    IceMap::smoothCapsule(cx, cy, 13.5f, 25.5f, Classic::color(0x111a20), Classic::color(0xc8dce0), 255, 240);
    Classic::disc(cx, cy - 6.2f, 2.3f, Classic::color(0xff524a));
    Classic::disc(cx, cy,        2.3f, Classic::color(0xffc947));
    Classic::disc(cx, cy + 6.2f, 2.3f, Classic::color(0x3de385));
    prevX[drawn] = cx; prevY[drawn] = cy;
    drawn++;
  }
}

// Cartographic 2-bit anti-aliased Chinese label blitter with delicate translucent halo & smooth fade!
static void blitChineseLabel2Bit(int cx, int cy, int w, int h, const uint8_t *bits,
                                 uint16_t inkCol, uint16_t haloCol, uint32_t alphaScale5) {
  if (alphaScale5 == 0) return;
  uint16_t *fb = ws->fb;
  const int x0 = cx - (w >> 1), y0 = cy - (h >> 1);
  // Integrated map-layer weights: solid ink ~84% max (never shouts over pure-white HUD!), soft halo ~44% max
  const uint32_t aInk3 = (31u * alphaScale5) >> 5;
  const uint32_t aInk2 = (22u * alphaScale5) >> 5;
  const uint32_t aHalo = (18u * alphaScale5) >> 5;
  int bitIdx = 0;
  for (int ry = 0; ry < h; ry++) {
    const int py = y0 + ry;
    if (py < 0 || py >= 466) { bitIdx += w; continue; }
    uint16_t *row = fb + py * 466;
    for (int rx = 0; rx < w; rx++, bitIdx++) {
      const uint8_t val = (bits[bitIdx >> 2] >> (6 - ((bitIdx & 3) << 1))) & 3u;
      if (val == 0) continue;
      const int px = x0 + rx;
      if (px < 0 || px >= 466) continue;
      if (val == 3) row[px] = blend5(row[px], inkCol, aInk3);
      else if (val == 2) row[px] = blend5(row[px], inkCol, aInk2);
      else if (aHalo > 0) row[px] = blend5(row[px], haloCol, aHalo);
    }
  }
}

// Draw always-horizontal Coast Atlas cartographic shields (max 2) + Chinese anchor labels (max 3)!
static void drawOverlayLabels(const CoastVectorTile::Tile *liveTile) {
  if (!ws) return;
  const Palette &p = ws->pal;
  struct Box { int x0, y0, x1, y1; };
  Box placed[8];
  int placedN = 0;
  auto overlaps = [&](int x0, int y0, int x1, int y1) {
    for (int i = 0; i < placedN; i++) {
      if (x0 < placed[i].x1 + 14 && x1 > placed[i].x0 - 14 &&
          y0 < placed[i].y1 + 12 && y1 > placed[i].y0 - 12) return true;
    }
    return false;
  };
  auto hitsRouteCenter = [&](int x0, int x1) {
    return (x1 > 204 && x0 < 262);
  };

  // 1. Highway Shields (up to 2, deduplicated by code)
  char drawnShields[2][9] = {{0}, {0}};
  int shieldsDrawn = 0;
  if (liveTile && liveTile->shieldCount > 0) {
    for (int i = 0; i < liveTile->shieldCount && shieldsDrawn < 2 && placedN < 8; i++) {
      const auto &sh = liveTile->shields[i];
      char code[9]; memcpy(code, sh.code, 8); code[8] = 0;
      if (shieldsDrawn > 0 && strcmp(drawnShields[0], code) == 0) continue;
      float sx, sy;
      if (!projectWorldPoint(liveTile->centerX + sh.x * 0.5f, liveTile->centerY + sh.y * 0.5f, ws->view, sx, sy)) continue;
      const int cx = int(lroundf(sx)), cy = int(lroundf(sy));
      const int bw = 40, bh = 18;
      const int x0 = cx - bw / 2, y0 = cy - bh / 2, x1 = cx + bw / 2, y1 = cy + bh / 2;
      if (!labelFitsSafeZone(x0, y0, x1, y1) || overlaps(x0, y0, x1, y1)) continue;
      IceMap::capsule(cx, cy, bw, bh, p.shieldFill, p.shieldEdge);
      Classic::centered(Classic::Tiny12, code, cx, cy + 5, p.shieldInk);
      memcpy(drawnShields[shieldsDrawn], code, 9);
      placed[placedN++] = {x0, y0, x1, y1};
      shieldsDrawn++;
    }
  } else if (ws->autoShieldValid) {
    const int cx = int(lroundf(ws->autoShield.x)), cy = int(lroundf(ws->autoShield.y));
    const int x0 = cx - 20, y0 = cy - 9, x1 = cx + 20, y1 = cy + 9;
    if (labelFitsSafeZone(x0, y0, x1, y1)) {
      IceMap::capsule(cx, cy, 40, 18, p.shieldFill, p.shieldEdge);
      Classic::centered(Classic::Tiny12, ws->autoShield.code, cx, cy + 5, p.shieldInk);
      placed[placedN++] = {x0, y0, x1, y1};
      shieldsDrawn++;
    }
  }

  // 2. Plan B: Major Water Labels ONLY (e.g. 玄武湖/长江), strictly locked to true geographic coordinates (ZERO teleporting!)
  if (liveTile && liveTile->labelCount > 0) {
    uint8_t order[CoastVectorTile::MaxLabels];
    int n = min<int>(liveTile->labelCount, CoastVectorTile::MaxLabels);
    for (int i = 0; i < n; i++) order[i] = uint8_t(i);
    for (int i = 1; i < n; i++) {
      const uint8_t k = order[i];
      const uint8_t pri = liveTile->labels[k].priority;
      int j = i - 1;
      while (j >= 0 && liveTile->labels[order[j]].priority < pri) { order[j + 1] = order[j]; j--; }
      order[j + 1] = k;
    }
    int labelsDrawn = 0;
    for (int i = 0; i < n && labelsDrawn < 2 && placedN < 8; i++) {
      const auto &lb = liveTile->labels[order[i]];
      if (lb.kind != 1) continue; // Plan B: keep ONLY major water labels (drop small POI/hospital/school clutter!)
      float sx, sy;
      if (!projectWorldPoint(liveTile->centerX + lb.x * 0.5f, liveTile->centerY + lb.y * 0.5f, ws->view, sx, sy)) continue;
      const int cx = int(lroundf(sx));
      const int cy = int(lroundf(sy));
      const int x0 = cx - (lb.w >> 1), y0 = cy - (lb.h >> 1), x1 = x0 + lb.w, y1 = y0 + lb.h;
      if (!labelFitsSafeZone(x0, y0, x1, y1) || overlaps(x0, y0, x1, y1)) continue;
      // Smooth fade when approaching central route corridor (NEVER jump/teleport across the road!)
      uint32_t fadeRoute = 32u;
      if (ws->routeSegN > 0) {
        const int distFromCenter = abs(cx - 233) - (lb.w >> 1);
        if (distFromCenter < 10) continue;
        if (distFromCenter < 34) fadeRoute = uint32_t((distFromCenter - 10) * 32 / 24);
      }
      uint32_t fadeTop = (y0 < 196) ? uint32_t(max(0, (y0 - 168) * 32 / 28)) : 32u;
      uint32_t fadeBot = (y1 > 260) ? uint32_t(max(0, (286 - y1) * 32 / 26)) : 32u;
      const uint32_t alpha5 = min(fadeRoute, min(fadeTop, fadeBot));
      if (alpha5 < 6u) continue;
      blitChineseLabel2Bit(cx, cy, lb.w, lb.h, liveTile->glyphs + lb.glyphOff, p.labelWater, p.labelHalo, alpha5);
      placed[placedN++] = {x0, y0, x1, y1};
      labelsDrawn++;
    }
  }
}

// Production Live Navigation Renderer (called directly for VTX1 styles!)
static void renderLiveTile(const CoastVectorTile::Tile &liveTile,
                           float cx, float cy, float cs, float sn,
                           bool tilted, bool night, float nearScale,
                           bool drawRoute, bool drawPassed,
                           int routeCount, float splitU,
                           const int32_t *rx, const int32_t *ry,
                           int styleId = 21, bool showPolys = true, bool showLabels = true, float playerYOverride = -1.f) {
  IcePerspective::prepareDisc();
  uint16_t *fb = gfx->getFramebuffer();
  if (!fb) return;
  if (!ensureWorkspace()) {
    gfx->fillScreen(makePaletteForStyle(styleId, night).hud);
    return;
  }

  IcePerspective::View v{};
  v.cx = cx; v.cy = cy; v.cs = cs; v.sn = sn;
  v.tilted = tilted;
  v.nearScale = nearScale;
  v.playerY = (playerYOverride > 0.f) ? playerYOverride : (tilted ? NavigationLayoutA::PlayerY : 262.f);
  v.mapTop = 0; v.mapBottom = 465;
  v.horizonY = (styleId == 17) ? 128.f : (tilted ? -30.f : 125.f);

  resetFrameState(v, night, fb, styleId);
  if (showPolys) {
    ingestPolys(liveTile.polys, liveTile.polyCount, liveTile.polyVerts,
                float(liveTile.centerX), float(liveTile.centerY), v);
  }
  ingestRoads(liveTile.roads, liveTile.roadCount, liveTile.roadVerts,
              float(liveTile.centerX), float(liveTile.centerY), v);

  // Ingest live AMap golden navigation route directly into rows() (rendered luminous AFTER vignette!)
  if (drawRoute && routeCount > 1 && rx && ry) {
    const int splitIdx = max(0, min(routeCount - 2, int(splitU)));
    const float splitFrac = flMax(0.f, flMin(1.f, splitU - float(splitIdx)));
    const float sx = rx[splitIdx] + (rx[splitIdx + 1] - rx[splitIdx]) * splitFrac;
    const float sy = ry[splitIdx] + (ry[splitIdx + 1] - ry[splitIdx]) * splitFrac;
    if (drawPassed && (splitIdx > 0 || splitFrac > 0.001f)) {
      const int startP = max(0, splitIdx - 48);
      for (int k = startP; k < splitIdx; k++) {
        ingestRouteSegment(float(rx[k]), float(ry[k]), float(rx[k + 1]), float(ry[k + 1]), v, true);
      }
      ingestRouteSegment(float(rx[splitIdx]), float(ry[splitIdx]), sx, sy, v, true);
    }
    auto trafAtDist = [](float m) -> uint8_t {
      if (trafN <= 0) return 0;
      uint8_t best = 0;
      for (int ti = 0; ti < trafN; ti++) {
        if (m >= float(trafA[ti]) && m <= float(trafB[ti])) {
          if (trafS[ti] > best) best = trafS[ti];
        }
      }
      return best;
    };
    const bool hasTraf = (trafN > 0 && routeCum != nullptr);
    const float splitM = hasTraf ? (routeCum[splitIdx] + (routeCum[splitIdx + 1] - routeCum[splitIdx]) * splitFrac) : 0.f;
    const uint8_t firstTraf = hasTraf ? trafAtDist(0.5f * (splitM + routeCum[splitIdx + 1])) : 0;
    ingestRouteSegment(sx, sy, float(rx[splitIdx + 1]), float(ry[splitIdx + 1]), v, false, firstTraf);
    float accDist = hypotf(float(rx[splitIdx + 1]) - sx, float(ry[splitIdx + 1]) - sy);
    int k = splitIdx + 1;
    while (k < routeCount - 1 && ws->routeSegN < MaxRouteSegs && accDist < 3300.f) {
      int step = hasTraf ? ((accDist < 1400.f) ? 1 : 2) : ((accDist < 900.f) ? 1 : ((accDist < 1700.f) ? 2 : 3));
      int nk = min(routeCount - 1, k + step);
      const float ax = float(rx[k]), ay = float(ry[k]);
      const float bx = float(rx[nk]), by = float(ry[nk]);
      const uint8_t segTraf = hasTraf ? trafAtDist(0.5f * (routeCum[k] + routeCum[nk])) : 0;
      ingestRouteSegment(ax, ay, bx, by, v, false, segTraf);
      accDist += hypotf(bx - ax, by - ay);
      k = nk;
    }
  }

  parallelRows(rows, 0, 466);
  if (showLabels) drawOverlayLabels(&liveTile);
}

// Built-in USB VECTOR_DEMO showcase (uses embedded Nanjing Xuanwu CoastVectorScene!)
static void renderFrame(float cx, float cy, float cs, float sn, bool tilted, bool night, float nearScale) {
  IcePerspective::prepareDisc();
  uint16_t *fb = gfx->getFramebuffer();
  if (!fb) return;
  if (!ensureWorkspace()) {
    gfx->fillScreen(makePalette(night).hud);
    return;
  }
  IcePerspective::View v{};
  v.cx = cx; v.cy = cy; v.cs = cs; v.sn = sn;
  v.tilted = tilted;
  v.nearScale = nearScale;
  v.playerY = NavigationLayoutA::PlayerY;
  v.mapTop = 0; v.mapBottom = 465;
  v.horizonY = tilted ? -30.f : 125.f;

#ifdef ARDUINO
  const uint32_t t0 = micros();
#endif
  resetFrameState(v, night, fb);
  ingestPolys(CoastVectorScene::Polys, CoastVectorScene::PolyCount, CoastVectorScene::PolyVerts, 0.f, 0.f, v);
  ingestRoads(CoastVectorScene::Roads, CoastVectorScene::RoadCount, CoastVectorScene::RoadVerts, 0.f, 0.f, v);
  for (int k = 0; k < CoastVectorScene::RouteCount - 1; k++) {
    const auto &pa = CoastVectorScene::RouteVerts[k];
    const auto &pb = CoastVectorScene::RouteVerts[k + 1];
    ingestRouteSegment(pa.x * 0.5f, pa.y * 0.5f, pb.x * 0.5f, pb.y * 0.5f, v, false);
  }
#ifdef ARDUINO
  const uint32_t t1 = micros();
#endif
  parallelRows(rows, 0, 466);
#ifdef ARDUINO
  const uint32_t t2 = micros();
#endif
  drawOverlayLabels(nullptr);

  auto p = IceMap::palette(true);
  p.background = ws->pal.hud;
  p.accent = Classic::color(0x88E0F3);
  p.ink = Classic::color(0xF8FBF6);
  p.muted = Classic::color(0xC2D7D8);
  IceMap::Hud hud{};
  hud.guidance = hud.trip = true;
  hud.direction = 2; hud.distance = 221;
  hud.minutesLeft = 14; hud.remaining = 6200;
  hud.minuteOfDay = night ? (22 * 60 + 18) : (16 * 60 + 18);
  hud.progress = 0.42f; hud.speed = 58; hud.speedLimit = 60;
  hud.showNorth = true; hud.northX = -sn; hud.northY = -cs;
  IceMap::drawHud(hud, true, true, &p, true, 0);
#ifdef ARDUINO
  const uint32_t t3 = micros();
  ws->profPrepUs = t1 - t0;
  ws->profRowsUs = t2 - t1;
  ws->profHudUs = t3 - t2;
#endif
}

} // namespace CoastVector

void reclaimMapScratchForSlide(bool allowCoastWs) {
  if (allowCoastWs) CoastVector::releaseWorkspace();
  if (!pendingRasterWork.active) {
    if (rasterWorkBuf) {
      free(rasterWorkBuf);
      rasterWorkBuf = nullptr;
    }
    while (rasterHistCap > 0) {
      int hi = --rasterHistCap;
      if (rasterHistBuf[hi]) { free(rasterHistBuf[hi]); rasterHistBuf[hi] = nullptr; }
      rasterHistValid[hi] = false;
    }
    if (rasterBackBuf) {
      rasterBackValid = false;
      free(rasterBackBuf);
      rasterBackBuf = nullptr;
    }
  }
}

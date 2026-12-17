#pragma once
#include "MapFont.h"
#include "NavFocusFont.h"
#include "NavYueHeiFont.h"
#include "NavSegoeSemiFont.h"
namespace NavTypography {
// Stable wire IDs: 0 clear semibold (SegoeUI-Semibold), 1 user YueHei Regular, 2 legacy dashboard (Bahnschrift).
static uint8_t profile = 0;
inline uint8_t valid(int id) { return id >= 0 && id <= 2 ? uint8_t(id) : 0; }
inline int parse(const char *s) { return s && s[0] >= '0' && s[0] <= '2' && s[1] == 0 ? s[0] - '0' : -1; }
inline const char *name() { return profile == 1 ? "UserYueHei-Regular" : profile == 2 ? "Bahnschrift-original" : "SegoeUI-Semibold"; }
inline const char *cnName() { return profile == 1 ? "悦黑体" : profile == 2 ? "德系仪表" : "Segoe半粗"; }
inline const MapFace &choose(const MapFace &clear, const MapFace &yue, const MapFace &legacy) {
  return profile == 1 ? yue : profile == 2 ? legacy : clear;
}

inline void loadFromNvs() {
  Preferences pr;
  if (pr.begin("motonav", true)) {
    profile = valid((int)pr.getUChar("navfont", 0));
    pr.end();
  }
}

inline bool setProfile(uint8_t id) {
  uint8_t v = valid((int)id);
  profile = v;
  Preferences pr;
  if (pr.begin("motonav", false)) {
    pr.putUChar("navfont", v);
    pr.end();
    return true;
  }
  return false;
}

inline void cycleProfile() {
  setProfile((uint8_t)((profile + 1) % 3));
}

inline const MapGlyph *findGlyph(const MapFace &f, char ch) {
  for (uint8_t i = 0; i < f.n; i++) {
    if (f.set[i] == ch) return &f.g[i];
  }
  return nullptr;
}

inline int measureWidth(const MapFace &f, const char *s) {
  if (!s) return 0;
  int w = 0;
  for (; *s; s++) {
    if (*s == ' ') { w += f.sp; continue; }
    const MapGlyph *g = findGlyph(f, *s);
    w += g ? g->adv : f.sp;
  }
  return w;
}

inline int drawAt(const MapFace &f, const char *s, int x, int baselineY, uint16_t col) {
  uint16_t *fb = gfx->getFramebuffer();
  if (!fb || !s) return x;
  int cx = x;
  for (; *s; s++) {
    if (*s == ' ') { cx += f.sp; continue; }
    const MapGlyph *g = findGlyph(f, *s);
    if (!g) { cx += f.sp; continue; }
    const int gx = cx + g->xoff;
    const int gy = baselineY + g->yoff;
    const int bpr = (g->w + 1) >> 1;
    for (int row = 0; row < g->h; row++) {
      const int py = gy + row;
      if (py < 0 || py >= LCD_HEIGHT) continue;
      uint16_t *dst = fb + py * LCD_WIDTH;
      const uint8_t *src = g->bits + row * bpr;
      for (int colX = 0; colX < g->w; colX++) {
        const int px = gx + colX;
        if (px < 0 || px >= LCD_WIDTH) continue;
        const uint8_t b = pgm_read_byte(src + (colX >> 1));
        const uint8_t a = (colX & 1) ? (b & 0x0F) : (b >> 4);
        if (a >= 15) dst[px] = col;
        else if (a) dst[px] = blend565(dst[px], col, (uint8_t)(a * 17));
      }
    }
    cx += g->adv;
  }
  return cx;
}

inline void drawCentered(const MapFace &f, const char *s, int cx, int baselineY, uint16_t col) {
  int w = measureWidth(f, s);
  drawAt(f, s, cx - w / 2, baselineY, col);
}

inline void drawCenteredOutlined(const MapFace &f, const char *s, int cx, int baselineY, uint16_t col, uint16_t outCol, int o = 2) {
  int x0 = cx - measureWidth(f, s) / 2;
  drawAt(f, s, x0 - o, baselineY, outCol);
  drawAt(f, s, x0 + o, baselineY, outCol);
  drawAt(f, s, x0, baselineY - o, outCol);
  drawAt(f, s, x0, baselineY + o, outCol);
  drawAt(f, s, x0, baselineY, col);
}

inline void drawDistOutlined(const MapFace &numFace, const MapFace &unitFace, int distM, int cx, int baselineY, uint16_t col, uint16_t outCol, int o = 2) {
  char num[16];
  const char *unit;
  if (distM >= 1000) {
    if (distM >= 100000) snprintf(num, sizeof(num), "%d", distM / 1000);
    else snprintf(num, sizeof(num), "%.1f", distM / 1000.0f);
    unit = "km";
  } else {
    snprintf(num, sizeof(num), "%d", max(0, distM));
    unit = "m";
  }
  const int nw = measureWidth(numFace, num);
  const int uw = measureWidth(unitFace, unit);
  const int gap = 3;
  const int x0 = cx - (nw + gap + uw) / 2;
  drawAt(numFace, num, x0 - o, baselineY, outCol);
  drawAt(numFace, num, x0 + o, baselineY, outCol);
  drawAt(numFace, num, x0, baselineY - o, outCol);
  drawAt(numFace, num, x0, baselineY + o, outCol);
  drawAt(numFace, num, x0, baselineY, col);
  const int ux = x0 + nw + gap;
  const int uo = max(1, o - 1);
  drawAt(unitFace, unit, ux - uo, baselineY, outCol);
  drawAt(unitFace, unit, ux + uo, baselineY, outCol);
  drawAt(unitFace, unit, ux, baselineY - uo, outCol);
  drawAt(unitFace, unit, ux, baselineY + uo, outCol);
  drawAt(unitFace, unit, ux, baselineY, col);
}
}
#define NAV_LARGE84 (NavTypography::choose(FACE_S84,FACE_Y84,FACE_M84))
#define NAV_LARGE72 (NavTypography::choose(FACE_S72,FACE_Y72,FACE_M72))
#define NAV_LARGE64 (NavTypography::choose(FACE_S64,FACE_Y64,FACE_M64))
#define NAV_TURN (NavTypography::choose(FACE_S56,FACE_Y56,FACE_M52))
#define NAV_LIMIT (NavTypography::choose(FACE_S32,FACE_Y32,FACE_M28))
#define NAV_UNIT (NavTypography::choose(FACE_S30U,FACE_Y30U,FACE_M22U))
#define NAV_CARD_UNIT (NavTypography::choose(FACE_S24U,FACE_Y24U,FACE_M14))
#define NAV_TIME (NavTypography::choose(FACE_S28,FACE_Y28,FACE_M24))
#define NAV_TRIP (NavTypography::choose(FACE_S24,FACE_Y24,FACE_M24))
#define NAV_SMALL (NavTypography::choose(FACE_S18U,FACE_Y18U,FACE_M14U))
#define NAV_SECONDS (NavTypography::choose(FACE_S18U,FACE_Y18U,FACE_M9))
#define NAV_SPEED (NavTypography::choose(FACE_S28,FACE_Y28,FACE_M28))

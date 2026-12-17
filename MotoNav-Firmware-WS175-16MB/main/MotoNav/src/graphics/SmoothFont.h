#pragma once
// 全固件平滑抗锯齿字体引擎（4-bit Alpha 混合，支持全量 ASCII 1~7 号 + 控制中心/倾角仪全中文 UTF-8）。
#include <stdint.h>
#include <string.h>
#include "../../resources/SmoothFontData.h"
#include "../../resources/MusicSmoothFontData.h"

namespace SmoothFont {

inline const SmoothFontFace &asciiFace(int size) {
  if (size <= 1) return sf_ascii_11_face;
  if (size == 2) return sf_ascii_16_face;
  if (size == 3) return sf_ascii_24_face;
  if (size == 4) return sf_ascii_32_face;
  if (size == 5) return sf_ascii_42_face;
  if (size == 6) return sf_ascii_50_face;
  return sf_ascii_60_face;
}

inline const SmoothFontFace &cnFace(int size) {
  if (size <= 2) return sf_cn_16_face;
  if (size == 3) return sf_cn_22_face;
  return sf_cn_28_face;
}

inline int lineHeight(int size) {
  return asciiFace(size).lineH;
}

inline const SmoothGlyph *findGlyph(const SmoothFontFace &face, uint16_t cp) {
  if (cp >= 0x20 && cp <= 0x7E && face.count == 95 && face.glyphs[0].cp == 0x20) {
    return &face.glyphs[cp - 0x20];
  }
  int lo = 0, hi = (int)face.count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) >> 1;
    uint16_t mcp = face.glyphs[mid].cp;
    if (mcp == cp) return &face.glyphs[mid];
    if (mcp < cp) lo = mid + 1;
    else hi = mid - 1;
  }
  return nullptr;
}

inline uint16_t nextUtf8(const char *&p) {
  uint8_t c = (uint8_t)*p;
  if (!c) return 0;
  if (c < 0x80) { p++; return c; }
  if ((c & 0xE0) == 0xC0 && p[1]) {
    uint16_t cp = ((uint16_t)(c & 0x1F) << 6) | (p[1] & 0x3F);
    p += 2; return cp;
  }
  if ((c & 0xF0) == 0xE0 && p[1] && p[2]) {
    uint16_t cp = ((uint16_t)(c & 0x0F) << 12) | ((uint16_t)(p[1] & 0x3F) << 6) | (p[2] & 0x3F);
    p += 3; return cp;
  }
  p++;
  return '?';
}

inline __attribute__((always_inline)) uint16_t blend565(uint16_t bg, uint16_t fg, uint8_t a4) {
  if (a4 >= 15) return fg;
  if (a4 == 0) return bg;
  uint32_t inv = 15 - a4;
  uint32_t fr = (fg >> 11) & 31, fg_ = (fg >> 5) & 63, fb = fg & 31;
  uint32_t br = (bg >> 11) & 31, bg_ = (bg >> 5) & 63, bb = bg & 31;
  uint32_t r = ((fr * a4 + br * inv) * 17 + 128) >> 8;
  uint32_t g = ((fg_ * a4 + bg_ * inv) * 17 + 128) >> 8;
  uint32_t b = ((fb * a4 + bb * inv) * 17 + 128) >> 8;
  return (uint16_t)((r << 11) | (g << 5) | b);
}

inline int drawCodepoint(uint16_t *fb, int W, int H, int x, int y, uint16_t cp, int size, uint16_t fg) {
  if (!fb || cp == 0) return 0;
  const SmoothFontFace *facePtr = (cp >= 0x80) ? &cnFace(size) : &asciiFace(size);
  const SmoothGlyph *g = findGlyph(*facePtr, cp);
  if (!g && cp >= 0x80) {
    facePtr = &sf_music_cn_16_face;
    g = findGlyph(*facePtr, cp);
  }
  const SmoothFontFace &face = *facePtr;
  if (!g) {
    // Fallback to '?' in ASCII face
    const SmoothFontFace &af = asciiFace(size);
    g = findGlyph(af, '?');
    if (!g) return face.pxSize / 2;
    return drawCodepoint(fb, W, H, x, y, '?', size, fg);
  }
  if (g->w > 0 && g->h > 0) {
    int x0 = x + g->xOff;
    int y0 = y + g->yOff;
    // Vertically align smaller Chinese face cleanly if mixed with larger ASCII
    if (cp >= 0x80 && face.lineH < asciiFace(size).lineH) {
      y0 += (asciiFace(size).lineH - face.lineH) / 2;
    }
    const uint8_t *src = face.bmp + g->offset;
    int pix = 0;
    for (int row = 0; row < g->h; ++row) {
      int py = y0 + row;
      if (py < 0 || py >= H) { pix += g->w; continue; }
      uint16_t *dstRow = fb + py * W;
      for (int col = 0; col < g->w; ++col) {
        uint8_t byteVal = src[pix >> 1];
        uint8_t a4 = (pix & 1) ? (byteVal & 0x0F) : (byteVal >> 4);
        pix++;
        if (!a4) continue;
        int px = x0 + col;
        if (px < 0 || px >= W) continue;
        if (a4 >= 15) dstRow[px] = fg;
        else dstRow[px] = blend565(dstRow[px], fg, a4);
      }
    }
  }
  return g->adv;
}

inline int measureWidth(const char *utf8, int size) {
  if (!utf8) return 0;
  int total = 0;
  const char *p = utf8;
  while (*p) {
    uint16_t cp = nextUtf8(p);
    if (!cp) break;
    const SmoothFontFace &face = (cp >= 0x80) ? cnFace(size) : asciiFace(size);
    const SmoothGlyph *g = findGlyph(face, cp);
    if (!g && cp >= 0x80) g = findGlyph(sf_music_cn_16_face, cp);
    total += g ? g->adv : (face.pxSize / 2);
  }
  return total;
}

inline void drawText(uint16_t *fb, int W, int H, const char *utf8, int x, int y, int size, uint16_t fg) {
  if (!fb || !utf8) return;
  const char *p = utf8;
  int cx = x;
  while (*p) {
    uint16_t cp = nextUtf8(p);
    if (!cp) break;
    cx += drawCodepoint(fb, W, H, cx, y, cp, size, fg);
  }
}

inline void drawTextCentered(uint16_t *fb, int W, int H, const char *utf8, int cx, int y, int size, uint16_t fg) {
  int w = measureWidth(utf8, size);
  drawText(fb, W, H, utf8, cx - w / 2, y, size, fg);
}

// 按字形实际像素包围盒在 (cx, cy) 上水平 + 垂直居中绘制（适用于限速红圈等圆内数字）
inline void drawTextCenteredXY(uint16_t *fb, int W, int H, const char *utf8, int cx, int cy, int size, uint16_t fg) {
  if (!fb || !utf8) return;
  const char *p = utf8;
  int penX = 0;
  int minX = 0x7FFF, maxX = -0x7FFF;
  int minY = 0x7FFF, maxY = -0x7FFF;
  bool hasInk = false;
  while (*p) {
    uint16_t cp = nextUtf8(p);
    if (!cp) break;
    const SmoothFontFace *facePtr = (cp >= 0x80) ? &cnFace(size) : &asciiFace(size);
    const SmoothGlyph *g = findGlyph(*facePtr, cp);
    if (!g && cp >= 0x80) {
      facePtr = &sf_music_cn_16_face;
      g = findGlyph(*facePtr, cp);
    }
    if (!g) {
      const SmoothFontFace &af = asciiFace(size);
      g = findGlyph(af, '?');
      facePtr = &af;
    }
    if (!g) {
      penX += facePtr->pxSize / 2;
      continue;
    }
    if (g->w > 0 && g->h > 0) {
      int gx0 = penX + g->xOff;
      int gx1 = gx0 + g->w;
      int gy0 = g->yOff;
      if (cp >= 0x80 && facePtr->lineH < asciiFace(size).lineH) {
        gy0 += (asciiFace(size).lineH - facePtr->lineH) / 2;
      }
      int gy1 = gy0 + g->h;
      if (gx0 < minX) minX = gx0;
      if (gx1 > maxX) maxX = gx1;
      if (gy0 < minY) minY = gy0;
      if (gy1 > maxY) maxY = gy1;
      hasInk = true;
    }
    penX += g->adv;
  }
  if (!hasInk) return;
  int x = cx - (minX + maxX) / 2;
  int y = cy - (minY + maxY) / 2;
  drawText(fb, W, H, utf8, x, y, size, fg);
}

} // namespace SmoothFont

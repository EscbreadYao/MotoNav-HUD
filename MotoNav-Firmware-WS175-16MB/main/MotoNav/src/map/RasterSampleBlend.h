#pragma once
#include <stdint.h>

// 纹理坐标按像素边界计，像素中心在 n + 0.5。用四点覆盖平滑移动中的细路。
static inline uint16_t blendRasterSamples(uint16_t a, uint16_t b, uint16_t c, uint16_t d,
                                          uint32_t fx, uint32_t fy) {
  if (a == b && a == c && a == d) return a;
  const uint32_t br = fx * fy;
  const uint32_t tr = (fx << 8) - br;
  const uint32_t bl = (fy << 8) - br;
  const uint32_t tl = 65536 - tr - bl - br;
  const uint32_t red = (a >> 11) * tl + (b >> 11) * tr + (c >> 11) * bl + (d >> 11) * br;
  const uint32_t green = ((a >> 5) & 63) * tl + ((b >> 5) & 63) * tr +
                         ((c >> 5) & 63) * bl + ((d >> 5) & 63) * br;
  const uint32_t blue = (a & 31) * tl + (b & 31) * tr + (c & 31) * bl + (d & 31) * br;
  return (uint16_t)((((red + 32768) >> 16) << 11) |
                    (((green + 32768) >> 16) << 5) | ((blue + 32768) >> 16));
}

// 5 位子像素权重。红蓝通道各占 15 位，一次整数乘法同时计算两个通道。
static inline uint32_t packRasterRedBlue(uint16_t color) {
  return ((uint32_t)(color >> 11) << 15) | (color & 31);
}

static inline uint16_t blendRasterFast(const uint32_t *redBlue, const uint8_t *green,
                                       uint8_t a, uint8_t b, uint8_t c, uint8_t d,
                                       uint32_t fx, uint32_t fy) {
  const uint32_t x = (fx + 4) >> 3, y = (fy + 4) >> 3;
  const uint32_t br = x * y;
  const uint32_t tr = (x << 5) - br;
  const uint32_t bl = (y << 5) - br;
  const uint32_t tl = 1024 - tr - bl - br;
  const uint32_t rb = redBlue[a] * tl + redBlue[b] * tr + redBlue[c] * bl +
                      redBlue[d] * br + ((512U << 15) | 512U);
  const uint32_t g = green[a] * tl + green[b] * tr + green[c] * bl + green[d] * br + 512;
  return (uint16_t)(((rb >> 25) << 11) | ((g >> 10) << 5) | ((rb >> 10) & 31));
}

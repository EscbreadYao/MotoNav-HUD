#pragma once
#include <stdint.h>

// RGB565 red and blue products fit in separate 16-bit lanes. Compute the
// background contribution once per row, including blend565's rounding.
class FadeRowBlend {
  uint32_t sourceWeight;
  uint32_t redBlueBias;
  uint32_t greenBias;

  static uint32_t redBlue(uint16_t color) {
    return (uint32_t(color >> 11) << 16) | (color & 31);
  }

  static uint32_t divide255(uint32_t value) {
    return (value + 1 + (value >> 8)) >> 8;
  }

public:
  FadeRowBlend(uint16_t background, unsigned opacity)
    : sourceWeight(255 - opacity),
      redBlueBias(redBlue(background) * opacity + 0x007f007f),
      greenBias(((background >> 5) & 63) * opacity + 127) {}

  uint16_t operator()(uint16_t color) const {
    const uint32_t packed = redBlue(color) * sourceWeight + redBlueBias;
    const uint32_t green = ((color >> 5) & 63) * sourceWeight + greenBias;
    return (divide255(packed >> 16) << 11) | (divide255(green) << 5)
        | divide255(packed & 0xffff);
  }
};

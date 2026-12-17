#pragma once
// VTX1 Binary Live Vector Cartography Tile Decoder (MotoNav Coast Vector Lab).
// Zero permanent internal SRAM; decodes compact 10-30 KB zlib-compressed VTX1 packets
// arriving on existing BLE bulk type=3 into a single PSRAM slab.
#include <stdint.h>
#include <string.h>

namespace CoastVectorTile {

static constexpr uint32_t HeaderBytes = 20;
static constexpr uint32_t BodyHeaderBytes = 20;
static constexpr uint32_t MaxBodyBytes = 196608; // 192 KiB uncompressed ceiling
static constexpr uint16_t MaxPolys = 1100;
static constexpr uint16_t MaxPolyVerts = 16000;
static constexpr uint16_t MaxRoads = 420;
static constexpr uint16_t MaxRoadVerts = 3800;
static constexpr uint16_t MaxShields = 12;
static constexpr uint16_t MaxLabels = 12;
static constexpr uint32_t MaxGlyphBytes = 20480;

#pragma pack(push, 1)
struct Pt { int16_t x, y; }; // 0.5m units relative to tile centerX, centerY
struct Poly {
  uint16_t off;
  uint8_t n, kind, height, flags; // flags bit 0: large footprint height cap
};
struct Road {
  uint16_t off;
  uint8_t n, rank, bridge, pad;
};
struct Shield {
  int16_t x, y;
  char code[8];
};
struct Label {
  int16_t x, y;
  uint16_t glyphOff;
  uint8_t w, h, kind, priority; // kind: 0=district, 1=water, 2=park, 3=landmark
};
#pragma pack(pop)

struct Tile {
  uint8_t *slab = nullptr;
  size_t slabCap = 0;
  int frame = -1;
  int32_t centerX = 0, centerY = 0;
  unsigned revision = 0;
  uint32_t receivedAt = 0;
  uint16_t polyCount = 0, polyVertCount = 0;
  uint16_t roadCount = 0, roadVertCount = 0;
  uint16_t shieldCount = 0, labelCount = 0;
  uint32_t glyphBytes = 0;
  const Poly *polys = nullptr;
  const Pt *polyVerts = nullptr;
  const Road *roads = nullptr;
  const Pt *roadVerts = nullptr;
  const Shield *shields = nullptr;
  const Label *labels = nullptr;
  const uint8_t *glyphs = nullptr;
  bool valid = false;
};

static Tile tile;

static inline uint16_t u16(const uint8_t *p) { return uint16_t(p[0] | (uint16_t(p[1]) << 8)); }
static inline uint32_t u32(const uint8_t *p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
static inline int32_t i32(const uint8_t *p) { return int32_t(u32(p)); }

static inline bool magic(const uint8_t *p, uint32_t len) {
  return p && len >= HeaderBytes && p[0] == 'V' && p[1] == 'T' && p[2] == 'X' && p[3] == '1';
}

static inline bool compatible(int frameId) {
  return tile.valid && tile.slab && tile.frame == frameId;
}

static void release() {
  if (tile.slab) { free(tile.slab); tile.slab = nullptr; }
  tile.slabCap = 0;
  tile.valid = false;
  tile.frame = -1;
}

static bool accept(const uint8_t *p, uint32_t len) {
  if (!magic(p, len)) return false;
  const int frame = int(u16(p + 4));
  const int32_t cx = i32(p + 6);
  const int32_t cy = i32(p + 10);
  const uint16_t flags = u16(p + 14);
  const uint32_t rawLen = u32(p + 16);
  if (rawLen < BodyHeaderBytes || rawLen > MaxBodyBytes) return false;
  const uint8_t *src = p + HeaderBytes;
  const uint32_t srcLen = len - HeaderBytes;
  const bool compressed = (flags & 1u) != 0;
  if (!compressed && srcLen != rawLen) return false;

  uint8_t *nextSlab = (uint8_t *)ps_malloc(rawLen);
  if (!nextSlab) return false;

  if (compressed) {
    bool ok = false;
#ifdef ARDUINO
    tinfl_decompressor *inf = (tinfl_decompressor *)ps_malloc(sizeof(tinfl_decompressor));
    if (inf) {
      tinfl_init(inf);
      const uint32_t zFlags = ((srcLen >= 2 && (src[0] & 0x0Fu) == 8u && (((uint16_t(src[0]) << 8) | src[1]) % 31u == 0u))
                               ? TINFL_FLAG_PARSE_ZLIB_HEADER : 0u) | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF;
      size_t inSz = srcLen, outSz = rawLen;
      const tinfl_status st = tinfl_decompress(inf, src, &inSz, nextSlab, nextSlab, &outSz, zFlags);
      ok = (st == TINFL_STATUS_DONE && outSz == rawLen);
      free(inf);
    }
#endif
    if (!ok) { free(nextSlab); return false; }
  } else {
    memcpy(nextSlab, src, rawLen);
  }

  // Validate body counts and exact byte layout
  const uint16_t polyN = u16(nextSlab + 0);
  const uint16_t polyVN = u16(nextSlab + 2);
  const uint16_t roadN = u16(nextSlab + 4);
  const uint16_t roadVN = u16(nextSlab + 6);
  const uint16_t shieldN = u16(nextSlab + 8);
  const uint16_t labelN = u16(nextSlab + 10);
  const uint32_t glyphB = u32(nextSlab + 12);

  if (polyN > MaxPolys || polyVN > MaxPolyVerts || roadN > MaxRoads || roadVN > MaxRoadVerts ||
      shieldN > MaxShields || labelN > MaxLabels || glyphB > MaxGlyphBytes) {
    free(nextSlab);
    return false;
  }
  const uint32_t offPolys = BodyHeaderBytes;
  const uint32_t offPolyVerts = offPolys + uint32_t(polyN) * sizeof(Poly);
  const uint32_t offRoads = offPolyVerts + uint32_t(polyVN) * sizeof(Pt);
  const uint32_t offRoadVerts = offRoads + uint32_t(roadN) * sizeof(Road);
  const uint32_t offShields = offRoadVerts + uint32_t(roadVN) * sizeof(Pt);
  const uint32_t offLabels = offShields + uint32_t(shieldN) * sizeof(Shield);
  const uint32_t offGlyphs = offLabels + uint32_t(labelN) * sizeof(Label);
  if (offGlyphs + glyphB != rawLen) {
    free(nextSlab);
    return false;
  }

  // Bounds-check every polygon, road, and label offset before publishing!
  const Poly *polys = (const Poly *)(nextSlab + offPolys);
  for (uint16_t i = 0; i < polyN; i++) {
    if (polys[i].n < 3 || uint32_t(polys[i].off) + polys[i].n > polyVN) { free(nextSlab); return false; }
  }
  const Road *roads = (const Road *)(nextSlab + offRoads);
  for (uint16_t i = 0; i < roadN; i++) {
    if (roads[i].n < 2 || uint32_t(roads[i].off) + roads[i].n > roadVN) { free(nextSlab); return false; }
  }
  const Label *labels = (const Label *)(nextSlab + offLabels);
  for (uint16_t i = 0; i < labelN; i++) {
    const uint32_t need = (uint32_t(labels[i].w) * uint32_t(labels[i].h) + 3u) >> 2;
    if (labels[i].w < 4 || labels[i].w > 140 || labels[i].h < 8 || labels[i].h > 28 ||
        uint32_t(labels[i].glyphOff) + need > glyphB) {
      free(nextSlab);
      return false;
    }
  }

  // Publish atomically
  if (tile.slab) free(tile.slab);
  tile.slab = nextSlab;
  tile.slabCap = rawLen;
  tile.frame = frame;
  tile.centerX = cx;
  tile.centerY = cy;
  tile.polyCount = polyN;
  tile.polyVertCount = polyVN;
  tile.roadCount = roadN;
  tile.roadVertCount = roadVN;
  tile.shieldCount = shieldN;
  tile.labelCount = labelN;
  tile.glyphBytes = glyphB;
  tile.polys = polys;
  tile.polyVerts = (const Pt *)(nextSlab + offPolyVerts);
  tile.roads = roads;
  tile.roadVerts = (const Pt *)(nextSlab + offRoadVerts);
  tile.shields = (const Shield *)(nextSlab + offShields);
  tile.labels = labels;
  tile.glyphs = nextSlab + offGlyphs;
  tile.revision++;
#ifdef ARDUINO
  tile.receivedAt = millis();
  Serial.printf("VTX1 ok frame=%d center=%ld,%ld polys=%u roads=%u shields=%u labels=%u raw=%u wire=%u\n",
                frame, (long)cx, (long)cy, polyN, roadN, shieldN, labelN, (unsigned)rawLen, (unsigned)len);
#endif
  tile.valid = true;
  return true;
}

} // namespace CoastVectorTile

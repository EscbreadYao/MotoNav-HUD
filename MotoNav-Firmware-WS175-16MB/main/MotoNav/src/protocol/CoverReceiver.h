#pragma once
#include "../../CoverWire.h"
static tinfl_decompressor *coverInflater = nullptr;

bool parseCover(const uint8_t *d, uint32_t total) {
  CoverWire::Header header;
  if (!CoverWire::header(d, total, header)) return false;
  uint8_t *scratch = (uint8_t *)ps_malloc(header.raw);
  uint16_t *decoded = (uint16_t *)ps_malloc(header.w * header.h * 2);
  if (!scratch || !decoded) { free(scratch); free(decoded); return false; }
  auto inflate = [](const uint8_t *src, size_t len, uint8_t *out, size_t expected) {
    if (!coverInflater) coverInflater = (tinfl_decompressor *)malloc(sizeof(tinfl_decompressor));
    if (!coverInflater) return false;
    tinfl_init(coverInflater);
    size_t inBytes = len, outBytes = expected;
    tinfl_status status = tinfl_decompress(coverInflater, src, &inBytes, out, out, &outBytes,
        TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
    return status == TINFL_STATUS_DONE && inBytes == len && outBytes == expected;
  };
  bool ok = CoverWire::decode(d, total, header, scratch, decoded, inflate);
  free(scratch);
  if (ok && !coverBuf) coverBuf = (uint16_t *)ps_malloc((180*180*2));
  if (ok && coverBuf) {
    // Canonical 180px stride also fixes legacy 140px covers. Commit only a validated image.
    bool changed=!coverValid;
    if (header.w == 180 && header.h == 180) {
      // Prefilter decoded art once with a gentle [1,6,1]/8 kernel so sharp diagonals don't shimmer when rotating.
      VinylRender::prefilterCover(decoded);
      changed = changed || memcmp(coverBuf, decoded, 180*180*2) != 0;
      if (changed) memcpy(coverBuf, decoded, 180*180*2);
    } else {
      for (unsigned y=0; y<180; ++y) for (unsigned x=0; x<180; ++x){
        unsigned index=y*180+x;uint16_t v=CoverWire::sample(decoded, header.w, header.h, x, y, 180, 180);
        if(coverValid&&coverBuf[index]!=v)changed=true;
        coverBuf[index]=v;
      }
      if (changed) VinylRender::prefilterCover(coverBuf);
    }
    coverValid=true;if(changed){++coverRevision;musicDirty=true;}
  } else ok = false;
  free(decoded);
  return ok;
}

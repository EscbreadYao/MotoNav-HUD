#pragma once
// 纯 HUD 文字位图接收：slot 0 = 路名，slot 1 = 底部信息。
// 包格式：'B', slot, id, part, parts, wLo, wHi, h, offLo, offHi, data...
void handleBitmap(const uint8_t *d, int n, bool androidFrame = false) {
  (void)androidFrame;
  if (n < 10) return;
  int slot = d[1];
  if (slot >= IMG_SLOTS) return;
  int id = d[2], part = d[3], parts = d[4];
  int w = d[5] | (d[6] << 8), h = d[7];
  int off = d[8] | (d[9] << 8);
  TextImg &im = imgs[slot];

  if (w == 0 || h == 0 || parts == 0) {
    bool changed = im.showW || im.showH;
    im.showW = 0; im.showH = 0; im.recvId = -1;
    if (changed) navDirty = true;
    return;
  }

  int total = ((w + 1) / 2) * h;
  if (!im.show || !im.recv || total > IMG_MAX || parts > 32 || part >= parts || off >= total || n <= 10) return;
  if (id != im.recvId) {
    im.recvId = id; im.recvW = w; im.recvH = h;
    im.recvParts = parts; im.recvMask = 0;
  } else if (im.recvW != w || im.recvH != h || im.recvParts != parts) {
    return;
  }

  int len = n - 10;
  if (off + len > total) len = total - off;
  if (len > 0) memcpy(im.recv + off, d + 10, len);
  im.recvMask |= (UINT64_C(1) << part);
  uint64_t full = (parts == 64) ? UINT64_MAX : ((UINT64_C(1) << parts) - 1);
  if ((im.recvMask & full) == full) {
    uint8_t *t = im.show; im.show = im.recv; im.recv = t;
    im.showW = im.recvW; im.showH = im.recvH;
    im.recvId = -1;
    navDirty = true;
  }
}

void handleAndroidLyricFrame(const uint8_t *, int) {}

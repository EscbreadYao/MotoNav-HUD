#pragma once
// 手机文字位图分包接收。由 MotoNav.ino 按依赖顺序包含，仅编译一次。
// 'B' slot id part parts wLo wHi h offLo offHi + 数据
void handleBitmap(const uint8_t *d, int n, bool androidFrame = false) {
  if (n < 10) return;
  int slot = d[1], id = d[2], part = d[3], parts = d[4];
  int w = d[5] | (d[6] << 8), h = d[7];
  int off = d[8] | (d[9] << 8);
  if (slot >= IMG_SLOTS) return;
  TextImg &im = imgs[slot];
  if (w == 0 || h == 0 || parts == 0) {          // 空图：清掉这一栏
    bool changed = im.showW || im.showH;
    im.showW = 0; im.showH = 0; im.recvId = -1;
    if ((slot == 5 || slot == 6) && !changed) return;
    if (slot == 5 && hidMusicMode) musicFavorite = -1;
    navDirty = true;
    if (slot == 3 || slot == 4 || (slot >= 7 && slot <= 11)) { wxDataSeq++; wxDirty = true; }
    if (slot == 5 || slot == 6 || slot == 12) musicDirty = true;
    return;
  }
  if (slot == 12 && !androidFrame && (!musicLyrics || !hidMusicMode || !appleMedia.available ||
      lyricImageGeneration != appleMedia.generation || lyricImageTitleRevision != appleMedia.values[0].revision || lyricImageArtistRevision != appleMedia.values[1].revision)) return;
  int total = ((w + 1) / 2) * h;
  bool multiline = slot == 12 && androidFrame;
  if (!im.show || !im.recv || total > (multiline ? LYRIC_IMG_MAX : IMG_MAX) ||
      parts > (multiline ? 64 : 32) || part >= parts || off >= total || n <= 10 ||
      (multiline && (w > 360 || h > 180))) return;
  if (id != im.recvId) {                          // 新的一张图：重新开始接收
    im.recvId = id; im.recvW = w; im.recvH = h; im.recvParts = parts; im.recvMask = 0;
  } else if (im.recvW != w || im.recvH != h || im.recvParts != parts) return;
  int len = n - 10;
  if (off + len > total) len = total - off;
  if (len > 0) memcpy(im.recv + off, d + 10, len);
  im.recvMask |= (UINT64_C(1) << part);
  uint64_t full = parts == 64 ? UINT64_MAX : ((UINT64_C(1) << parts) - 1);
  if ((im.recvMask & full) == full) {             // 收齐了：换成显示用的图
    if ((slot == 5 || slot == 6 || slot == 12) && im.showW == im.recvW && im.showH == im.recvH && memcmp(im.show, im.recv, total) == 0) {
      im.recvId = -1; return;
    }
    uint8_t *t = im.show; im.show = im.recv; im.recv = t;
    im.showW = im.recvW; im.showH = im.recvH;
    im.recvId = -1;
    if (slot == 5 && hidMusicMode) musicFavorite = -1;
    if (!hidMusicMode && androidLyrics.wanted && (slot == 5 || slot == 6)) {
      androidLyrics.begin(); lyricsAskAt = 0;
      auto &lyric = imgs[12]; lyric.showW = lyric.showH = 0; lyric.recvId = -1; lyric.recvMask = lyric.recvParts = 0;
    }
    navDirty = true;
    if (slot == 3 || slot == 4 || (slot >= 7 && slot <= 11)) { wxDataSeq++; wxDirty = true; }
    if (slot == 12) lyricsScrollAt = millis();
    if (slot == 5 || slot == 6 || slot == 12) musicDirty = true;                // 音乐文字图片收齐后刷新
  }
}

void handleAndroidLyricFrame(const uint8_t *d, int n) {
  if (bleConnected && bleAuthed && !hidMusicMode && androidLyrics.accepts(d, n)) handleBitmap(d + 5, n - 5, true);
}

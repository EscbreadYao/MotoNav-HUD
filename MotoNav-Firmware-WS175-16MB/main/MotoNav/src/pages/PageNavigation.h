#pragma once
// 音乐页面、手势换页和数据中断提示。由 MotoNav.ino 按依赖顺序包含，仅编译一次。
// ---- v5.5 跟手换页 ----
// 触摸坐标和画面方向相反时改成 1（拖动时画面往手指反方向走就是反了）
#define TOUCH_FLIP_X 1      // v5.5.1 实测左右是反的
#define TOUCH_FLIP_Y 1      // 实机坐标确认：上下也反向；点按和手势使用同一校正
#define DRAG_START  16        // 手指移动超过这么多像素才开始拖
uint16_t *slideOld = nullptr, *slideNew = nullptr;
int16_t chordHalf[LCD_HEIGHT];   // 每一行在圆里的半宽（圆外不用算）
bool chordReady = false;
void drawNavFrame();
void drawMusic();
void drawLyricsPage();
int musicCanvasButtonAt(int x, int y);

// 拖动状态
bool dragging = false;
int dragTarget = 0, dragSign = 1;
int dragWeatherDetail = 0;
bool dragHoriz = true;
float dragP = 0, dragV = 0;                 // 新页面已经进来多少像素；速度（像素/毫秒）
unsigned long dragT = 0;
bool musicVolDrag = false;                  // 音乐页上下滑动调音量
int musicVolLastY = 0;
extern int mapWidthMeters;
extern int pendingMapWidthReply;
extern uint32_t mapWidthEpoch;
extern bool mapOn;
bool navZoomDrag = false;                   // 导航地图页上下滑动调比例尺
int navZoomLastY = 0;
unsigned long navZoomToastUntil = 0;

void navZoomStep(bool zoomIn) {
  int cur = (mapWidthMeters >= 350 && mapWidthMeters <= 1100 && mapWidthEpoch == mediaConnectionEpoch)
      ? mapWidthMeters : 650;
  int next = constrain(cur + (zoomIn ? -75 : 75), 350, 1100);
  mapWidthMeters = next;
  mapWidthEpoch = mediaConnectionEpoch;
  navZoomToastUntil = millis() + 1500;
  navDirty = true;
}

void navZoomReset() {
  mapWidthMeters = 0;
  mapWidthEpoch = mediaConnectionEpoch;
  pendingMapWidthReply = 0;
  navZoomToastUntil = millis() + 1500;
  navDirty = true;
}

void musicVolumeStep(bool up) {
  if (!bleConnected || !bleAuthed) return;
  int btn = up ? 3 : 4;
  if (hidMusicMode) {
    if (hidMediaReady()) hidPulses.enqueue(btn);
    else if (appleMedia.controlReady(btn)) appleMedia.control(btn);
  } else {
    pendingEvt = up ? "T,M,U" : "T,M,D";
  }
  musicAck = up ? 12 : 13;
  musicAckUntil = millis() + 1400;
  musicVolumeHudUntil = millis() + 1400;
  if (musicVolume >= 0) musicVolume = constrain(musicVolume + (up ? 6 : -6), 0, 100);
  musicDirty = true;
}

uint16_t *shownFrame() {
  if (fbBuf[1] && flushSrc) return flushSrc;
  return gfx->getFramebuffer();
}

static inline uint16_t dim565(uint16_t c, uint32_t k) {   // k: 0~32，32 = 原样
  uint32_t r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
  return (uint16_t)(((r * k >> 5) << 11) | ((g * k >> 5) << 5) | (b * k >> 5));
}

// 画一个页面到画布（不改当前页）
void renderPage(int p, int detail) {
  int keep = page;
  int keepDetail = wxDetail;
  bool ks = sliding;
  page = p; sliding = false;
  if (p == 2) drawMusic();
  else if (p == 11) drawLyricsPage();
  else if (p == 1) { wxDetail = detail; drawWeather(); }
  else if (inNav) drawNavFrame();
  else drawWaiting(bleConnected ? WAIT_READY : WAIT_NOLINK);
  page = keep; wxDetail = keepDetail; sliding = ks;
}

// 释放滑动双缓冲（仅拖动时临时占用，松手即释放，为楼块底图留足 848KB PSRAM）
void slideRelease() {
  if (slideOld) { free(slideOld); slideOld = nullptr; }
  if (slideNew) { free(slideNew); slideNew = nullptr; }
}

// 按需发起天气请求（独立通道，不会被其它手势或音乐事件覆盖）
inline void requestWeatherIfNeeded(unsigned long retryCooldownMs = 4000UL) {
  if (!bleConnected || !bleAuthed) return;
  unsigned long now = millis();
  bool stale = !wxHave || (now - wxAt > 15UL * 60 * 1000);
  if (stale && (wxAskAt == 0 || now - wxAskAt >= retryCooldownMs)) {
    pendingWeatherReq = true;
    wxAskAt = now;
  }
}

void reclaimMapScratchForSlide(bool allowCoastWs);

// 准备滑动：存下屏幕上的旧画面，在画布上画好目标页面存起来
bool slidePrepare(int target, int detail) {
  if (target == 1) requestWeatherIfNeeded(4000UL);
  const size_t BYTES = (size_t)LCD_WIDTH * LCD_HEIGHT * 2;
  if (!slideOld) slideOld = (uint16_t *)heap_caps_malloc(BYTES, MALLOC_CAP_SPIRAM);
  if (!slideOld) {
    reclaimMapScratchForSlide(target != 0);
    slideOld = (uint16_t *)heap_caps_malloc(BYTES, MALLOC_CAP_SPIRAM);
  }
  if (!slideOld) { slideRelease(); return false; }
  if (!chordReady) {
    for (int y = 0; y < LCD_HEIGHT; y++) {
      float d = y + 0.5f - LCD_HEIGHT / 2.0f, r = LCD_WIDTH / 2.0f + 1;
      chordHalf[y] = d * d < r * r ? (int16_t)ceilf(sqrtf(r * r - d * d)) : 0;
    }
    chordReady = true;
  }
  if (fbBuf[1]) { flushWait(); xSemaphoreGive(flushDone); }   // 等正在推的那帧推完，旧画面才完整
  memcpy(slideOld, shownFrame(), BYTES);
  renderPage(target, detail);
  if (!slideNew) slideNew = (uint16_t *)heap_caps_malloc(BYTES, MALLOC_CAP_SPIRAM);
  if (!slideNew) {
    reclaimMapScratchForSlide(true);
    slideNew = (uint16_t *)heap_caps_malloc(BYTES, MALLOC_CAP_SPIRAM);
  }
  if (!slideNew) { slideRelease(); return false; }
  memcpy(slideNew, gfx->getFramebuffer(), BYTES);
  sliding = true;
  needFlush = false; frameIsMap = false;
  return true;
}

// 合成一帧：新页面已经进来 p 像素（盖在上面），旧页面往同方向退 30%、变暗，交界处一道阴影
void __attribute__((optimize("O3"))) slideCompose(int p) {
  const int W = LCD_WIDTH, H = LCD_HEIGHT;
  if (p < 0) p = 0;
  if (p > (dragHoriz ? W : H)) p = dragHoriz ? W : H;
  uint16_t *fb = gfx->getFramebuffer();
  int full = dragHoriz ? W : H;
  int q = p * 3 / 10;                                   // 旧页面退后的距离
  uint32_t k0 = 32 - (uint32_t)(p * 13 / full);         // 旧页面整体亮度：100% → 约 60%
  const int SH = 22;                                    // 阴影宽度
  if (dragHoriz) {
    static uint8_t colK[LCD_WIDTH];
    for (int x = 0; x < W; x++) {
      int dist = dragSign > 0 ? x - p : (W - p - 1) - x;   // 离交界多远（旧页面这一侧）
      uint32_t k = k0;
      if (p > 0 && dist < SH) k = k * (14 + dist * 18 / SH) / 32;
      colK[x] = (uint8_t)k;
    }
    for (int y = 0; y < H; y++) {
      int h = chordHalf[y];
      if (!h) continue;
      int xa = max(0, W / 2 - h), xb = min(W, W / 2 + h);
      uint16_t *row = fb + (size_t)y * W;
      const uint16_t *o = slideOld + (size_t)y * W, *n = slideNew + (size_t)y * W;
      if (dragSign > 0) {                               // 新页面从左边进来
        int a = xa, b = min(p, xb);
        if (b > a) memcpy(row + a, n + (W - p) + a, (b - a) * 2);
        for (int x = max(p, xa); x < xb; x++) row[x] = colK[x] >= 32 ? o[x - q] : dim565(o[x - q], colK[x]);
      } else {                                          // 新页面从右边进来
        int a = max(W - p, xa), b = xb;
        if (b > a) memcpy(row + a, n + (a - (W - p)), (b - a) * 2);
        for (int x = xa; x < min(W - p, xb); x++) row[x] = colK[x] >= 32 ? o[x + q] : dim565(o[x + q], colK[x]);
      }
      // 新页面前沿一道细亮边，看得出是一张“卡片”盖过来
      if (p > 1 && p < W - 1) {
        int ex = dragSign > 0 ? p - 1 : W - p;
        if (ex >= xa && ex < xb) row[ex] = 0x4A69;
        int ex2 = ex + (dragSign > 0 ? -1 : 1);
        if (ex2 >= xa && ex2 < xb) row[ex2] = 0x2945;
      }
    }
  } else {
    for (int y = 0; y < H; y++) {
      int h = chordHalf[y];
      if (!h) continue;
      int xa = max(0, W / 2 - h), xb = min(W, W / 2 + h);
      uint16_t *row = fb + (size_t)y * W;
      bool isNew = dragSign > 0 ? y < p : y >= H - p;
      if (isNew) {
        int sy = dragSign > 0 ? y + (H - p) : y - (H - p);
        memcpy(row + xa, slideNew + (size_t)sy * W + xa, (xb - xa) * 2);
        int edge = dragSign > 0 ? p - 1 : H - p;                // 前沿细亮边
        if (p > 1 && p < H - 1 && (y == edge || y == edge + (dragSign > 0 ? -1 : 1))) {
          uint16_t ec = y == edge ? 0x4A69 : 0x2945;
          for (int x = xa; x < xb; x++) row[x] = ec;
        }
      } else {
        int sy = dragSign > 0 ? y - q : y + q;
        int dist = dragSign > 0 ? y - p : (H - p - 1) - y;
        uint32_t k = k0;
        if (p > 0 && dist < SH) k = k * (14 + dist * 18 / SH) / 32;
        const uint16_t *o = slideOld + (size_t)sy * W;
        for (int x = xa; x < xb; x++) row[x] = k >= 32 ? o[x] : dim565(o[x], k);
      }
    }
  }
  flushAsync();                                         // 两块画布轮流：推这一帧的同时画下一帧
  needFlush = false; frameIsMap = false;
}

// 换页完成
void slideCommit() {
  const size_t BYTES = (size_t)LCD_WIDTH * LCD_HEIGHT * 2;
  sliding = false; dragging = false;
  page = dragTarget;
  if (page == 1) wxDetail = dragWeatherDetail;
  pageAt = millis();
  memcpy(gfx->getFramebuffer(), slideNew, BYTES);
  slideRelease();
  needFlush = true; frameIsMap = false;
  if (page == 2) {
    onWaitScreen = false; musicDirty = true; pendingEvt = "T,M,Q";
  } else if (page == 1) {
    onWaitScreen = false;
    wxDirty = (wxDrawnSeq != wxDataSeq);
    requestWeatherIfNeeded(4000UL);
  } else {
    if (inNav) navDirty = true;
    else { riderPrevF = -1; riderPrevZ = -2; catForce = true; }
  }
}

// 没换成：回到原页面
void slideCancel() {
  sliding = false; dragging = false;
  slideRelease();
  renderPage(page, wxDetail);
  if (page == 2) musicDirty = true;
  else if (page == 1) wxDirty = (wxDrawnSeq != wxDataSeq);
  else if (inNav) navDirty = true;
  else { onWaitScreen = true; catForce = true; }
  needFlush = true;
}

// 从 p0 顺势滑到 p1（先快后慢）；ms = 时长
void slideAnimate(float p0, float p1, int ms) {
  unsigned long t0 = millis();
  for (;;) {
    float t = (millis() - t0) / (float)ms;
    if (t >= 1) break;
    float e = 1 - (1 - t) * (1 - t) * (1 - t);         // ease-out
    slideCompose((int)(p0 + (p1 - p0) * e));
  }
  slideCompose((int)p1);
}

// 触摸向量统一换算：先修正芯片坐标的镜像，再按刷屏的逆旋转映射到画布。
// 位移和相对屏幕中心的点都使用这一个函数，避免旋转后点按与手势方向不一致。
void touchVectorToCanvas(float &dx, float &dy) {
  if (TOUCH_FLIP_X) dx = -dx;
  if (TOUCH_FLIP_Y) dy = -dy;
  float ox = dx, oy = dy;
  if (rotFree) { dx = ox * rotCosF + oy * rotSinF; dy = -ox * rotSinF + oy * rotCosF; }
  else if (screenRot == 1) { dx = oy; dy = -ox; }
  else if (screenRot == 2) { dx = -ox; dy = -oy; }
  else if (screenRot == 3) { dx = -oy; dy = ox; }
}

// 手指在拖：(dx, dy) = 从按下到现在的位移
void dragMove(int dx, int dy, unsigned long now) {
  float vx = dx, vy = dy;
  touchVectorToCanvas(vx, vy);
  dx = (int)lroundf(vx); dy = (int)lroundf(vy);
  // 导航地图页上下滑动调节比例尺：上滑放大（视野变小）、下滑缩小（视野变大），每 36px 步进 75m
  if (page == 0 && !dragging && inNav && !navWaiting && !navArrivedHold && mapOn) {
    if (navZoomDrag) {
      int delta = dy - navZoomLastY;
      while (delta <= -36) { navZoomStep(true); navZoomLastY -= 36; delta += 36; }
      while (delta >= 36)  { navZoomStep(false); navZoomLastY += 36; delta -= 36; }
      return;
    }
    if (abs(dy) >= 28 && abs(dy) > abs(dx) * 4 / 3) {
      navZoomDrag = true;
      navZoomLastY = dy;
      navZoomStep(dy < 0);
      return;
    }
  }
  // 音乐页上下滑动调节音量：每滑 36px 步进一格（上滑音量+，下滑音量-）
  if (page == 2 && !dragging) {
    if (musicVolDrag) {
      int delta = dy - musicVolLastY;
      while (delta <= -36) { musicVolumeStep(true); musicVolLastY -= 36; delta += 36; }
      while (delta >= 36)  { musicVolumeStep(false); musicVolLastY += 36; delta -= 36; }
      return;
    }
    if (abs(dy) >= 28 && abs(dy) > abs(dx) * 4 / 3) {
      musicVolDrag = true;
      musicVolLastY = dy;
      if (musicPressed >= 0) { musicPressed = -1; musicDirty = true; }
      musicVolumeStep(dy < 0);
      return;
    }
  }
  if (!dragging) {
    int threshold = (page == 2 && abs(dy) > abs(dx)) ? 36 : DRAG_START;
    if (abs(dx) < threshold && abs(dy) < threshold) return;
    dragHoriz = abs(dx) >= abs(dy);
    int d = dragHoriz ? dx : dy;
    dragSign = d > 0 ? 1 : -1;
    const auto next = FixedPageLayout::move(page, wxDetail, dragHoriz, dragSign);
    if (!next.allowed) return;
    dragTarget = next.page; dragWeatherDetail = next.detail;
    unsigned long prepStart = now;
    if (!slidePrepare(dragTarget, dragWeatherDetail)) {
      // PSRAM 正在加载大尺寸楼块底图时的无动画直切兜底，保证绝不卡死滑不动
      page = dragTarget;
      if (page == 1) wxDetail = dragWeatherDetail;
      pageAt = millis();
      renderPage(page, wxDetail);
      if (page == 2) { onWaitScreen = false; musicDirty = true; pendingEvt = "T,M,Q"; }
      else if (page == 1) { onWaitScreen = false; wxDirty = (wxDrawnSeq != wxDataSeq); requestWeatherIfNeeded(4000UL); }
      else if (inNav) navDirty = true;
      else { riderPrevF = -1; riderPrevZ = -2; catForce = true; }
      needFlush = true;
      touchEat = true;
      return;
    }
    dragging = true;
    int16_t rx[5] = {0}, ry[5] = {0};
    if (readTouchPoint(rx, ry) > 0) {
      touchX1 = rx[0]; touchY1 = ry[0];
      touchLastSeen = millis();
      float nvx = touchX1 - touchX0, nvy = touchY1 - touchY0;
      touchVectorToCanvas(nvx, nvy);
      dx = (int)lroundf(nvx); dy = (int)lroundf(nvy);
    }
    float pInit = fmaxf(0.0f, (float)((dragHoriz ? dx : dy) * dragSign));
    float dtPrep = fmaxf(12.0f, (float)(millis() - prepStart));
    dragP = pInit;
    dragV = fminf(1.5f, pInit / dtPrep);
    dragT = millis();
    slideCompose((int)pInit);
    return;
  }
  float p = (dragHoriz ? dx : dy) * dragSign;
  if (p < 0) p = 0;
  float dt = now - dragT;
  if (dt > 0) dragV = dragV * 0.5f + ((p - dragP) / dt) * 0.5f;
  dragP = p; dragT = now;
  slideCompose((int)p);
}

// 松手：拖过 30% 或者往前甩出去 → 顺势滑完；否则弹回
void dragEnd() {
  musicVolDrag = false;
  navZoomDrag = false;
  if (!dragging) return;
  int full = dragHoriz ? LCD_WIDTH : LCD_HEIGHT;
  bool go = dragP > full * 0.25f || (dragV > 0.25f && dragP >= DRAG_START);
  if (dragV < -0.35f) go = false;                       // 往回甩：取消
  float target = go ? full : 0;
  float left = fabsf(target - dragP);
  int ms = 140 + (int)(260 * left / full);
  if (go && dragV > 0.5f) ms = max(140, (int)(ms * 0.75f));   // 甩得快就滑得快
  slideAnimate(dragP, target, ms);
  if (go) slideCommit(); else slideCancel();
}

// 来电等情况：直接放弃拖动
void dragAbort() {
  musicVolDrag = false;
  navZoomDrag = false;
  if (!dragging) return;
  sliding = false; dragging = false;
  slideRelease();
  if (page == 2) musicDirty = true; else if (page == 1) wxDirty = true; else if (inNav) navDirty = true;
}

// 将触摸点换算到画布坐标，按钮使用与黑胶磨砂控制一致的点按范围。
int musicButtonAt(int x, int y) {
  float dx = x - CX, dy = y - CX;
  touchVectorToCanvas(dx, dy);
  x = lroundf(CX + dx); y = lroundf(CX + dy);
  return musicCanvasButtonAt(x, y);
}

void musicTap(int x, int y) {
  if (dragging || musicVolDrag || page != 2 || callOn || pairOn || !bleConnected || !bleAuthed) return;
  int button = musicButtonAt(x, y);
  if (hidMusicMode) {
    if (button < 0 || button > 2) return;
    bool hidReady = hidMediaReady();
    if (!hidReady && !appleMedia.controlReady(button)) { musicAck = 7; musicAckUntil = millis() + 2500; musicDirty = true; return; }
    if (hidTapAt && millis() - hidTapAt < 120) return;
    hidTapAt = millis();
    if (!hidReady) {
      musicAck = appleMedia.control(button) ? 11 : 10; musicAckUntil = millis() + 2500; musicDirty = true; return;
    }
    if (!hidPulses.enqueue(button)) { musicAck = 8; musicAckUntil = millis() + 2500; musicDirty = true; }
    return;
  }
  if (button == 3) {
    if (!musicHave) return;
    uint32_t now = millis();
    if (now - musicFavoriteTapAt < 500) return;
    musicFavoriteTapAt = now;
    pendingEvt = "T,M,F,1";
    musicFavoriteNoticeUntil = now + 2500;
    musicDirty = true;
    return;
  }
  if (button < 0 || !musicHave) {
    pendingEvt = String("T,M,H,") + x + "," + y + "," + button;
    return;
  }
  pendingEvt = String("T,M,") + (button == 0 ? "P" : button == 1 ? "T" : "N") + "," + x + "," + y + "," + button;
  musicAck = 1; musicAckUntil = millis() + 2500; musicDirty = true;
}

// 天气列共享请求和数据；保持用户手动选中的页面。
void weatherTick() {
  if (callOn || pairOn || sliding) return;
  if (!wxHave) {
    // 尚未拿到天气前在后台也主动保底预拉取，确保用户一划到天气页即有内容
    requestWeatherIfNeeded(page == 1 ? 5000UL : 60000UL);
  }
  if (page != 1) return;
  if (wxHave && bleConnected && bleAuthed && millis() - wxAt > 15UL * 60 * 1000) {
    requestWeatherIfNeeded(30000UL);
  }
  if (wxDirty || wxDrawnSeq != wxDataSeq) { wxDirty = false; drawWeather(); }
}

void drawStaleOverlay() {
  drawRedRing();
  printCentered("NO DATA", CX, 412, 3, C_RED);
  needFlush = true;
}

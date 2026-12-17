#pragma once
#include <atomic>
// 双核动态行块渲染调度。由 MotoNav.ino 按依赖顺序包含，仅编译一次。
// ---- v5.7+ 动态领行（每次 9 行）：Core 0 若在忙推屏/蓝牙，Core 1 自动多画，不互相空等 ----
TaskHandle_t helperTask = nullptr;
SemaphoreHandle_t helpGo = nullptr, helpDone = nullptr;
void (*volatile helpFn)(int y0, int y1, int step) = nullptr;
volatile int helpY1 = 0;
std::atomic<int> helpCursor{0};

void helperLoop(void *) {
  for (;;) {
    xSemaphoreTake(helpGo, portMAX_DELAY);
    void (*fn)(int, int, int) = helpFn;
    int endY = helpY1;
    if (fn) {
      for (;;) {
        int s = helpCursor.fetch_add(9, std::memory_order_relaxed);
        if (s >= endY) break;
        int e = s + 9;
        if (e > endY) e = endY;
        fn(s, e, 1);
      }
    }
    xSemaphoreGive(helpDone);
  }
}

void helperInit() {
  helpGo = xSemaphoreCreateBinary();
  helpDone = xSemaphoreCreateBinary();
  // 推屏等待同步信号或 DMA 时，仍可用这个核心绘制下一帧。
  if (xTaskCreatePinnedToCore(helperLoop, "help", 6144, nullptr, 3, &helperTask, 0) != pdPASS) helperTask = nullptr;
}

void parallelRows(void (*fn)(int, int, int), int y0, int y1) {
  if (!helperTask) { fn(y0, y1, 1); return; }
  helpFn = fn;
  helpY1 = y1;
  helpCursor.store(y0, std::memory_order_release);
  xSemaphoreGive(helpGo);
  for (;;) {
    int s = helpCursor.fetch_add(9, std::memory_order_relaxed);
    if (s >= y1) break;
    int e = s + 9;
    if (e > y1) e = y1;
    fn(s, e, 1);
  }
  xSemaphoreTake(helpDone, portMAX_DELAY);
}

// v2.5 画图片地图：屏幕上每个像素反算到地图图片上的位置，取颜色（只画圆环以内）

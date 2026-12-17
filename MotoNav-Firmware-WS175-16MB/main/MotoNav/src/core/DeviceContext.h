#pragma once
// 纯 HUD 固件共享上下文。
// 只保留：屏幕/画布、BLE 配对、导航状态、文字位图槽、HUD 布局常量。
#include "Arduino_GFX_Library.h"
#include "../../pin_config.h"
#include <Wire.h>
#include <Preferences.h>
#include <esp_mac.h>
#include <esp_system.h>
#include <cmath>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include <BLESecurity.h>
#if defined(CONFIG_NIMBLE_ENABLED)
#include "host/ble_gap.h"
#include "host/ble_store.h"
#endif
#include "../../ScreenRotationCommand.h"
#include "../../TripProgress.h"

// ===== 屏幕（466x466 圆形 AMOLED）=====
Arduino_DataBus *bus = new Arduino_ESP32QSPI(
  LCD_CS, LCD_SCLK, LCD_SDIO0, LCD_SDIO1, LCD_SDIO2, LCD_SDIO3, true);
Arduino_CO5300 *panel = new Arduino_CO5300(
  bus, LCD_RESET, 0, LCD_WIDTH, LCD_HEIGHT, 6, 0, 0, 0);

#include "../graphics/SmoothFont.h"
class SwapCanvas : public Arduino_Canvas {
public:
  SwapCanvas(int16_t w, int16_t h, Arduino_G *out) : Arduino_Canvas(w, h, out) {}
  void setFramebuffer(uint16_t *f) { _framebuffer = f; }
  size_t write(uint8_t c) override {
    if (c == '\r') return 1;
    if (c == '\n') {
      _utf8Len = 0;
      cursor_x = 0;
      cursor_y += SmoothFont::lineHeight(textsize_x);
      return 1;
    }
    uint16_t cp = 0;
    if (c < 0x80) {
      _utf8Len = 0;
      cp = c;
    } else if ((c & 0xE0) == 0xC0) {
      _utf8Buf[0] = c; _utf8Len = 1; _utf8Need = 2; return 1;
    } else if ((c & 0xF0) == 0xE0) {
      _utf8Buf[0] = c; _utf8Len = 1; _utf8Need = 3; return 1;
    } else if ((c & 0xC0) == 0x80 && _utf8Len > 0 && _utf8Len < 3) {
      _utf8Buf[_utf8Len++] = c;
      if (_utf8Len < _utf8Need) return 1;
      if (_utf8Need == 2) cp = ((uint16_t)(_utf8Buf[0] & 0x1F) << 6) | (_utf8Buf[1] & 0x3F);
      else cp = ((uint16_t)(_utf8Buf[0] & 0x0F) << 12) | ((uint16_t)(_utf8Buf[1] & 0x3F) << 6) | (_utf8Buf[2] & 0x3F);
      _utf8Len = 0;
    } else {
      _utf8Len = 0;
      return 1;
    }
    if (cp) cursor_x += SmoothFont::drawCodepoint(_framebuffer, _width, _height, cursor_x, cursor_y, cp, textsize_x, textcolor);
    return 1;
  }
private:
  uint8_t _utf8Buf[3] = {0, 0, 0};
  uint8_t _utf8Len = 0;
  uint8_t _utf8Need = 0;
};
SwapCanvas *gfx = new SwapCanvas(LCD_WIDTH, LCD_HEIGHT, panel);
bool needFlush = false;
bool frameIsMap = false;
constexpr int qspiMHz = 80;
bool fastFlushOn = true;
bool screenAsleep = false;
// 仅用于保留旧待机页函数签名；纯 HUD 只有 page == 0。
bool musicDirty = false, wxDirty = false;

// ===== 颜色（RGB565）=====
#define C_BLACK   0x0000
#define C_WHITE   0xFFFF
#define C_GREEN   0x07E0
#define C_GREY    0x7BEF
#define C_CYAN    0x07FF
#define C_RED     0xF800
#define C_DIM     0x6B4D
#define C_TRACK   0x2945
#define C_YELLOW  0xF623
#define C_ORANGE  0xFBC3
#define C_SEP     0x31A6
#define C_SIGNRED 0xE104

// ===== 几何与布局 =====
#define CX 233
#define RING_R 222
#define SPEED_Y      50
#define ICON_CY      188
#define ICON_CY_LANE 172
#define ICON_TOP     120
#define ICON_MAX_W   250
#define LANES_Y      238
#define DIST_Y       270
#define DIST_Y_LANE  278
#define ROAD_Y       334
#define ROAD_Y_LANE  334
#define BOTTOM_Y     372
#define TEXT_R       200

// ===== BLE GATT：和 HUD App 保持一致 =====
#define DEVICE_NAME  "MotoNav"
String bleName = DEVICE_NAME;
#define SERVICE_UUID "6e400001-b5a3-f393-e0a9-e50e24dcca9e"
#define RX_UUID      "6e400002-b5a3-f393-e0a9-e50e24dcca9e"
#define TX_UUID      "6e400003-b5a3-f393-e0a9-e50e24dcca9e"
BLECharacteristic *txChar = nullptr;
volatile bool bleConnected = false;
volatile bool bleAuthed = false;
volatile uint16_t bleConnHandle = 0xFFFF;
volatile unsigned long bleConnAt = 0, bleAuthAt = 0;
volatile uint32_t pairCode = 0;
volatile bool pairReq = false, pairLocked = false, pairDone = false, pairOk = false;
int authNotifies = 0;
#define PAIR_WINDOW_MS  120000UL
#define AUTH_TIMEOUT_MS 60000UL

// 连接代次：断开/重连后自动清掉事故、区间测速等一次性提示
volatile uint32_t mediaConnectionEpoch = 0;

// 发给手机的轻量通知
String pendingEvt = "";
String pendingBat = "";
bool pendingBuildingCapability = false;

// ===== BLE 接收队列 =====
#define RXQ_SLOTS 48
#define RXQ_MAX   512
struct RxMsg { uint16_t len; uint8_t data[RXQ_MAX]; };
RxMsg rxq[RXQ_SLOTS];
volatile int rxHead = 0, rxTail = 0;
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

// ===== 导航与行车状态 =====
bool shownConn = false;
bool inNav = false;
bool navWaiting = false;
bool navArrivedHold = false;
String navDir = "";
int navDist = 0;
float navAngle = NAN;
unsigned long lastRxMs = 0;
bool staleShown = false;
bool navDirty = false;
int speedKmh = -1;
int camLimit = 0, camDist = 0;
bool hasCam = false;
int laneN = 0;
uint8_t laneBg[8], laneFr[8];
bool tripOn = false;
bool cruiseOn = false;
int tripRemainM = 0, tripEta = 0, tripLights = 0;
int lightDist = -1;
bool progOn = true;
long progDone = 0;
int progLastRm = -1;
unsigned long progLastAt = 0;
TripProgress tripProgress;
#define progReset() do { progDone = 0; progLastRm = -1; progLastAt = 0; tripProgress.reset(); } while (0)

// ===== 手机渲染好的路名 / 底部信息位图 =====
#define IMG_SLOTS 2
#define IMG_MAX   8192
struct TextImg {
  uint8_t *show;
  uint16_t showW; uint8_t showH;
  uint8_t *recv;
  int recvId; uint16_t recvW; uint8_t recvH; uint8_t recvParts; uint64_t recvMask;
};
TextImg imgs[IMG_SLOTS];
static inline bool buttonOverlayActive() { return false; }

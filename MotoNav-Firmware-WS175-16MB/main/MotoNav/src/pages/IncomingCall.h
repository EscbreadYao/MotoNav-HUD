#pragma once
// 触摸初始化与来电页面。由 MotoNav.ino 按依赖顺序包含，仅编译一次。
// ================= v5.1 来电显示 =================
// 手机来电时整屏显示：上面 “INCOMING CALL”，中间绿色电话图标带往外扩散的波纹，下面是名字（手机渲染好的
// 文字图片，图片栏 2）和号码；接听或挂断后回到原来的画面（地图 / 大箭头 / 首页）
bool callOn = false;
uint8_t callState = 0;               // 0 = 无, 1 = 响铃中, 2 = 通话中
bool callFromAncs = false;           // true = iOS ANCS 原生来电/微信CallKit
String callNum = "";
unsigned long callAt = 0, callSeenAt = 0;

// 骑行来电交互：短按(80~600ms松手)接听 "T,A"；长按(1000ms蓄满红环)拒接/挂断 "T,H"
#define HOLD_HANGUP_MS 1000
TouchDrvCST92xx touch;
bool touchOK = false;
unsigned long touchHoldAt = 0, touchLastSeen = 0;
float touchHold = 0;                 // 0~1 长按挂断进度
bool callAnswerSent = false;
bool callHangupSent = false;
unsigned long callAnswerAt = 0;
String pendingProf = "";             // v5.8 分步用时
String pendingEvt = "";              // 待发给手机的触摸事件

// v5.3 触摸芯片一有动静就拉低中断脚；平时只看这个标记，不用一直读 I2C
volatile bool touchIrq = false;
void IRAM_ATTR onTouchIrq() { touchIrq = true; }

bool touchIsCst820 = false;
bool cst820FullRange = false;

static void cst820WriteReg(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(0x15);
  Wire.write(reg);
  Wire.write(val);
  Wire.endTransmission();
}

static uint8_t readCst820Point(int16_t *x, int16_t *y) {
  Wire.beginTransmission(0x15);
  Wire.write(0x02);
  if (Wire.endTransmission(false) != 0) return 0;
  if (Wire.requestFrom((uint8_t)0x15, (uint8_t)5) != 5) return 0;
  uint8_t fingers = Wire.read();
  uint8_t xh = Wire.read(), xl = Wire.read();
  uint8_t yh = Wire.read(), yl = Wire.read();
  if (fingers == 0 || fingers > 2) return 0;
  int rx = (((int)(xh & 0x0F)) << 8) | xl;
  int ry = (((int)(yh & 0x0F)) << 8) | yl;
  if (rx > 240 || ry > 240) cst820FullRange = true;
  // M5StopWatch CST820B reports 0..233 -> scale x2 to 0..466 (auto-fallback if firmware reports 0..466)
  int sx = cst820FullRange ? rx : rx * 2;
  int sy = cst820FullRange ? ry : ry * 2;
  x[0] = (int16_t)constrain(sx, 0, LCD_WIDTH - 1);
  y[0] = (int16_t)constrain(sy, 0, LCD_HEIGHT - 1);
  return 1;
}

static uint8_t readTouchPoint(int16_t *x, int16_t *y) {
  uint8_t n = touchIsCst820 ? readCst820Point(x, y) : touch.getPoint(x, y, 1);
  if (n > 0) {
    x[0] = (int16_t)constrain(x[0], 0, LCD_WIDTH - 1);
    y[0] = (int16_t)constrain(y[0], 0, LCD_HEIGHT - 1);
  }
  return n;
}

void touchInit() {
  pinMode(TP_INT, INPUT_PULLUP);
  if (TP_RESET >= 0) {
    pinMode(TP_RESET, OUTPUT);
    digitalWrite(TP_RESET, LOW);
    delay(10);
    digitalWrite(TP_RESET, HIGH);
    delay(50);
  }
  bool found820 = false, found9217 = false;
  for (int retry = 0; retry < 8 && !found820 && !found9217; retry++) {
    if (retry) delay(10);
    Wire.beginTransmission(0x5A);
    if (Wire.endTransmission() == 0) { found9217 = true; break; }
    Wire.beginTransmission(0x15);
    if (Wire.endTransmission() == 0) { found820 = true; break; }
  }
  if (found9217 || !found820) {
    touch.setPins(TP_RESET, TP_INT);
    touchOK = touch.begin(Wire, 0x5A, IIC_SDA, IIC_SCL);
    touchIsCst820 = false;
  } else {
    touchIsCst820 = true;
    touchOK = true;
    cst820WriteReg(0x00, 0x00);
    cst820WriteReg(0xFA, 0x20);
    cst820WriteReg(0xED, 20);
    cst820WriteReg(0xFE, 0x01);
  }
  Serial.printf("touch init: %s (%s)\n", touchOK ? "ok" : "fail", touchIsCst820 ? "CST820@0x15" : "CST9217@0x5A");
  if (touchOK) attachInterrupt(TP_INT, onTouchIrq, FALLING);
}

bool touchDown = false;
int16_t touchX0 = 0, touchY0 = 0, touchX1 = 0, touchY1 = 0;
void dragMove(int dx, int dy, unsigned long now);   // v5.5 跟手换页
int musicButtonAt(int x, int y);
void musicTap(int x, int y);
extern bool screenAsleep;
extern bool mapOn;
void dragEnd();
void dragAbort();

// 读触摸：按下 → 报坐标；来电时按住够久 → 接听；拖动 → 跟手换页（v5.5）
// 手指离开超过 0.15 秒才算松开（防止读数偶尔丢一下）
void touchPoll() {
  static unsigned long lastPoll = 0;
  unsigned long now = millis();
  if (!touchOK || screenAsleep) return;
  if (!touchIrq && digitalRead(TP_INT) != LOW && !touchDown && !callOn) return;
  if (now - lastPoll < (touchDown ? 4 : 12)) return;
  lastPoll = now;
  touchIrq = false;
  if (callAnswerSent && now - callAnswerAt > 4000) callAnswerSent = false;
  if (callHangupSent && now - callAnswerAt > 3000) callHangupSent = false;
  int16_t x[5] = {0}, y[5] = {0};
  uint8_t n = readTouchPoint(x, y);
  if (musicSpecialTouch(n > 0, n > 0 ? x[0] : touchX1, n > 0 ? y[0] : touchY1, now)) return;
  if (n > 0) {
    if (!touchDown) {
      touchDown = true;
      touchHoldAt = now;
      touchX0 = touchX1 = x[0]; touchY0 = touchY1 = y[0];
      pendingEvt = "T,P," + String(x[0]) + "," + String(y[0]);
      if (page == 2 && !callOn && !pairOn) { musicPressed = musicButtonAt(x[0], y[0]); musicDirty = true; }
      if (fxOn && !callOn) { stopArriveFx(); touchEat = true; }          // v7.1 点一下结束到达特效
    }
    touchX1 = x[0]; touchY1 = y[0];
    touchLastSeen = now;
    if (callOn || pairOn || touchEat || fxOn) dragAbort();
    else dragMove(touchX1 - touchX0, touchY1 - touchY0, now);
  } else if (touchDown && now - touchLastSeen > 80) {
    unsigned long pressDuration = now - touchHoldAt;
    touchDown = false;
    touchHoldAt = 0;
    if (callOn) {
      int moveX = abs(touchX1 - touchX0), moveY = abs(touchY1 - touchY0);
      if (callState == 1 && !callAnswerSent && !callHangupSent &&
          pressDuration >= 80 && pressDuration <= 600 && moveX < 45 && moveY < 45) {
        // 来电响铃时：短按松手 -> 接听
        callAnswerSent = true;
        callAnswerAt = now;
        if (callFromAncs) appleAncs.answer();
        else pendingEvt = "T,A";
      } else if (callState == 2 && moveX >= 60 && moveX > moveY) {
        // 通话中：左右滑动收起来电浮层，回到导航地图
        callOn = false;
        navDirty = true;
      }
      touchHold = 0;
      dragAbort();
    } else if (pairOn || touchEat || fxOn) dragAbort();
    else {
      if (page==0 && navArrivedHold && abs(touchX1-touchX0)<36 && abs(touchY1-touchY0)<36) {
        resetNavState();drawWaiting(bleConnected && bleAuthed ? WAIT_READY : WAIT_NOLINK);
      } else if (page == 0 && !navArrivedHold && mapOn && abs(touchX1 - touchX0) < 36 && abs(touchY1 - touchY0) < 36) {
        extern bool navZoomDrag;
        if (!navZoomDrag) {
        static unsigned long navLastTapAt = 0;
        static int16_t navLastTapX = 0, navLastTapY = 0;
        if (navLastTapAt && (now - navLastTapAt) <= 450 &&
            abs(touchX0 - navLastTapX) < 60 && abs(touchY0 - navLastTapY) < 60) {
          navLastTapAt = 0;
          navZoomReset();
        } else {
          navLastTapAt = now;
          navLastTapX = touchX0;
          navLastTapY = touchY0;
        }
        }
      }
      if (page == 2 && abs(touchX1 - touchX0) < 36 && abs(touchY1 - touchY0) < 36) musicTap(touchX0, touchY0);
      if (page == 1 && abs(touchX1 - touchX0) < 36 && abs(touchY1 - touchY0) < 36) weatherTap();
      dragEnd();
    }
    touchEat = false;
    if (musicPressed >= 0) { musicPressed = -1; musicDirty = true; }
  }
  // 来电/通话中：长按 1 秒不动 -> 蓄满红环 -> 拒接/挂断
  bool still = abs(touchX1 - touchX0) < 60 && abs(touchY1 - touchY0) < 60;
  touchHold = (callOn && touchDown && still && !callHangupSent)
      ? min(1.0f, (now - touchHoldAt) / (float)HOLD_HANGUP_MS) : 0;
  if (touchHold >= 1.0f && !callHangupSent) {
    callHangupSent = true;
    callAnswerAt = now;
    touchHold = 0;
    if (callFromAncs) appleAncs.hangup();
    else pendingEvt = "T,H";
  }
}

// 电话听筒：一段拱形的圆点串当手柄，两头各一个大点当听筒和话筒，整体斜过来（常见的电话图标）
void drawHandset(float cx, float cy, float r, uint16_t c) {
  const float ROT = -35 * PI / 180, cr = cosf(ROT), sr = sinf(ROT);
  auto dot = [&](float x, float y, float rr) {
    aaDisc(cx + x * cr - y * sr, cy + x * sr + y * cr, rr, c);
  };
  for (int a = 25; a <= 155; a += 5) {
    float rad = a * PI / 180;
    dot(cosf(rad) * r, -sinf(rad) * r * 0.55f + r * 0.25f, r * 0.22f);
  }
  for (int k = 0; k < 2; k++) {
    float rad = (k ? 155 : 25) * PI / 180;
    dot(cosf(rad) * r + (k ? -1 : 1) * r * 0.04f, -sinf(rad) * r * 0.55f + r * 0.25f + r * 0.21f, r * 0.32f);
  }
}

void drawCallScreen() {
  onWaitScreen = false;
  frameIsMap = false;
  gfx->fillScreen(C_BLACK);
  unsigned long t = millis() - callAt;
  const float icy = 168;
  bool inCall = (callState == 2);
  // 响铃时往外扩散两圈绿波纹；长按挂断时变红
  uint16_t ringCol = (touchHold > 0.15f || callHangupSent) ? C_RED : C_GREEN;
  if (!inCall) {
    for (int k = 0; k < 2; k++) {
      float ph = fmodf(t / 1400.0f + k * 0.5f, 1.0f);
      float r = 52 + ph * 110;
      uint16_t c = blend565(ringCol, C_BLACK, (int)(ph * 255));
      for (int w = 0; w < 3; w++) gfx->drawCircle(CX, (int)icy, (int)r + w, c);
    }
  }
  aaDisc(CX, icy, 50, (touchHold > 0.15f || callHangupSent) ? 0x6000 : 0x2DC6);
  aaDisc(CX, icy, 46, ringCol);
  float wob = inCall ? 0.0f : (((t / 120) % 4 < 2) ? -2.5f : 2.5f);
  drawHandset(CX + wob, icy, 26, C_WHITE);
  if (inCall) printCentered("IN CALL", CX, 58, 2, C_GREEN);
  else printCentered(callFromAncs ? "iOS CALL" : "INCOMING CALL", CX, 58, 2, C_GREEN);

  bool hasName = imgs[2].show && imgs[2].showW > 0;
  if (hasName) {
    drawTextImg(2, 252, 0xFF);
    if (callNum.length()) printCentered(callNum, CX, 318, 2, C_GREY);
  } else if (callNum.length()) {
    printCentered(callNum, CX, 262, callNum.length() > 12 ? 3 : 4, C_WHITE);
  } else {
    printCentered("UNKNOWN", CX, 262, 4, C_WHITE);
  }

  // 底部骑行操作提示 + 长按挂断红色进度外环
  if (touchOK) {
    if (callHangupSent) printCentered("HANGING UP...", CX, 386, 2, C_RED);
    else if (callAnswerSent) printCentered("ANSWERING...", CX, 386, 2, C_GREEN);
    else if (inCall) {
      printCentered("HOLD 1S TO HANG UP", CX, 376, 2, C_ORANGE);
      printCentered("SWIPE FOR MAP", CX, 404, 2, C_GREY);
    } else {
      printCentered("TAP: ANSWER", CX, 374, 2, C_GREEN);
      printCentered("HOLD 1S: REJECT", CX, 402, 2, C_RED);
    }
    if (touchHold > 0.08f && !callHangupSent) {
      int steps = (int)(touchHold * 72);
      for (int k = 0; k <= steps; k++) {
        float a = k * 5 * PI / 180;
        aaDisc(CX + sinf(a) * 64, icy - cosf(a) * 64, 5, C_RED);
      }
    }
  }
  needFlush = true;
}

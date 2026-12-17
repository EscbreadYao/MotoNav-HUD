// MotoNav HUD —— 彻底纯 HUD 固件入口。
// 保留：BLE 配对、大箭头导航、车道/进度环、路名与底部文字图片、待机表盘、电量。
// 移除：底图/主题、地图包接收、音乐/歌词/封面、天气、来电/ANCS、OTA、USB 投屏。
#include "src/core/FirmwareConfig.h"
#include <Arduino.h>
#include "src/core/DeviceContext.h"
#include "src/core/FunctionDeclarations.h"
#include "src/map/MapState.h"
#include "src/display/DisplayPipeline.h"
#include "src/graphics/VectorDrawing.h"
#include "src/graphics/ProgressRings.h"
#include "src/power/Battery.h"
#include "src/power/BatteryPolling.h"
#include "src/graphics/StatusWidgets.h"
#include "src/graphics/LaneDrawing.h"
#include "src/graphics/TextBitmaps.h"
#include "src/graphics/NavHints.h"
#include "src/pages/HomePage.h"
#include "src/pages/PairingPage.h"
#include "AccidentAlert.h"
#include "SectionSpeed.h"
#include "src/pages/NavigationPage.h"
#include "src/connectivity/Bluetooth.h"
#include "src/connectivity/DeviceName.h"
#include "src/connectivity/Notifications.h"
#include "src/protocol/TextBitmapReceiver.h"
#include "src/protocol/CommandReceiver.h"

void setup() {
  makeBleName();
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);
  Serial.printf("MotoNav HUD pure firmware %s\n", FW_VERSION);
  Serial.printf("Reset reason=%d, sleep wake=%d\n", (int)esp_reset_reason(),
                (int)esp_sleep_get_wakeup_cause());

  Wire.begin(IIC_SDA, IIC_SCL);
  batInit();

  {
    Preferences pr;
    pr.begin("motonav", true);
    screenRot = pr.getInt("rot", 0) & 3;
    fastFlushOn = pr.getBool("fastf", true);
    int rotd = pr.getInt("rotd", screenRot * 90);
    pr.end();
    setScreenDeg(rotd, false);
  }

  if (!gfx->begin(qspiMHz * 1000000)) Serial.println("gfx->begin() failed!");
  panel->setBrightness(255);

  iconBuf = (uint16_t *)ps_malloc(ICON_BUF_W * ICON_BUF_H * 2);
  iconSlots[0].buf = iconBuf;
  iconSlots[1].buf = (uint16_t *)ps_malloc(ICON_BUF_W * ICON_BUF_H * 2);
  buildRingLut();

  for (int i = 0; i < IMG_SLOTS; ++i) {
    imgs[i].show = (uint8_t *)ps_malloc(IMG_MAX);
    imgs[i].recv = (uint8_t *)ps_malloc(IMG_MAX);
    imgs[i].showW = 0; imgs[i].showH = 0; imgs[i].recvId = -1;
  }

  gfx->fillScreen(C_BLACK);
  gfx->flush();
  initRotSpan();
  initDoubleBuffer();
  drawWaiting(WAIT_NOLINK);
  flushSync();
  needFlush = false;

  BLEDevice::init(bleName);
  BLEDevice::setMTU(517);
#if defined(CONFIG_NIMBLE_ENABLED)
  ble_gap_set_prefered_default_le_phy(BLE_GAP_LE_PHY_1M_MASK | BLE_GAP_LE_PHY_2M_MASK,
                                      BLE_GAP_LE_PHY_1M_MASK | BLE_GAP_LE_PHY_2M_MASK);
  ble_gap_write_sugg_def_data_len(251, 2120);
#endif

  BLESecurity *sec = new BLESecurity();
  sec->setCapability(ESP_IO_CAP_OUT);
  sec->setAuthenticationMode(true, true, true);
  sec->setPassKey(false);
  sec->regenPassKeyOnConnect(true);
  BLEDevice::setSecurityCallbacks(new SecCB());

  BLEServer *server = BLEDevice::createServer();
  server->setCallbacks(new ServerCB());
  BLEService *svc = server->createService(SERVICE_UUID);
  BLECharacteristic *rx = svc->createCharacteristic(
    RX_UUID, BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR
#if defined(CONFIG_NIMBLE_ENABLED)
             | BLECharacteristic::PROPERTY_WRITE_ENC | BLECharacteristic::PROPERTY_WRITE_AUTHEN
#endif
  );
  rx->setCallbacks(new RxCB());
  txChar = svc->createCharacteristic(TX_UUID, BLECharacteristic::PROPERTY_NOTIFY);
  txChar->addDescriptor(new BLE2902());
  svc->start();

  BLEAdvertising *adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(SERVICE_UUID);
  adv->setScanResponse(true);
  adv->setMinInterval(0x20);
  adv->setMaxInterval(0x40);
  BLEDevice::startAdvertising();

  Serial.printf("BLE name=%s, PSRAM free=%u\n", bleName.c_str(), (unsigned)ESP.getFreePsram());
  Serial.println("MotoNav HUD ready");
}

void loop() {
  const uint32_t now = millis();
  homeClock.tick(now);

#if defined(CONFIG_NIMBLE_ENABLED)
  if (bleConnected && !bleAuthed && bleConnHandle != 0xFFFF && now - bleConnAt > AUTH_TIMEOUT_MS) {
    ble_gap_terminate(bleConnHandle, BLE_ERR_REM_USER_CONN_TERM);
    bleConnAt = now;
  }
#endif

  bool conn = bleConnected && bleAuthed;
  if (conn != shownConn) {
    bool wasNav = inNav;
    shownConn = conn;
    if (conn) {
      lastRxMs = now;
      drawWaiting(WAIT_READY);
    } else {
      resetNavState();
      drawWaiting(wasNav ? WAIT_LOST : WAIT_NOLINK);
    }
    needFlush = true;
  }

  static RxMsg local;
  for (int i = 0; i < 30; ++i) {
    bool got = false;
    portENTER_CRITICAL(&mux);
    if (rxTail != rxHead) {
      local.len = rxq[rxTail].len;
      memcpy(local.data, rxq[rxTail].data, local.len);
      rxTail = (rxTail + 1) % RXQ_SLOTS;
      got = true;
    }
    portEXIT_CRITICAL(&mux);
    if (!got) break;
    handleMessage(local.data, local.len);
  }

  sendPendingAck();
  expireSectionSpeed();
  animateRing();

  // 行程环在 HUD 大箭头模式下连续推进
  static unsigned long tripDrawAt = 0;
  static float tripDrawValue = -1;
  float tripValue = tripFrac();
  if (inNav && progOn && tripOn && !ringActive && !staleShown &&
      tripValue >= 0 && tripValue != tripDrawValue && now - tripDrawAt >= 33) {
    tripDrawAt = now; tripDrawValue = tripValue; navDirty = true;
  }
  if (tripValue < 0) tripDrawValue = -1;

  static uint32_t batSlowPollAt = 0;
  if (now - batSlowPollAt >= 500) { batSlowPollAt = now; batPoll(); }
  saveRotIfDue();

  if (pairReq) {
    pairReq = false;
    pairOn = true;
    pairShowAt = now;
    drawPairScreen();
    needFlush = true;
  }
  if (pairOn && (pairDone || now - pairShowAt > AUTH_TIMEOUT_MS || !bleConnected)) {
    pairOn = false;
    pairDone = false;
    if (inNav) navDirty = true;
    else drawWaiting(conn ? WAIT_READY : WAIT_NOLINK);
    needFlush = true;
  }

  if (inNav && conn && !pairOn && !staleShown && page == 0 && now - lastRxMs > STALE_MS) {
    staleShown = true;
    drawStaleOverlay();
    needFlush = true;
  }

  if (inNav && navDirty && !pairOn && page == 0) {
    drawNavFrame();
    navDirty = false;
  } else if (onWaitScreen) {
    animateCat();
  }

  if (needFlush && !screenAsleep) {
    flushSync();
    needFlush = false;
    frameIsMap = false;
  }
  delay(10);
}

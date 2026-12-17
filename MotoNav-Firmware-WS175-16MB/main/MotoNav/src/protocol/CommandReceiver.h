#pragma once
// 纯 HUD 消息解析：只处理导航、速度、车道、行程、提示条、亮度和旋转。
// 地图包、主题、天气、来电、音乐、OTA 等指令全部忽略。
void resetNavState() {
  clearAccident();
  clearSectionSpeed();
  inNav = false;
  navWaiting = false;
  navArrivedHold = false;
  navDir = "";
  navDist = 0;
  navAngle = NAN;
  laneN = 0;
  ringActive = false;
  ringDir = "";
  tripOn = false;
  cruiseOn = false;
  lightDist = -1;
  speedKmh = -1;
  hasCam = false;
  rerouteAt = 0;
  fasterAt = 0;
  gpsWeak = false;
  navStoppedAt = 0;
  progReset();
  for (int i = 0; i < IMG_SLOTS; i++) {
    imgs[i].showW = 0; imgs[i].showH = 0; imgs[i].recvId = -1;
  }
  navDirty = true;
}

static int hudHexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return 0xF;
}

void handleText(const String &m) {
  // 链路探测：HUD App 用 CAP,BLD,1 判断加密 GATT 已就绪
  if (m == "#GB?" || m == "#JC?" || m == "#BLD?" || m == "#VTX1?" || m == "#ATC?") {
    pendingBuildingCapability = true;
    return;
  }

  // 手机时间：待机表盘使用
  if (m.startsWith("#TIME,")) {
    if (homeClock.receive(m.c_str(), millis())) {
      if (!inNav) drawWaiting(shownConn ? WAIT_READY : WAIT_NOLINK);
      else navDirty = true;
    }
    return;
  }

  if (m == "P") return;                                      // 心跳

  if (m == "C") {                                            // 结束导航
    progReset();
    resetNavState();
    drawWaiting(WAIT_READY);
    return;
  }

  if (m == "#NA,1") {                                        // 到达目的地
    progReset();
    resetNavState();
    navArrivedHold = true;
    inNav = true;
    navDir = "A";
    navDist = 0;
    navDirty = true;
    return;
  }

  if (m == "#NW,1") {                                        // 开始导航，等待引导数据
    ringActive = false; laneN = 0; tripOn = false;
    hasCam = false; lightDist = -1;
    speedKmh = -1;
    inNav = true; navWaiting = true; navArrivedHold = false;
    navDirty = true;
    return;
  }
  if (m == "#NW,0") { navWaiting = false; navDirty = true; return; }

  if (m.startsWith("#v,")) { speedKmh = m.substring(3).toInt(); navDirty = true; return; }

  if (m.startsWith("#k")) {                                  // 摄像头/限速
    int c1 = m.indexOf(','), c2 = m.indexOf(',', c1 + 1);
    if (c1 > 0 && c2 > c1) {
      hasCam = true;
      camLimit = m.substring(c1 + 1, c2).toInt();
      camDist = m.substring(c2 + 1).toInt();
    } else {
      hasCam = false;
    }
    navDirty = true;
    return;
  }

  if (m.startsWith("#j")) {                                  // 车道
    laneN = 0;
    if (m.length() > 3) {
      String s = m.substring(3);
      int n = s.length() / 2;
      if (n > 8) n = 8;
      for (int i = 0; i < n; i++) {
        laneBg[i] = hudHexVal(s[2 * i]);
        laneFr[i] = hudHexVal(s[2 * i + 1]);
      }
      laneN = n;
    }
    navDirty = true;
    return;
  }

  if (m.startsWith("#e,")) {                                 // 行程信息与进度
    int rm = 0, eta = 0, lt = 0;
    if (sscanf(m.c_str(), "#e,%d,%d,%d", &rm, &eta, &lt) == 3) {
      unsigned long nowMs = millis();
      if (progLastRm >= 0) {
        long d = (long)progLastRm - rm;
        long cap = 200 + (long)((nowMs - progLastAt) / 1000) * 60;
        if (d > 0 && d <= cap) progDone += d;
      }
      progLastRm = rm; progLastAt = nowMs;
      tripRemainM = rm; tripEta = eta; tripLights = lt; tripOn = true;
      long total = progDone + tripRemainM;
      if (total > 0) tripProgress.sample(progDone / (float)total, nowMs);
    } else {
      tripOn = false;
    }
    navDirty = true;
    return;
  }

  if (m.startsWith("#g")) {                                  // 前方红绿灯距离
    int d = -1;
    lightDist = (sscanf(m.c_str(), "#g,%d", &d) == 1) ? d : -1;
    navDirty = true;
    return;
  }

  if (m.startsWith("#y,")) {                                 // 重新规划中
    rerouteAt = m.substring(3).toInt() ? max(1UL, millis()) : 0;
    if (rerouteAt) fasterAt = 0;
    navDirty = true;
    return;
  }
  if (m.startsWith("#h")) {                                  // 更快路线
    if (m.length() > 3) { fasterMin = m.substring(3).toInt(); fasterAt = max(1UL, millis()); }
    else fasterAt = 0;
    navDirty = true;
    return;
  }
  if (m.startsWith("#x,")) { gpsWeak = m.substring(3).toInt() != 0; navDirty = true; return; }

  if (m.startsWith("#n,")) { nightOn = m.substring(3).toInt() != 0; navDirty = true; return; }
  if (m.startsWith("#RN,")) { roadNameOn = m.substring(4).toInt() != 0; navDirty = true; return; }
  if (m == "#M1" || m == "#M0") { progOn = m[2] == '1'; navDirty = true; return; }

  if (m.startsWith("#b,")) {                                 // 亮度
    int b = constrain(m.substring(3).toInt(), 5, 255);
    if (flushDone) {
      xSemaphoreTake(flushDone, portMAX_DELAY);
      panel->setBrightness(b);
      xSemaphoreGive(flushDone);
    } else {
      panel->setBrightness(b);
    }
    return;
  }

  int d = 0;
  if ((m.startsWith("#D") || m.startsWith("#R,")) && ScreenRotationCommand::parse(m.c_str(), d) && d != screenDeg) {
    setScreenDeg(d, true);
    navDirty = true;
    needFlush = true;
    return;
  }

  if (m == "#UNPAIR") {
#if defined(CONFIG_NIMBLE_ENABLED)
    ble_addr_t keep;
    bool haveKeep = false;
    ble_gap_conn_desc desc;
    if (bleConnHandle != 0xFFFF && ble_gap_conn_find(bleConnHandle, &desc) == 0) {
      keep = desc.peer_id_addr; haveKeep = true;
    }
    ble_addr_t peers[8];
    int n = 0;
    if (ble_store_util_bonded_peers(peers, &n, 8) == 0) {
      for (int i = 0; i < n; ++i) {
        if (haveKeep && ble_addr_cmp(&peers[i], &keep) == 0) continue;
        ble_gap_unpair(&peers[i]);
      }
    }
#endif
    return;
  }

  if (m.startsWith("#")) return;                             // 其余旧指令一律忽略

  // 导航指令："方向,距离[,角度]"。兼容 S / L / R / SL / SR / A。
  int comma = m.indexOf(',');
  if (comma > 0) {
    navWaiting = false;
    navArrivedHold = false;
    String prevDir = navDir;
    navDir = m.substring(0, comma);
    int comma2 = m.indexOf(',', comma + 1);
    if (comma2 > 0) {
      navDist = m.substring(comma + 1, comma2).toInt();
      navAngle = m.substring(comma2 + 1).toFloat();
    } else {
      navDist = m.substring(comma + 1).toInt();
      navAngle = NAN;
    }
    if (prevDir == "A" && navDir != "A") progReset();
    inNav = true;
    updateRingTarget();
    navDirty = true;
  }
}

void handleMessage(const uint8_t *d, int n) {
  if (!n) return;
  lastRxMs = millis();
  if (staleShown) { staleShown = false; navDirty = true; }

  if (d[0] == 'B') { handleBitmap(d, n); return; }            // 路名 / 底部文字图片
  if (d[0] == 'Y' || d[0] == 'M') return;                     // 歌词 / 地图大块包：纯 HUD 忽略

  char buf[512];
  int len = n < 511 ? n : 511;
  memcpy(buf, d, len);
  buf[len] = 0;
  String m = String(buf);
  m.trim();
#if DEBUG_SERIAL
  Serial.println("recv: " + m);
#endif
  if (accidentCommand(m)) return;
  if (sectionSpeedCommand(m)) return;
  handleText(m);
}

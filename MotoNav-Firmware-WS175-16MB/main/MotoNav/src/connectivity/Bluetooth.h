#pragma once
// 纯 HUD 蓝牙层：配对码显示、绑定管理、GATT 写队列。
// 音乐 HID、ANCS、Apple Media、OTA 全部移除。
int bondCount() {
  int n = 0;
#if defined(CONFIG_NIMBLE_ENABLED)
  ble_store_util_count(BLE_STORE_OBJ_TYPE_OUR_SEC, &n);
#endif
  return n;
}
bool pairingAllowed() { return millis() < PAIR_WINDOW_MS || bondCount() == 0; }

class SecCB : public BLESecurityCallbacks {
  uint32_t onPassKeyRequest() { return 0; }
  void onPassKeyNotify(uint32_t k) {
    pairCode = k;
    pairLocked = !pairingAllowed();
    pairDone = false;
    pairReq = true;
  }
  bool onSecurityRequest() { return true; }
  bool onConfirmPIN(uint32_t) { return false; }
  bool onAuthorizationRequest(uint16_t, uint16_t, bool) { return true; }
#if defined(CONFIG_NIMBLE_ENABLED)
  void onAuthenticationComplete(ble_gap_conn_desc *d) {
    bool ok = d && d->sec_state.encrypted && d->sec_state.authenticated;
    if (ok) { bleAuthed = true; bleAuthAt = millis(); authNotifies = 0; }
    pairOk = ok;
    pairDone = true;
  }
#endif
};

class ServerCB : public BLEServerCallbacks {
  void onConnect(BLEServer *) {
    bleConnected = true;
    ++mediaConnectionEpoch;
    bleAuthed = false;
    bleConnAt = millis();
    authNotifies = 0;
  }
#if defined(CONFIG_NIMBLE_ENABLED)
  void onConnect(BLEServer *, ble_gap_conn_desc *desc) {
    if (desc) bleConnHandle = desc->conn_handle;
  }
#endif
  void onDisconnect(BLEServer *) {
    bleConnected = false;
    ++mediaConnectionEpoch;
    bleAuthed = false;
    bleConnHandle = 0xFFFF;
    BLEDevice::startAdvertising();
  }
};

void saveAndRestart(const char *key, int val, bool isBool) {
  Preferences pr;
  pr.begin("motonav", false);
  if (isBool) pr.putBool(key, val != 0); else pr.putInt(key, val);
  pr.end();
  delay(100);
  ESP.restart();
}

class RxCB : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *c) {
    size_t n = c->getLength();
    if (!n) return;
    const uint8_t *d = c->getData();
    if (n >= 3 && d[0] == '#' && d[1] == 'q' && d[2] == ',') return;
    if (n > RXQ_MAX) n = RXQ_MAX;
    portENTER_CRITICAL(&mux);
    int next = (rxHead + 1) % RXQ_SLOTS;
    if (next == rxTail) rxTail = (rxTail + 1) % RXQ_SLOTS;
    rxq[rxHead].len = n;
    memcpy(rxq[rxHead].data, d, n);
    rxHead = next;
    portEXIT_CRITICAL(&mux);
  }
};

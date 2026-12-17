#pragma once
// 纯 HUD 固件通知：验证成功 U,1、能力声明、电量与轻量事件。
static void hudNotify(const char *s) {
  if (!txChar || !bleConnected || !bleAuthed) return;
  size_t n = strlen(s);
  txChar->setValue((uint8_t *)s, n);
  txChar->notify();
}

void sendPendingAck() {
  if (!txChar || !bleConnected || !bleAuthed) return;

  // 配对通过后连续三次通知，兼容手机 App 订阅通知晚于加密的情况
  static const uint16_t uAt[3] = {300, 1500, 4000};
  if (authNotifies < 3 && millis() - bleAuthAt > uAt[authNotifies]) {
    authNotifies++;
    hudNotify("U,1");
    // HUD App 用 #GB? 探测加密链路；CAP,BLD,1 作为“链路就绪”确认
    hudNotify("CAP,BLD,1");
  }
  if (pendingBuildingCapability) {
    hudNotify("CAP,BLD,1");
    pendingBuildingCapability = false;
  }
  if (pendingEvt.length()) {
    hudNotify(pendingEvt.c_str());
    pendingEvt = "";
  }
  if (pendingBat.length()) {
    hudNotify(pendingBat.c_str());
    pendingBat = "";
  }
}

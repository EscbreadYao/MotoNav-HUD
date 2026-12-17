#pragma once
// 纯 HUD 版本：仅保留大箭头导航画面需要的共享运行状态。
// 旧地图主题配色数组、地图/路线缓冲、瓦片解码状态均已移除。
// 由 MotoNav.ino 按依赖顺序包含，仅编译一次。

// ---- 进度环动画 ----
float ringShown = 0, ringTarget = 0;
bool ringActive = false;
String ringDir = "";

// ---- 导航提示条（重新规划 / 更快路线 / GPS 弱）----
unsigned long rerouteAt = 0, fasterAt = 0;
int fasterMin = 0;
bool gpsWeak = false;

// ---- 兼容状态：HUD App 仍会发送相应指令，保留变量以兼容旧协议 ----
int themeIdx = 1;                 // 默认值，纯 HUD 无风格切换
bool nightOn = false;
bool roadNameOn = false;
bool mapOn = true;                // #m,0 由 HUD App 发送；纯 HUD 版本忽略地图绘制
float posKmh = 0;                 // animateRing 的速度兜底
unsigned long navStoppedAt = 0;

// 纯 HUD：地图模式恒不可用，保留函数以兼容调用点
static inline int styleIdx() { return themeIdx; }
static inline bool mapModeActive() { return false; }

// ---- 小端解析工具（路口卡片分包协议使用）----
static inline int16_t rd16(const uint8_t *p) { return (int16_t)(p[0] | (p[1] << 8)); }
static inline uint16_t rdu16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static inline int32_t rd32(const uint8_t *p) { return (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24)); }

// ---- 蓝牙确认队列（路口卡片等大块数据收齐确认）----
static constexpr int PENDING_ACK_CAP = 8;
String pendingAcks[PENDING_ACK_CAP];
int pendingAckHead = 0, pendingAckCount = 0;
inline void queueAck(const String &ack) {
  if (!ack.length()) return;
  for (int i = 0; i < pendingAckCount; ++i) {
    if (pendingAcks[(pendingAckHead + i) % PENDING_ACK_CAP] == ack) return;
  }
  if (pendingAckCount < PENDING_ACK_CAP) {
    pendingAcks[(pendingAckHead + pendingAckCount) % PENDING_ACK_CAP] = ack;
    pendingAckCount++;
  } else {
    pendingAcks[pendingAckHead] = ack;
    pendingAckHead = (pendingAckHead + 1) % PENDING_ACK_CAP;
  }
}

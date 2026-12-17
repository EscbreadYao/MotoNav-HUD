#pragma once
// 微雪 1.75C 板载 QMI8658 6 轴 IMU 驱动：压弯倾角仪 + G 值雷达 + 重力感应自动旋屏。
#include <SensorQMI8658.hpp>
#include <Preferences.h>
#include <math.h>

SensorQMI8658 imuSensor;
bool imuOK = false;

// 倾角与 G 值实时状态
float imuAx = 0, imuAy = 0, imuAz = 1.0f;
float leanDeg = 0.0f;           // 实时压弯倾角（左负右正，度）
float leanZeroDeg = 0.0f;       // 零点校准偏移（持久化）
float maxLeftDeg = 0.0f;        // 本次骑行最大左倾（正数表示角度）
float maxRightDeg = 0.0f;       // 本次骑行最大右倾
float gLat = 0.0f;              // 横向 G 值
float gLon = 0.0f;              // 纵向 G 值
float gTotal = 0.0f;            // 合成平面 G 值
float gPeak = 0.0f;             // 历史峰值 G 值

// 重力感应自动旋屏与本地亮度设置
bool gravityRotOn = false;
float gravityZeroOffsetDeg = 0.0f; // 用户自定义垂直基准偏移（持久化，0~360）
bool gravityInvert = false;        // 顺/逆时针方向反转（持久化）
float gravityAngleSmooth = 0.0f;
bool gravityAngleInit = false;
uint8_t localBrightnessPct = 80; // 25 / 50 / 75 / 100

static inline float normDeg360(float d) {
  while (d < 0.0f) d += 360.0f;
  while (d >= 360.0f) d -= 360.0f;
  return d;
}

static inline float rawGravityDeg() {
  float d = atan2f(imuAx, -imuAy) * 57.29578f;
  if (gravityInvert) d = -d;
  return normDeg360(d);
}

inline uint8_t pctToPanelBright(uint8_t pct) {
  if (pct <= 25) return 64;
  if (pct <= 50) return 128;
  if (pct <= 75) return 192;
  return 255;
}

void imuInit() {
  Preferences pr;
  pr.begin("motonav", true);
  leanZeroDeg = pr.getFloat("lean_zero", 0.0f);
  gravityRotOn = pr.getBool("grav_rot", false);
  gravityZeroOffsetDeg = normDeg360(pr.getFloat("grav_zero", 0.0f));
  gravityInvert = pr.getBool("grav_inv", false);
  localBrightnessPct = (uint8_t)pr.getUChar("br_pct", 80);
  pr.end();

  imuOK = imuSensor.begin(Wire, QMI8658_L_SLAVE_ADDRESS, IIC_SDA, IIC_SCL);
  if (!imuOK) {
    imuOK = imuSensor.begin(Wire, QMI8658_H_SLAVE_ADDRESS, IIC_SDA, IIC_SCL);
  }
  if (imuOK) {
    imuSensor.configAccelerometer(
      SensorQMI8658::ACC_RANGE_4G,
      SensorQMI8658::ACC_ODR_125Hz,
      SensorQMI8658::LPF_MODE_3
    );
    imuSensor.configGyroscope(
      SensorQMI8658::GYR_RANGE_512DPS,
      SensorQMI8658::GYR_ODR_112_1Hz,
      SensorQMI8658::LPF_MODE_3
    );
    imuSensor.enableAccelerometer();
    imuSensor.enableGyroscope();
    Serial.println("QMI8658 IMU ready");
  } else {
    Serial.println("QMI8658 IMU not found");
  }
}

void leanResetPeaks() {
  maxLeftDeg = 0.0f;
  maxRightDeg = 0.0f;
  gPeak = 0.0f;
}

void leanCalibrateZero() {
  if (!imuOK) return;
  float rawDeg = atan2f(imuAx, sqrtf(imuAy * imuAy + imuAz * imuAz)) * 57.29578f;
  leanZeroDeg = rawDeg;
  leanResetPeaks();
  Preferences pr;
  pr.begin("motonav", false);
  pr.putFloat("lean_zero", leanZeroDeg);
  // 若当前处于固定角度（未开重力旋屏），顺便把“当前物理重力方向”绑定为“当前画面正上方”
  if (!gravityRotOn) {
    float planeMag = sqrtf(imuAx * imuAx + imuAy * imuAy);
    if (planeMag > 0.25f) {
      gravityZeroOffsetDeg = normDeg360((float)screenDeg - rawGravityDeg());
      pr.putFloat("grav_zero", gravityZeroOffsetDeg);
    }
  }
  pr.end();
}

void gravityStep90() {
  gravityZeroOffsetDeg = normDeg360(gravityZeroOffsetDeg + 90.0f);
  gravityAngleInit = false;
  Preferences pr;
  pr.begin("motonav", false);
  pr.putFloat("grav_zero", gravityZeroOffsetDeg);
  pr.end();
}

void gravityToggleInvert() {
  gravityInvert = !gravityInvert;
  float planeMag = sqrtf(imuAx * imuAx + imuAy * imuAy);
  if (planeMag > 0.25f) {
    gravityZeroOffsetDeg = normDeg360((float)screenDeg - rawGravityDeg());
  }
  gravityAngleInit = false;
  Preferences pr;
  pr.begin("motonav", false);
  pr.putBool("grav_inv", gravityInvert);
  pr.putFloat("grav_zero", gravityZeroOffsetDeg);
  pr.end();
}

void setGravityRotation(bool on) {
  gravityRotOn = on;
  gravityAngleInit = false;
  Preferences pr;
  pr.begin("motonav", false);
  pr.putBool("grav_rot", gravityRotOn);
  pr.end();
}

void cycleLocalBrightness() {
  if (localBrightnessPct <= 25) localBrightnessPct = 50;
  else if (localBrightnessPct <= 50) localBrightnessPct = 75;
  else if (localBrightnessPct <= 75) localBrightnessPct = 100;
  else localBrightnessPct = 25;
  if (panel) panel->setBrightness(pctToPanelBright(localBrightnessPct));
  Preferences pr;
  pr.begin("motonav", false);
  pr.putUChar("br_pct", localBrightnessPct);
  pr.end();
}

void imuTick() {
  if (!imuOK) return;
  static unsigned long lastImuAt = 0;
  unsigned long now = millis();
  if (now - lastImuAt < 25) return; // 40 Hz
  lastImuAt = now;

  float ax = 0, ay = 0, az = 0;
  if (!imuSensor.getAccelerometer(ax, ay, az)) return;

  // 低通滤波防抖
  const float alpha = 0.24f;
  imuAx += (ax - imuAx) * alpha;
  imuAy += (ay - imuAy) * alpha;
  imuAz += (az - imuAz) * alpha;

  // 压弯倾角（结合屏幕重力平面）
  float rawDeg = atan2f(imuAx, sqrtf(imuAy * imuAy + imuAz * imuAz)) * 57.29578f;
  float deg = constrain(rawDeg - leanZeroDeg, -65.0f, 65.0f);
  leanDeg += (deg - leanDeg) * 0.35f;

  if (leanDeg < 0 && -leanDeg > maxLeftDeg) maxLeftDeg = -leanDeg;
  if (leanDeg > 0 && leanDeg > maxRightDeg) maxRightDeg = leanDeg;

  // 平面 G 值（扣除静止重力近似分量，便于直观看加速/刹车/离心）
  gLat = constrain(imuAx, -1.6f, 1.6f);
  gLon = constrain(imuAz, -1.6f, 1.6f);
  gTotal = sqrtf(gLat * gLat + gLon * gLon);
  if (gTotal > gPeak) gPeak = gTotal;

  // 重力感应平滑自动旋屏（仅在非水平放置且开启时生效）
  if (gravityRotOn && !sliding) {
    float planeMag = sqrtf(imuAx * imuAx + imuAy * imuAy);
    if (planeMag > 0.35f) {
      float targetDeg = normDeg360(rawGravityDeg() + gravityZeroOffsetDeg);
      if (!gravityAngleInit) {
        gravityAngleSmooth = targetDeg;
        gravityAngleInit = true;
      } else {
        float diff = targetDeg - gravityAngleSmooth;
        while (diff > 180.0f) diff -= 360.0f;
        while (diff < -180.0f) diff += 360.0f;
        gravityAngleSmooth = normDeg360(gravityAngleSmooth + diff * 0.18f);
      }
      int rounded = ((int)lroundf(gravityAngleSmooth)) % 360;
      int delta = abs(rounded - screenDeg);
      if (delta > 180) delta = 360 - delta;
      if (delta >= 2) {
        setScreenDeg(rounded, false);
        needFlush = true;
      }
    }
  }
}

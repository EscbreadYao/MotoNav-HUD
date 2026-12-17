#pragma once
// Waveshare ESP32-S3-Touch-AMOLED-1.75 (不带 C) 电源驱动：AXP2101 (I2C 0x34)
#define PMU_ADDR 0x34
bool pmuOK = false;
int batPct = -1;
bool batChg = false, usbIn = false;
int batMv = 0;
unsigned long batAt = 0, batSentAt = 0;
String pendingBat = "";

static int i2cReadReg8(uint8_t addr, uint8_t reg) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return -1;
  if (Wire.requestFrom(addr, (uint8_t)1) != 1) return -1;
  return Wire.read();
}
static bool i2cWriteReg8(uint8_t addr, uint8_t reg, uint8_t val) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}
static void i2cBitOn(uint8_t addr, uint8_t reg, uint8_t mask) {
  int v = i2cReadReg8(addr, reg);
  if (v >= 0) i2cWriteReg8(addr, reg, (uint8_t)(v | mask));
}

int pmuRead(uint8_t reg) { return i2cReadReg8(PMU_ADDR, reg); }
void pmuWrite(uint8_t reg, uint8_t val) { i2cWriteReg8(PMU_ADDR, reg, val); }
void pmuSetBit(uint8_t reg, uint8_t bit) { i2cBitOn(PMU_ADDR, reg, (uint8_t)(1u << bit)); }

void batInit() {
  Wire.setClock(400000);
  int chipId = pmuRead(0x03);
  pmuOK = (chipId >= 0);
  if (pmuOK) {
    // 使能电池电压(bit0)、VBUS(bit2) ADC 与电池检测(0x68 bit0)
    i2cBitOn(PMU_ADDR, 0x30, 0x05);
    i2cBitOn(PMU_ADDR, 0x68, 0x01);
  }
  Serial.printf("WS175 AXP2101 PMIC=%d chipId=0x%02X\n", pmuOK ? 1 : 0, chipId < 0 ? 0 : chipId);
}

void idlePowerPollSupply(bool force = false) {
  const uint32_t now = millis();
  if (!force && idlePowerSupply.sampled &&
      (uint32_t)(now - idlePowerSupply.checkedAt) < 500) return;
  const bool wasBattery = idlePowerSupplyAllowsOff(&idlePowerSupply, now);
  // AXP2101 REG 0x00 bit 5 = VBUS_GOOD
  int status1 = pmuOK ? pmuRead(0x00) : -1;
  idlePowerSupplyUpdate(&idlePowerSupply, now, status1);
  if (!wasBattery && idlePowerSupplyAllowsOff(&idlePowerSupply, now))
    idlePowerOffReset(&idlePowerOffTimer, now);
}

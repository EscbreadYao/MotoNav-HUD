#pragma once
// 五分钟闲置关机和深睡回退（Waveshare 1.75 AXP2101 版本）
void idlePowerOffShutdown() {
  powerOffPending = true;
  Serial.println("No navigation for 5 minutes: powering off");
  const bool displayReady = !flushDone ||
      xSemaphoreTake(flushDone, pdMS_TO_TICKS(3000)) == pdTRUE;
  if (displayReady) {
    panel->setBrightness(0);
    panel->displayOff();
  }
  if (pmuOK) {
    // AXP2101 软关机：REG 0x10 bit 0 = POWER_OFF
    pmuSetBit(0x10, 0);
    delay(600);
  }
  Serial.println("PMIC did not remove CPU power; entering deep sleep");
#if defined(CONFIG_NIMBLE_ENABLED)
  nimble_port_stop();
#elif defined(CONFIG_BLUEDROID_ENABLED)
  esp_bluedroid_disable();
#endif
#if CONFIG_BT_CONTROLLER_ENABLED
  esp_bt_controller_disable();
#endif
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  rtc_gpio_init(GPIO_NUM_0);
  rtc_gpio_set_direction(GPIO_NUM_0, RTC_GPIO_MODE_INPUT_ONLY);
  rtc_gpio_pullup_en(GPIO_NUM_0);
  rtc_gpio_pulldown_dis(GPIO_NUM_0);
  uint32_t releasedAt = millis(), waitAt = releasedAt;
  while (millis() - waitAt < 1500 && millis() - releasedAt < 100) {
    if (!rtc_gpio_get_level(GPIO_NUM_0)) releasedAt = millis();
    delay(10);
  }
  if (millis() - releasedAt >= 100 && rtc_gpio_get_level(GPIO_NUM_0)) {
    esp_sleep_enable_ext0_wakeup(GPIO_NUM_0, 0);
  } else {
    Serial.println("BOOT is low; leave wake disabled to avoid instant restart (use PWR to power cycle)");
  }
  esp_deep_sleep_start();
}

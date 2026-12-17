#pragma once
// 纯 HUD 固件配置：只保留导航画面需要的版本、调试和距离阈值。
// 地图、主题、音乐、天气、来电、OTA、投屏等完整项目功能均已移除。
#define FW_VERSION "v1.0-hud-pure"

// 调试时想在串口监视器里看到每条收到的文字指令，把 0 改成 1
#define DEBUG_SERIAL 0

// 导航中超过这么久没收到任何消息（含心跳），就提示数据中断
#define STALE_MS 6000

// 三阶段的分界距离（米）
#define STAGE_FAR_M  500
#define STAGE_NEAR_M 100

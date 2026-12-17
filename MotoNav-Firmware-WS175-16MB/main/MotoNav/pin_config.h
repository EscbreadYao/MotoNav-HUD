#pragma once
// Waveshare ESP32-S3-Touch-AMOLED-1.75 (标准版，不带 C，16MB Flash, 8MB OPI PSRAM)
// CO5300 QSPI AMOLED 466x466 + CST9217 Touch + AXP2101 PMIC (0x34)
#define BOARD_WS_AMOLED_175 1
#define XPOWERS_CHIP_AXP2101

// Display (CO5300 QSPI)
#define LCD_SDIO0 4
#define LCD_SDIO1 5
#define LCD_SDIO2 6
#define LCD_SDIO3 7
#define LCD_SCLK  38
#define LCD_CS    12
#define LCD_RESET 39
#define LCD_TE    13
#define LCD_WIDTH  466
#define LCD_HEIGHT 466

// Shared I2C (AXP2101=0x34, CST9217=0x5A, QMI8658, PCF85063)
#define IIC_SDA  15
#define IIC_SCL  14
#define TP_INT   11
#define TP_RESET 40

// Audio / SD (unused in navigation mode)
#define I2S_MCK_IO 42
#define I2S_BCK_IO 9
#define I2S_DI_IO  10
#define I2S_WS_IO  45
#define I2S_DO_IO  8
#define MCLKPIN    42
#define BCLKPIN    9
#define WSPIN      45
#define DOPIN      8
#define DIPIN      10
#define PA         46
const int SDMMC_CLK  = 2;
const int SDMMC_CMD  = 1;
const int SDMMC_DATA = 3;
const int SDMMC_CS   = 41;

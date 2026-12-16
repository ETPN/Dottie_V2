#pragma once

#include <cstdint>

namespace Pins {

#ifndef DOTTIE_BOARD_S3_185
// platformio.ini defines TFT_* pin macros for TFT_eSPI; undefine them before Pins::TFT_*
#undef TFT_SCLK
#undef TFT_MOSI
#undef TFT_CS
#undef TFT_DC
#undef TFT_RST
// 1.28" 240x240 GC9A01 Display (4-wire VSPI)
constexpr uint8_t TFT_SCK  = 18;
constexpr uint8_t TFT_MOSI = 23;
constexpr uint8_t TFT_CS   = 5;
constexpr uint8_t TFT_DC   = 27;
constexpr uint8_t TFT_RST  = 26;
constexpr uint8_t TFT_BLK  = 32;

// IMU I2C (MPU6050)
constexpr uint8_t I2C_SDA  = 21;
constexpr uint8_t I2C_SCL  = 22;

// GPS / Wired OBD2 UART2
constexpr uint8_t GPS_RX   = 16;
constexpr uint8_t GPS_TX   = 17;
constexpr uint8_t OBD_RX   = 16;
constexpr uint8_t OBD_TX   = 17;

// Analog Microphone (ADC1 fallback; never ADC2)
constexpr uint8_t MIC_ADC  = 34;

// Digital I2S MEMS Microphone (INMP441, L/R tied to GND -> Left channel)
constexpr uint8_t MIC_I2S_SCK = 15;
constexpr uint8_t MIC_I2S_WS  = 2;
constexpr uint8_t MIC_I2S_SD  = 35;

// Passive Buzzer (LEDC PWM)
constexpr uint8_t BUZZER_PWM = 25;

// Mode / Calibration Button (INPUT_PULLUP) + Optional Aux Button (BOOT GPIO 0)
constexpr uint8_t MODE_BTN = 14;
constexpr int8_t  AUX_BTN  = 0;

// MicroSD Card Module (dedicated HSPI; wire VCC to 5V/VIN on 5V-regulated modules like WWZMDiB)
constexpr uint8_t SD_SCK  = 33;
constexpr uint8_t SD_MISO = 19;
constexpr uint8_t SD_MOSI = 13;
constexpr uint8_t SD_CS   = 4;

#else
// Waveshare ESP32-S3-LCD-1.85 (360x360 ST77916 QSPI)
constexpr uint8_t LCD_CS   = 21;
constexpr uint8_t LCD_SCK  = 40;
constexpr uint8_t LCD_D0   = 46;
constexpr uint8_t LCD_D1   = 45;
constexpr uint8_t LCD_D2   = 42;
constexpr uint8_t LCD_D3   = 41;
constexpr uint8_t LCD_TE   = 18;
constexpr uint8_t TFT_BLK  = 5;

// Internal I2C Bus (TCA9554=0x20, QMI8658=0x6B, ES8311=0x18, ES7210=0x40)
constexpr uint8_t I2C_SDA  = 11;
constexpr uint8_t I2C_SCL  = 10;

// TCA9554 EXIO Pin Bits
constexpr uint8_t EXIO_TP_RST  = 0;
constexpr uint8_t EXIO_LCD_RST = 1;
constexpr uint8_t EXIO_SD_CS   = 2;

// Onboard MicroSD (1-bit SD_MMC)
constexpr uint8_t SD_MMC_CLK = 14;
constexpr uint8_t SD_MMC_CMD = 17;
constexpr uint8_t SD_MMC_D0  = 16;

// Expansion UART GPS / Wired OBD2 Header
constexpr uint8_t GPS_RX   = 44;
constexpr uint8_t GPS_TX   = 43;
constexpr uint8_t OBD_RX   = 44;
constexpr uint8_t OBD_TX   = 43;

// Onboard BOOT Button (INPUT_PULLUP); AUX_BTN disabled by default on 1.85"
constexpr uint8_t MODE_BTN = 0;
constexpr int8_t  AUX_BTN  = -1;

// Audio I2S Bus (shared across V1 PCM5101+MEMS Mic and V2 ES8311+ES7210)
constexpr uint8_t I2S_BCK    = 48;
constexpr uint8_t I2S_LRCK   = 38;
constexpr uint8_t I2S_DOUT   = 47;
constexpr uint8_t I2S_DIN    = 39;
constexpr uint8_t V1_MIC_WS  = 2;
constexpr uint8_t V1_MIC_SCK = 15;
constexpr uint8_t V2_MCLK    = 2;
constexpr uint8_t V2_PA_CTRL = 15;
#endif

}  // namespace Pins

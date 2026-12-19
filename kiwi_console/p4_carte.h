// =====================================================================
// p4_carte.h - GUITION JC4880P443C_I_W board (ESP32-P4 + ESP32-C6)
// Pins read on the board (schematic V1.0) and already proven on the
// hardware during the tests (screen, PPA, touch, SD).
// The C6 SDIO pins (18, 19, 14-17, reset 54) are reserved for
// ESP-Hosted: they must not be used for anything else.
// =====================================================================
#pragma once

namespace p4 {
// MIPI-DSI ST7701S screen, native portrait 480 x 800, shown in landscape 800 x 480
constexpr int ECRAN_L = 800, ECRAN_H = 480;          // landscape (what the interface draws)
constexpr int NATIF_L = 480, NATIF_H = 800;          // portrait (what the panel receives)
constexpr int LCD_RST = 5, LCD_BL = 23;
constexpr int DSI_LDO_CANAL = 3, DSI_LDO_MV = 2500;  // MIPI PHY power supply
// shared I2C bus: GT911 touch + ES8311 codec
constexpr int I2C_SDA = 7, I2C_SCL = 8;
constexpr int GT911_ADR1 = 0x5D, GT911_ADR2 = 0x14;  // RST (22) and INT (21) are not driven
constexpr int ES8311_ADR = 0x18;
// microSD card: SDMMC slot 0 (IO MUX pins), powered by LDO channel 4
constexpr int SD_CLK = 43, SD_CMD = 44, SD_D0 = 39, SD_D1 = 40, SD_D2 = 41, SD_D3 = 42;
constexpr int SD_LDO_CANAL = 4;
constexpr int SD_KHZ = 10000;                         // 10 MHz: proven value (the C6 uses slot 1)
// I2S audio to the ES8311 codec, speaker amplifier
constexpr int I2S_MCLK = 13, I2S_BCLK = 12, I2S_WS = 10, I2S_DOUT = 9, I2S_DIN = 48;
constexpr int PA = 11;
// internal DMA reserve required before opening a radio connection (Wi-Fi through the C6): DO NOT LOWER
constexpr unsigned DMA_LIBRE_MIN = 24576, DMA_BLOC_MIN = 16384;
}

// =====================================================================
// p4_ecran.h - MIPI-DSI ST7701S screen of the ESP32-P4 board
// The interface draws in landscape 800 x 480 (RGB565, PSRAM). The panel is
// portrait 480 x 800: each image is rotated by 270 degrees by the PPA
// (P4 2D accelerator, ~8 ms), or by the CPU if the PPA fails,
// then copied by the 2D DMA into the scan memory of the driver.
// =====================================================================
#pragma once
#include <stdint.h>

namespace ecr {
bool init();                                  // false: the screen does not work (the radio carries on)
bool pret();
uint16_t *allouer_image();                 // aligned 800 x 480 landscape buffer (the PPA reads it without a copy)
// sends an 800 x 480 landscape image; blocks until the end of the transfer (at most 1 s)
bool presenter(const uint16_t *img);
void luminosite(int pct);                     // 5..100; the backlight turns on after the 1st image
// diagnostics
bool ppa_actif();
uint32_t images_ppa();
uint32_t images_cpu();
uint32_t echecs();
uint32_t us_rotation();                       // last image
uint32_t us_transfert();
const char *panne();                          // "" if all is well
// frames skipped (identical), sent partially, full; landscape lines sent (totals)
void bilan_envoi(uint32_t *sautees, uint32_t *partielles, uint32_t *completes, uint32_t *lignes);
}

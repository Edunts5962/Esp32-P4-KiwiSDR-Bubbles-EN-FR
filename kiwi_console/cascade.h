// cascade.h - KiwiSDR waterfall (cascade) and spectrum, ready to display
// Each line received (1024 points from 0 to 255) is reduced to the width of
// the screen, coloured with an automatic contrast, and stored in a
// ring of RGB565 lines.
// P4: full resolution of the 800x480 screen: 800 points per line (instead of 320),
// one line received = one line of physical pixels.
#pragma once
#include <stdint.h>

namespace wf {

const int L = 800;           // displayed width, in physical pixels (gfx::PL)
const int H = 320;           // lines kept (the screen shows fewer)

void init();
void ligne(const uint8_t *bins, int n);    // a KiwiSDR line (network task)
void decaler(int px);                      // tuning: the image slides by px physical pixels (px > 0 to the right)
void effacer();
void palette(int p);                       // 0..3
void contraste(int plage_db);              // palette dynamic range (35 strong .. 70 soft), default 50
uint16_t couleur(int p, int v);            // palette p, level 0..255 (previews)

// reading for the display
const uint16_t *rangee(int age);           // age 0 = most recent line
const float *spectre();                    // L values in dB (smoothed)
float plancher_db();                       // estimated noise level
uint32_t compteur();                       // lines received since the start
uint32_t depuis_effacer();                 // lines received since the last clearing

}  // namespace wf

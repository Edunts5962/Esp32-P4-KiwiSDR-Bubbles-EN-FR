// gfx.h - anti-aliased drawing engine, 800x480 screen (ESP32-P4).
//
// The interface works in "logical" coordinates 400 x 240: each logical
// unit is exactly 2 x 2 physical pixels (same scale in width and
// height: no distortion). The drawing itself is done directly at the
// physical resolution 800 x 480: lines, circles and texts (double-resolution
// Inter fonts) are anti-aliased at the physical pixel, nothing is enlarged afterwards.
//
// For what benefits from full resolution (waterfall, spectrum, map,
// FAX image), the *_p functions work directly in physical pixels.
//
// This file depends neither on Arduino nor on the screen: the same code runs in
// the PC simulator (tools/simulator).
#pragma once
#include <stdint.h>
#include "polices.h"

namespace gfx {

const int L = 400;              // logical width
const int H = 240;              // logical height
const int S = 2;                // physical pixels per logical unit
const int PL = L * S;           // 800: physical width
const int PH = H * S;           // 480: physical height

extern uint16_t *fb;            // current buffer: PL*PH RGB565 pixels (landscape)

void init(uint16_t *tampon);

constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
uint16_t melange(uint16_t c0, uint16_t c1, uint8_t t);   // t=0 -> c0, 255 -> c1

// Clipping area, in logical coordinates (any drawing outside this area is ignored)
void decoupe(int x0, int y0, int x1, int y1);              // x1/y1 excluded
void sans_decoupe();
void decoupe_lire(int *x0, int *y0, int *x1, int *y1);     // current clipping area (logical)

// Basic primitives (logical coordinates)
void pixel(int x, int y, uint16_t c, uint8_t a = 255);     // one logical unit = 2x2 pixels
void pixel_ajout(int x, int y, uint16_t c, uint8_t a);     // additive light
void rect(int x, int y, int l, int h, uint16_t c, uint8_t a = 255);
void degrade_v(int x, int y, int l, int h, uint16_t c0, uint16_t c1, uint8_t a = 255);
void degrade_h(int x, int y, int l, int h, uint16_t c0, uint16_t c1, uint8_t a = 255);
void rect_arrondi(int x, int y, int l, int h, int r, uint16_t c, uint8_t a = 255);
void rect_arrondi_degrade(int x, int y, int l, int h, int r, uint16_t c0, uint16_t c1, uint8_t a = 255);
void contour_arrondi(int x, int y, int l, int h, int r, float ep, uint16_t c, uint8_t a = 255);

// Anti-aliased shapes (floating-point logical coordinates: 0.5 = one physical pixel)
void disque(float cx, float cy, float r, uint16_t c, uint8_t a = 255);
void anneau(float cx, float cy, float r, float ep, uint16_t c, uint8_t a = 255);
void arc(float cx, float cy, float r, float ep, float ang0, float ang1, uint16_t c, uint8_t a = 255);
void trait(float x0, float y0, float x1, float y1, float ep, uint16_t c, uint8_t a = 255);
void trait_pointille(float x0, float y0, float x1, float y1, float ep, float tiret, float trou,
                     uint16_t c, uint8_t a = 255);
void triangle(float x0, float y0, float x1, float y1, float x2, float y2, uint16_t c, uint8_t a = 255);
void halo(float cx, float cy, float r, uint16_t c, uint8_t intensite);   // additive light

// Anti-aliased text (UTF-8). y = top of the line (logical). Alignment: 0 left, 1 centre, 2 right.
// Rendered widths and heights are logical; the drawing uses the double-resolution font.
enum { GAUCHE = 0, CENTRE = 1, DROITE = 2 };
int texte(int x, int y, const char *s, const PoliceAA &p, uint16_t c, uint8_t a = 255, int align = GAUCHE);
int largeur_texte(const char *s, const PoliceAA &p);
int hauteur(const PoliceAA &p);

// Fast copy of a full buffer (pre-computed background, PL*PH pixels)
void copier(const uint16_t *source);

// ---- full resolution (physical pixels, 0..PL-1 / 0..PH-1), with the current clipping ----
void pixel_p(int x, int y, uint16_t c, uint8_t a = 255);
void rect_p(int x, int y, int l, int h, uint16_t c, uint8_t a = 255);
void ligne_p(int x, int y, const uint16_t *src, int n);     // copies n pixels starting at (x, y)
void trait_p(float x0, float y0, float x1, float y1, float ep, uint16_t c, uint8_t a = 255);

}  // namespace gfx

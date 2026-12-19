// =====================================================================
// p4_tactile.h - GT911 capacitive touch panel (I2C bus shared with the codec)
// Reading by polling (RST and INT are not driven, GT911 configuration
// never written). Coordinates given in landscape pixels 800 x 480.
// =====================================================================
#pragma once
#include <stdint.h>
#include "driver/i2c_master.h"

namespace tac {
struct Etalon { uint32_t magie; int32_t echange; float ax, bx, ay, by; };   // x = ax * raw + bx (raw x/y swapped if echange)
bool init(i2c_master_bus_handle_t bus);
bool pret();
// number of fingers (0, 1 or 2); positions in landscape pixels (0..799, 0..479)
int lire(int *x, int *y, int *x2, int *y2);
// raw reading (GT911 frame), for the calibration
int lire_brut(int *x, int *y);
// calibration from 5 targets (4 corners + centre): also chooses the axis swap
bool calculer(const int *bx, const int *by, const int *cx, const int *cy, int n, Etalon *e);
void appliquer(const Etalon &e);
bool valide(const Etalon &e);
uint32_t erreurs();
uint8_t adresse();
}

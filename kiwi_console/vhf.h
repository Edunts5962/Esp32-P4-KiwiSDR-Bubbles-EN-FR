// vhf.h - VHF/UHF channels to listen to: common frequencies (aviation, marine, radio amateurs, PMR446)
// and airfield frequencies (OurAirports, public domain), sorted by distance to the receiver.
//
// Airfields: European list built into the firmware (aero_liste.h); if the SD card contains
// /kiwi/aero.txt (worldwide list, carte_sd folder of the project), that one is used.
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace vhf {

enum { AVIA = 1, MARINE = 2, RADIOAM = 4, PMR = 8, TOUS = 15 };

struct Canal {
    double khz;
    float lat, lon;         // airfield; 999 for the common channels
    uint16_t km;            // distance to the reference position (0 for the common channels)
    uint8_t cat;            // AVIA, MARINE...
    uint8_t mode;           // cfg::Mode
    char nom[40];           // "LFRS Nantes Atlantique Airport" or "Canal 16"
    char type[28];          // 24 -> 28 ("fréquence internationale" was cut); "Tour", "ATIS"... or "détresse et appel"
};

const float KM_AVIA = 200;  // airfields beyond: not offered

void init();                                    // loads the list (SD card, otherwise built-in)
const char *source();                           // "Europe (intégrée)" or "carte SD (monde)"
int nb();                                       // channels in memory (common + nearby airfields)
uint32_t version();                             // changes when the list is rebuilt: the chercher() pointers must be requested again
// reference position: the receiver listened to (otherwise the set position); recomputes distances and order
void reference(float lat, float lon);
bool reference_changee(float lat, float lon);   // true if the position clearly differs from the reference
// channels of the requested categories: common ones first, then airfields within KM_AVIA, from nearest
// to farthest; texte: filter (name, type, frequency), case- and accent-insensitive
int chercher(int cats, const char *texte, const Canal **sortie, int nmax);
const char *nom_categorie(int cat);


}  // namespace vhf

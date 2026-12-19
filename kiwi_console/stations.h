// stations.h - radio station directory (built-in list + file on the SD card)
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace sta {

struct Station {
    char nom[44];
    char pays[24];
    char langue[4];         // "en", "fr", "zh"... or "--" (signal without speech)
    char info[60];          // UTC schedule or description
    float khz;
    float lat, lon;         // transmitter; 999 = unknown
    uint8_t mode;           // cfg::Mode
};

const int MAX_STATIONS = 400;
extern const char *const FICHIER;   // "/kiwi/stations.csv"

// loads the list: SD card file if it exists, otherwise built-in list
// (and copies it to the SD if the card is present). Returns the number of stations.
int charger();
// replaces the SD file with the built-in list, then reloads
int reinitialiser();

int nb();
const Station *station(int i);
bool position_connue(const Station &s);
const char *source();               // "carte SD" or "liste intégrée"

// search (words in name, country, info, language or frequency; case- and accent-insensitive)
// filter: "" all, "en", "fr", "zh", "--" signals, "autres"
int chercher(const char *texte, const char *filtre, int *indices, int nmax);

// the list in CSV format (to download it from the web page)
size_t ecrire_csv(char *dst, size_t n);

// analysis of a CSV text (exposed for the tests)
int analyser(const char *texte, Station *dst, int nmax);

}  // namespace sta

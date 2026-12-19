// geo.h - position of the board (receivers sorted by distance)
//
// Three sources:
//   AUTO    from the Internet address (ip-api.com, free, over http): town accuracy, sometimes 20 to 50 km
//   VILLE   town name searched in geocoding-api.open-meteo.com (free, no key)
//   MANUEL  latitude and longitude typed in the web page
// In AUTO the position is requested again once per start-up; a VILLE or MANUEL choice keeps priority.
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace geo {

enum { AUTO = 0, VILLE = 1, MANUEL = 2 };

void init();                                // after cfg::charger()
int mode();
const char *lieu();                         // "Lyon, France" ("" if unknown)
void etiquette(char *dst, size_t n);        // "Lyon, France (par Internet)", "45,76 N 4,84 E (réglée à la main)"
const char *etat();                         // "", "Recherche…", "Ville introuvable"...
bool en_cours();
uint32_t version();                         // changes when the position changes

void localiser();                           // from the Internet address, now (back to AUTO)
void chercher_ville(const char *nom);       // becomes VILLE if found
void manuel(float lat, float lon);          // latitude and longitude entry

// platform (network task): address to download, then reply
bool a_demander(char *url, size_t n);       // true: download url then call reponse()
void reponse(int code_http, const char *json);

// writes the position to NVS if it changed (to be called from a task with an internal stack)
void nvs_tic();

}  // namespace geo

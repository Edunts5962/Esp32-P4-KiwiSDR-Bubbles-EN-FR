// serveurs.h - list of KiwiSDR receivers: public list + personal receivers
//
// The public list is read line by line during the download
// (never entirely in memory). Two formats are understood:
//   - the map file of rx.linkfanel.net (kiwisdr_com.js): "key":"value"
//   - the kiwisdr.com/public/ page: <!-- key=value --> then the address as a link
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace srv {

enum Region { PERSO = 0, PROCHES, EUROPE, AMERIQUES, ASIE, OCEANIE, AFRIQUE, NB_REGIONS };

struct Serveur {
    char nom[48];
    char lieu[40];
    char hote[64];
    char mdp[24];
    uint16_t port;
    float lat, lon;
    uint16_t km;
    uint8_t users, umax;
    uint8_t region;
    uint8_t perso;          // added by hand (web portal)
};

const int MAX_PUBLICS = 900;
const int MAX_PERSO = 12;

void init();
const char *nom_region(int r);

// personal receivers (web portal), saved in NVS
int nb_perso();
const Serveur *perso(int i);
bool ajouter_perso(const char *nom, const char *adresse, const char *mdp);
void retirer_perso(int i);

// public list: fed by the network task
void debut_liste();
void ligne_liste(const char *l);
void fin_liste(bool ok);
int nb_publics();
uint32_t age_liste_ms();        // since the last successful download (0xFFFFFFFF = never)
const char *etat_liste();
void noter_etat(const char *t);  // free message (reason of a failure, SD card copy...)

// view filtered and sorted by distance (interface)
int filtrer(int region, const Serveur **sortie, int nmax);
void recalculer_distances();    // after a change of position

// search in all regions (name, place, address); several words = all present;
// case- and accent-insensitive. Sorted like filtrer().
int chercher(const char *texte, const Serveur **sortie, int nmax);

// free public receiver nearest to a point (transmitter of a station), nullptr if none
// exclu (optional) rules out other hosts (receivers that just failed)
const Serveur *plus_proche_libre(float lat, float lon, uint16_t *km, const char *sauf_hote = nullptr,
                                 bool (*exclu)(const char *hote) = nullptr);

// tools: lower case without accents (search); distance in km
void plier(const char *src, char *dst, size_t n);
uint16_t distance_km(float la1, float lo1, float la2, float lo2);

// "http://host:8073/" -> host, port
bool analyser_adresse(const char *a, char *hote, size_t nh, uint16_t *port);

}  // namespace srv

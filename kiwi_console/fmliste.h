// fmliste.h - list of the public FM receivers of the FM-DX Webserver network
//
// Source: https://servers.fmdx.org/api/ (JSON of about 300 KB, a single line).
// The JSON is parsed while downloading: only one server at a time
// is kept in a buffer, then summarised in the array (PSRAM).
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace fml {

struct ServeurFM {
    char nom[48];
    char ville[32];
    char pays[28];          // country name
    char code[4];           // "fr", "de"...
    char url[100];          // "https://paris-headlesstef.example.com/"
    char plage[24];         // "87.5 - 108 MHz" (may be empty)
    float lat, lon;
    uint16_t km;            // distance from the set position (65000 = unknown)
    uint16_t kbps;          // MP3 sound quality
    uint8_t etat;           // 1 available, 2 locked (listen only), 0 unreachable
};

const int MAX_FM = 800;
extern const char *const URL_LISTE;

void debut_liste();
void octets(const char *d, size_t n);       // piece of the downloaded JSON
void fin_liste(bool ok);
void echec(const char *raison);             // download impossible: reason shown
void noter_incomplete();                     // the download was cut (waited too long): list may be partial
int nb();
const char *etat_liste();
void recalculer_distances();

// search (name, town, country; without capitals or accents); empty text = all.
// Sort: available and locked by distance, unreachable at the end.
int chercher(const char *texte, const ServeurFM **sortie, int nmax);
const ServeurFM *serveur_url(const char *url);

// small JSON tools (value of a key in a JSON text; strings decoded as UTF-8)
void json_chaine(const char *json, const char *cle, char *dst, size_t n);
double json_nombre(const char *json, const char *cle, double defaut);
bool json_vrai(const char *json, const char *cle);

// "https://hote:port/chemin/" -> host, port, encrypted, base path ("/chemin/")
bool analyser_url(const char *url, char *hote, size_t nh, uint16_t *port, bool *tls, char *base, size_t nb);

}  // namespace fml

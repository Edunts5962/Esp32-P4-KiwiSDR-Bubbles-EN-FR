// webradio.h - Internet radios: search in the free radio-browser.info directory, playback of
// MP3 (minimp3) and AAC / HE-AAC (Helix decoder from RealNetworks) streams, track title (ICY metadata), favourites.
// The platform network task opens the streams and passes the bytes here; the sound goes into the same buffer
// as the receivers' (volume, tone, limiter, anti-dropout).
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace wr {

struct Station {
    char nom[56];
    char url[200];
    char codec[8];           // "MP3", "AAC", "AAC+"
    uint16_t kbps;
    char pays[3];            // ISO code (FR, BE...)
    char genres[48];
};

enum Etat { ARRET = 0, CONNEXION, LECTURE, ERREUR };

void init();

// ---- search (radio-browser.info directory)
void chercher(const char *nom, const char *pays, const char *genre);   // empty: no filter
bool recherche_en_cours();
int nb_resultats();
const Station &resultat(int i);
const char *recherche_texte();                // what was searched (for the display)
uint32_t version_resultats();
// for the platform
bool requete(char *url, size_t n);           // a search to do? (URL to download)
void resultats_debut();
void resultats_octets(const char *b, size_t n);
void resultats_fin(bool ok);

// ---- playback
void jouer(const Station &s);
void arreter();
bool actif();                                 // a station is requested (connection or playback)
Etat etat();
const char *message();
const Station &en_cours();
const char *titre();                          // track title (ICY), empty otherwise
uint32_t version_titre();
const char *format();                         // e.g. "AAC+ 64 kb/s · 44,1 kHz"
// for the platform
bool a_ouvrir(char *url, size_t n, uint32_t *generation);   // a station to open?
bool continuer(uint32_t generation);          // false: the station changed or we stop
void flux_debut(const char *type_contenu, int metaint, const char *icy_nom);
void flux_octets(const uint8_t *b, size_t n);
void flux_fin(const char *erreur);            // nullptr: normal end (reconnect)

// ---- favourites (NVS "wrfav")
const int MAX_FAV = 16;
int nb_favoris();
const Station &favori(int i);
bool est_favori(const char *url);
void basculer_favori(const Station &s);
void retirer_favori(int i);

// countries and genres offered on the screen (without keyboard)
const int NB_RAPIDES = 6;
extern const char *const RAPIDES_NOM[NB_RAPIDES];

}  // namespace wr

// interface.h - touch screens of the KiwiSDR client (320 x 240)
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace ui {

void init();
void second_doigt(bool present, int x, int y);   // to call before toucher() (pinch: bandwidth)
void toucher(bool appui, int x, int y);   // at each frame: finger state
void image(uint32_t ms);                  // draws a complete frame in gfx::fb
void message(const char *texte);          // temporary banner

// ---- for the web portal (other task) ----
// the orders are queued and executed by the interface at the next frame
void commande(const char *ordre);
int exp_bulle(int i, int *x, int *y, const char **nom);   // simulator, bubble i of the Exploration mode (returns the count)
void ouvrir_ecran(int e);       // screen number (E_RADIO = 0 ... E_WEBRADIO = 14), for the simulator
bool suit_page_web();                         // the screen follows the tabs of the web page
// "Quoi écouter": suggestions of the category (quoi::OC...), sorted as on the screen; context: "Soir · Twente";
// done / total: progress of the measurement in progress (0 / 0 otherwise)
struct QuoiWeb { char nom[40]; char detail[64]; char etat[24]; double a, b; uint8_t genre, niveau, dispo, mesure; };
int quoi_web(int cat, QuoiWeb *dst, int nmax, char *contexte, size_t nc, int *fait, int *total);
// v0.14: tone (dB), night mode (0 off, 1 = 1 min, 2 = 5 min, 3 = 15 min)
void options2(int *graves, int *aigus, int *nuit, int *cwtxt);   // cwtxt: Morse text on the Radio screen in CW
// listening log: the last listenings (most recent first); cours: the listening in progress (f = 0 if there is none)
struct EcouteWeb { char quand[16]; double f; uint8_t mode; uint16_t duree_s; int16_t rssi; char rx[32]; char quoi[32]; };
int journal_web(EcouteWeb *dst, int nmax, EcouteWeb *cours);
void options(int *squelch, int *sam, int *reprise, int *vox, int *muet);   // v0.13: squelch 0..3, synchronous AM, auto resume, voice-triggered recording; muet: the squelch mutes the sound
int signal_bruit();
int ft8_bande_web();                          // FT8 band listened to (-1: none)                           // v0.16: signal-to-noise ratio in dB (-1 unknown)
int nb_favoris();
bool favori(int i, double *khz, int *mode, char *nom, int nn, char *hote, int nh);
int nb_presets();
const char *preset(int i, double *khz, int *mode);
float images_par_seconde();
bool moniteur_actif();                        // overlay monitor on
int numero_ecran();                           // displayed screen (black box)
const char *nom_ecran(int n);                 // its name ("Radio", "Décodeurs"...)
void scan_etat(int *sens, int *ecoute, int *reste_s, int *sensibilite);   // autoscan (direction 0 = stop)
int scan_vitesse();                           // 1..4 during a scan, 0 otherwise
bool scan_liste(char *canal, int n);
int canal_etat(double khz);                   // VHF channel: 2 in the current band, 1 other band of the receiver, 0 not received
int scan_fm(int *vitesse, int *reste_s);       // FM autoscan: direction (0 = stop), speed, seconds of listening left
int fm_trouvees(float *mhz, float *sig, char (*ps)[10], int nmax);   // stations found by the FM autoscan          // scan of the list of VHF channels in progress (channel listened to or count)

}  // namespace ui

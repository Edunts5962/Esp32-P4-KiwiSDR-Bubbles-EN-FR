// kiwi.h - KiwiSDR protocol client (WebSocket), without hardware dependency
//
// Two WebSocket connections to the same receiver, with the same timestamp:
//   /<timestamp>/SND: the sound (12 kHz, IMA-ADPCM compressed) + S-meter
//   /<timestamp>/W/F: the waterfall (1024 points per line)
// The commands are "SET ..." texts (see kiwiclient, the official Python
// client: github.com/jks-prv/kiwiclient). This module builds the messages
// to send and decodes the ones that arrive; kiwi_console.ino (or the simulator)
// takes care of the sockets.
//
// Sharing rule: the interface (core 1) only calls connecter(),
// deconnecter(), regler*() and the state readings; the network task (core 0)
// calls everything else.
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace kw {

enum Etat { ARRET = 0, CONNEXION, ATTENTE, ACTIF, OCCUPE, REFUS, PANNE, PERDU };
enum Canal { SND = 0, WF = 1 };

void init();

// ---- interface side ----
void connecter(const char *hote, uint16_t port, const char *mdp, const char *nom,
               int proto = 0, bool chiffre = false, const char *chemin = "/");   // proto: cfg::KIWI or cfg::OWRX
int protocole();             // cfg::KIWI or cfg::OWRX (requested receiver)
void deconnecter();
void regler();               // frequency / mode / filter (read in cfg::R)
void regler_cascade();       // zoom, centre, speed
// band measurement ("Quoi écouter"): the waterfall looks elsewhere, at maximum speed, without touching the sound
void cascade_forcer(float centre_khz, int zoom);
void cascade_liberer();
bool cascade_forcee();
void regler_agc();
void regler_compression();
void son_compresse_secours(bool oui);   // DMA guard: compressed sound while the DMA reserve is low
bool son_compresse_secours();
bool son_compresse();                   // is the received sound compressed (ADPCM)?
int zoom_max();                         // maximum zoom announced by the server (14 by default)
void agc_am_lent(bool oui);             // Smart RX: slow AGC with hang in AM
void am_synchrone(int bande);  // KiwiSDR: synchronous AM, 0 no, 1 both sidebands ("sam"), 2 upper sideband ("sau"), 3 lower sideband ("sal")
bool am_synchrone();
int am_bande();
// IQ Expert: the KiwiSDR sends raw IQ (16 bits, uncompressed), the board demodulates (AM, SSB, CW)
void cascade_lente(bool oui);     // DMA guard: waterfall slowed down while the DMA reserve is low
bool cascade_lente();
void iq_expert(bool oui);
void nr_local(int n);            // noise reduction done by the board on the KiwiSDR sound (0, 1 soft, 2 strong)
int nr_local();
bool iq_expert_voulu();
bool iq_expert_actif();          // IQ packets are arriving
float iq_accroche();             // AM: 0 envelope .. 1 synchronous locked
float iq_ecart_hz();             // AM: carrier offset followed by the loop
void agc_niveaux(int seuil_db, int gain_man);   // AGC: threshold (-130..-60 dB); without AGC: fixed gain (0..120 dB)
int agc_seuil();
int gain_manuel();
void regler_bruit();         // noise reduction, auto-notch, noise blanker
void anti_parasites_auto(int n);  // noise blanker when the setting is off (0: nothing)

Etat etat();
const char *message();       // state in plain words
const char *nom();           // receiver name
const char *hote();
uint16_t port();
float rssi_dbm();            // S-meter (dBm)
float cascade_centre_khz();  // centre of the DISPLAYED waterfall
bool cascade_geometrie_reelle(); // the position comes from the received lines (otherwise: requested)
void cascade_recentrer();
void cascade_demandee(float *cf, int *zoom);   // centre and zoom requested from the server (simulator)
uint32_t mod_envoyes();          // number of demodulation changes sent (sound log)        // next request centred on the frequency (otherwise the window stays fixed)
float cascade_largeur_khz(); // waterfall width (according to the zoom)
float bande_max_khz();       // 30,000 kHz in general
float bande_min_khz();       // possible frequency offset of the receiver
uint32_t debit_octets();     // bytes received per second
int limite_minutes();        // announced session limit (0 = none)
bool surcharge_adc();

// ---- network side ----
// generation: changes at each (dis)connection request
uint32_t generation();
bool cible(char *hote, size_t nh, uint16_t *port, uint32_t *horodatage, bool *chiffre);   // false = stay disconnected
// WebSocket paths of the channels; returns the number of channels (KiwiSDR: 2 (SND, W/F); OpenWebRX: 1 ("/ws/"))
int chemins(char *ch0, char *ch1, size_t n);
bool rediriger(const char *url);                  // the platform received an HTTP redirection (301/302/307/308)
void ouvert(int canal);
void ferme(int canal);
void recu(int canal, const uint8_t *d, size_t n);
bool sortant(int canal, char *buf, size_t n);  // next message to send
void tic(uint32_t ms);

// station names (KiwiSDR labels: EiBi, community or owner's list)
struct Marqueur { float khz; uint8_t mode; char nom[30]; };
const int MAX_MARQUEURS = 48;
int marqueurs(Marqueur *dst, int nmax);    // copy; returns the number
uint32_t version_marqueurs();
void regler_etiquettes();
// connection log (shown in place of the waterfall during the connection)
enum { J_COURS = 0, J_OK, J_ECHEC };
struct LigneJ { char t[56]; uint8_t e; };
const int MAX_J = 10;
int journal(LigneJ *dst, int nmax);          // the lines, from oldest to most recent
bool journal_visible();                       // to show in place of the waterfall
void echec_ouverture(int canal, const char *raison);   // platform: WebSocket impossible to open
bool sans_cascade();                       // the receiver sends no waterfall to our channel (too many listeners)
int canal_rx();
int canaux_cascade();
void diag_cascade(uint32_t *trames, uint32_t *taille, uint32_t *autres, uint8_t *debut8);   // diagnostics (resets)
// totals since start-up (never reset) and time of the last sound packet
void diag_flux(uint32_t *paquets_son, uint32_t *t_dernier_son_ms, uint32_t *trames_cascade);
// dead link (nothing comes any more): new session to the same receiver, same frequency and same mode
// (sent again automatically when the session is ready). Called by the network task. false if nothing to restart.
bool relancer(const char *raison);

// search in the EiBi database of the connected receiver (broadcasts on the air right now).
// The receiver is queried by frequency slices; the results arrive as they come.
struct Eibi { float khz; uint8_t mode; char nom[40]; char note[40]; };
const int MAX_EIBI = 150;
enum { EIBI_RIEN = 0, EIBI_COURS, EIBI_FINI, EIBI_ERREUR };
bool eibi_chercher(const char *texte);       // false if not connected
int eibi_etat(int *avance_pct, const char **erreur);
int eibi_resultats(Eibi *dst, int nmax);

// ---- OpenWebRX: bands (profiles) offered by the receiver ----
struct Profil { char id[64]; char nom[40]; };
const int MAX_PROFILS = 32;
int profils(Profil *dst, int nmax);
int profil_courant();                        // index in profils(), -1 if unknown
void choisir_profil(const char *id);         // changes band (for all the listeners of this receiver)
const char *nom_profil();                    // current band ("" if none)
uint32_t version_profils();
bool plage_profil(const char *id, double *min_khz, double *max_khz);   // range of a band already visited
// status.json of the OpenWebRX receiver: exact range of each band (and position). The platform downloads it
// once per connection: statut_a_demander() gives the address (true only once), statut_json() reads it.
bool statut_a_demander(char *url, size_t n);
int statut_json(const char *j);                 // returns the number of bands whose range is known
uint32_t version_plages();                      // changes when a band range is learnt
void pause_etiquettes(bool pause);              // autoscan: no label request during the scrolling
bool position_recepteur(float *lat, float *lon);                       // announced by the OpenWebRX receiver
// spectrum of the whole band (OpenWebRX only): NB_BANDE points in dB, from bande_min to bande_max;
// returns the number of points (0 if unavailable) and the counter of received spectra
const int NB_BANDE = 2048;
int spectre_bande(const float **db, uint32_t *compte);

// IMA-ADPCM decoder (public for the tests)
struct Adpcm { int index = 0; int prec = 0; int16_t un(uint8_t code); };

}  // namespace kw

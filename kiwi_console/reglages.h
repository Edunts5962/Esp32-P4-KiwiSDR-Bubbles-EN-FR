// reglages.h - settings saved in flash memory (NVS)
#pragma once
#include <stdint.h>

#define KIWI_VERSION "v0.18.1-P4r21b"

namespace cfg {

enum Mode { AM = 0, LSB, USB, CW, FM, WFM, NB_MODES };   // WFM: wide FM (OpenWebRX only)
enum Proto { KIWI = 0, OWRX = 1 };                        // receiver type

struct Reglages {
    uint16_t version;
    uint8_t volume;          // 0..100
    uint8_t luminosite;      // 5..100
    uint8_t agc;             // 0 off, 1 slow, 2 medium, 3 fast
    uint8_t wf_vitesse;      // 1..4
    uint8_t palette;         // 0..3
    uint8_t adpcm;           // compressed audio
    uint8_t ampli_bas;       // speaker amplifier active low
    uint8_t zoom;            // 0..14
    uint8_t mode;            // Mode
    uint8_t pas;             // index in PAS_HZ
    uint16_t tampon_ms;      // target audio buffer
    uint32_t bp[NB_MODES];   // bandwidth per mode (Hz)
    double freq_khz;         // last frequency
    float lat, lon;          // listener position (distances)
    char hote[64];           // last receiver
    uint16_t port;
    char nom[48];
    char mdp[24];
    char url_liste[96];      // address of the public list
    // v0.2: processing done by the KiwiSDR (added at the end: the old settings stay readable)
    uint8_t nr;              // noise reduction: 0 off, 1 soft (LMS), 2 strong (spectral)
    uint8_t notch;           // anti-whistle (auto-notch)
    uint8_t nb;              // noise blanker: 0 off, 1 low, 2 medium, 3 high
    uint8_t limiteur;        // volume limiter on the board
    // v0.3
    uint8_t etiquettes;      // station names on the waterfall: 0 no, 1 EiBi (on the air), 2 community, 3 owner
    // v0.9 (settings version 6): OpenWebRX receivers (VHF/UHF)
    uint8_t proto;           // Proto of the last receiver
    uint8_t chiffre;         // https (wss)
    char chemin[48];         // base path of the address ("/" or "/sdr/")
    char profil[64];         // chosen band (OpenWebRX: "sdr|profile")
};

const double FREQ_MAX_KHZ = 6000000.0;   // 6 GHz (OpenWebRX); the KiwiSDRs stop around 30 MHz

int pas_par_defaut(int mode, double khz = 0);   // index in PAS_HZ suited to the mode (and the frequency)

extern Reglages R;

void charger();
void sauver();               // writes if something changed (frequent calls allowed)
void marquer();              // flags a change to save later
// ecran d'accueil
void pause_sauvegarde(bool p);   // true: the changes of the session are not saved ("Remember" unticked)
bool sauvegarde_en_pause();
void origine();                  // factory settings (keeps receiver, position, frequency, amplifier) and writes at once

extern const int PAS_HZ[];   // tuning step
extern const int NB_PAS;
const char *nom_mode(int m);       // "LSB"
const char *nom_mode_kiwi(int m);  // "lsb"
void bande_passante(int mode, int largeur, int *bas, int *haut);
// In CW, the displayed frequency is the station's (its carrier) and it is heard at NOTE_CW Hz: the filter
// sent to the KiwiSDR is 300..700 Hz above the tuning frequency, which is therefore 0.5 kHz lower.
const int NOTE_CW = 500;
// same filter, but relative to the displayed frequency (filter drawing, measurements in the waterfall)
void bande_passante_ecran(int mode, int l, int *bas, int *haut);
// filter shift (Hz), per mode, to move away from a neighbouring interferer without changing the frequency;
// taken into account by bande_passante(). Not saved: it goes back to 0 at restart.
extern int decal[NB_MODES];
int decal_max(int mode);              // 0: no shift in this mode (FM)
bool gele();
void geler();                         // no more settings writes (restore of a backup, before restarting)
int bp_min(int mode);
int bp_max(int mode);
int bp_origine(int mode);        // original bandwidth of the mode (Hz)

}  // namespace cfg

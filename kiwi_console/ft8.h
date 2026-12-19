// ft8.h - built-in FT8 decoder (receive only), on the ft8_lib library (Karlis Goba, MIT licence).
// The receiver sound (USB, 200 to 3000 Hz) is stored in 15 s periods aligned on UTC time (NTP);
// at the end of each period, a separate task decodes it while the next one is recorded.
#pragma once
#include <stdint.h>

namespace f8 {

struct Message {
    uint32_t periode;        // UTC time of the start of the period (seconds)
    int8_t snr;              // dB in 2500 Hz (as in WSJT-X)
    int8_t dt10;             // offset in tenths of a second
    uint16_t hz;             // audio frequency
    uint8_t cq;              // 1: general call (CQ)
    char texte[36];          // message as is
    char indicatif[14];      // transmitting station (if recognised)
    char loc[7];             // locator (4 characters) if there is one
    float lat, lon;          // centre of the locator square (if loc)
    uint16_t km;             // distance to the receiver (0: unknown)
    const char *pays;        // from the callsign prefix (approximate)
};

void init();
void actif(bool a);                          // records and decodes only when in use
bool actif();
bool en_decodage();                          // a period is being decoded (display slowed down)
int decalage_ms();                           // sound delay learnt from the median DT (ms)
void traiter(const int16_t *s, int n, float fs);   // raw receiver sound (moteur task)
void position(float lat, float lon);         // receiver position, for distances

void tache_un_tour();                        // to call in a loop from a separate task (decoding)

int nb();                                    // messages kept (most recent first)
const Message &message(int i);
uint32_t version();                          // changes with each newly decoded period
void effacer();
int secondes_avant();                        // before the end of the current period (-1: unknown time)
int derniers();                              // messages decoded in the last period
uint32_t duree_ms();                         // time of the last decoding
bool heure_ok();
// measurements of the last decoding (serial monitor)
struct Mesures {
    uint32_t analyse_ms, recherche_ms, decodage_ms;   // sound FFT, candidate search, LDPC decoding
    int candidats;                                    // candidates examined
    int dt10_median;                                  // median offset of the messages (tenths of s), 0 if none
    uint32_t sautees;                                 // periods not decoded (previous decoding not finished)
};
Mesures mesures();

// core, also used by the test bench: decodes 15 s of sound at 12 kHz
int decoder(const int16_t *x, int n, uint32_t periode, Message *sortie, int max);

// utilities
bool locator(const char *loc, float *lat, float *lon);
const char *pays(const char *indicatif);

// usual FT8 frequencies (kHz)
const int NB_BANDES = 11;
extern const int BANDES_KHZ[NB_BANDES];
extern const char *const BANDES_NOM[NB_BANDES];

}  // namespace f8

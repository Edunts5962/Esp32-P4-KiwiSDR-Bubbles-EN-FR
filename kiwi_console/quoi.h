// quoi.h - "Quoi écouter": what is most interesting to listen to now
//
// Two levels:
//  - proposer(): a computed estimate, without receiving anything. It starts from the time, the season and the
//    receiver position (sun height): the low bands carry far at night, the high bands
//    by day; in VHF/UHF, it is mostly habits (aviation by day, radio amateurs in the evening).
//  - compter(): the measurement. It is given a spectrum (KiwiSDR waterfall or OpenWebRX band spectrum)
//    and it counts the signals that rise above the noise in a frequency range.
// This file does not depend on the hardware: it also runs in the PC simulator.
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace quoi {

enum { OC = 0, VHF = 1, UHF = 2, TOUT = 3 };                      // categories
enum { RADIOAM = 0, RADIODIF, UTILITAIRE, AVIATION, MARINE, TALKIE, RADIO_FM };   // kind (colour of the dot)

struct Sugg {
    char nom[40];           // "40 m · radioamateurs"
    char detail[64];        // "7 000 – 7 200 kHz · LSB · longue distance"
    char etat[20];          // "très actif", "continu", "fermée"...
    double a, b;            // range in kHz (a == b: a single frequency)
    double f;               // frequency to tune
    float larg;             // usual width of a signal (kHz), to count them
    uint8_t mode;           // cfg::Mode
    uint8_t genre;
    uint8_t cat;            // OC, VHF or UHF
    uint8_t niveau;         // 0 (nothing to expect) .. 5 (very active)
    uint8_t continu;        // looping broadcast (ATIS, VOLMET, FM radio)
};

struct Contexte {
    uint32_t epoch;         // UTC time in seconds since 1970; 0 = unknown
    float lat, lon;         // position of the receiver listened to
};

const int MAX_SUGG = 40;

// suggestions of the category, from the most promising to the least promising; returns their number
int proposer(const Contexte &c, int cat, Sugg *dst, int nmax);

// sun height above the horizon (degrees) and solar time (0..24) at this place
float soleil(uint32_t epoch, float lat, float lon);
float heure_solaire(uint32_t epoch, float lon);
const char *moment(const Contexte &c);      // "Matin", "Jour", "Soir", "Nuit" ("" if the time is unknown)

// Measurement: counts the signals of a range [a, b] kHz in a spectrum of n points in dB; point i is at
// f0 + i * kpp kHz. The background noise is the 25th percentile of the whole spectrum; a signal exceeds it by
// seuil_db. A signal wider than larg kHz counts as several. Returns the number of signals
// (-1 if the range is not in the spectrum); f_fort = frequency of the strongest.
int compter(const float *db, int n, double f0, double kpp, double a, double b, float seuil_db, float larg,
            double *f_fort, float *db_au_dessus);
int niveau_mesure(int signaux);             // number of signals -> 0..5

// Propagation of the day (NOAA, Space Weather Prediction Center):
//   solar flux at 10.7 cm: the higher it is, the better the high bands (14 MHz and up) get through;
//   Kp index (0..9): from 5, magnetic storm, shortwave gets through badly.
// The platform downloads both files (a_demander / reponse) every 3 hours.
extern const char *const URL_FLUX;
extern const char *const URL_KP;
bool solaire_a_demander(uint32_t ms);       // true: download URL_FLUX and URL_KP then call solaire_reponse()
void solaire_reponse(const char *json_flux, const char *json_kp, uint32_t ms);
bool solaire(float *flux, float *kp);       // false if unknown (unknown value: -1)
void solaire_fixer(float flux, float kp);   // tests
bool lire_flux(const char *json, float *flux);   // analysis (exposed for the tests)
bool lire_kp(const char *json, float *kp);

}  // namespace quoi

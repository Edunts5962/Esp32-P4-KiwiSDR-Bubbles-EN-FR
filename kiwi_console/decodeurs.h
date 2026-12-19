// decodeurs.h - built-in decoders: Morse (CW), radio teletype (RTTY), weather
// facsimile (FAX). They read the raw KiwiSDR sound (~12 kHz) in the
// "moteur" task; the interface reads their results.
#pragma once
#include <stdint.h>

namespace dec {

enum { CW = 0, RTTY, FAX, FT8, NB };          // FT8: see ft8.h (decoding in 15 s periods)

void init();
void choisir(int m);
int choisi();
void actif(bool a);                         // decoding only on the Decoders screen
void traiter(const int16_t *s, int n, float fs);

void effacer();
void caler();                               // tone search / new image
void regler_tonalite(float hz);             // manual choice (touch the preview)
void inverser();
bool inverse();
void vitesse_suivante();                    // RTTY: 45.45 / 50 / 75 baud
void shift_suivant();                       // RTTY: 170 / 425 / 450 / 850 Hz

const char *texte();                        // last decoded characters
uint32_t version_texte();
const char *info1();                        // e.g. "18 mots/min"
const char *info2();                        // e.g. "Tonalité 700 Hz"
bool cale();                                // signal locked
float tonalite_hz();                        // CW: note; RTTY: centre; FAX: 1900

// sound preview (0..3 kHz): lines of SP_N levels 0..255
const int SP_N = 128;
const int SP_H = 48;
const uint8_t *spectre(int age);
float hz_par_point();

// FAX: greyscale image, FAX_L points per line
const int FAX_L = 320;
const int FAX_H = 480;
const uint8_t *fax_ligne(int age);
int fax_nb_lignes();
void fax_decaler(int px);

bool sauver(char *nom, int n);              // on the SD card: text or BMP image

}  // namespace dec

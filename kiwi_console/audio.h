// audio.h - audio buffer between the network (KiwiSDR, ~12 kHz) and the codec
// (48 kHz stereo). A single producer (network task), a single consumer
// (I2S task): no lock. The resampling follows the real rate of the
// KiwiSDR and gently corrects the drift to keep the buffer stable.
#pragma once
#include <stdint.h>

namespace aud {

const int FS_SORTIE = 48000;

void init();
void vider();                                   // new connection: start again from zero
void debit_entree(float hz);                    // "sample_rate" announced by the KiwiSDR
float debit();
void pousser(const int16_t *s, int n);          // samples received (network task)
void lire_sortie(int16_t *stereo, int trames);  // I2S task: always fills (silence if empty)
// local filter of the KiwiSDR sound (DSP): 0 none, 1 voice, 2 music, 3 CW (around the note)
enum { DSP_AUCUN = 0, DSP_VOIX, DSP_MUSIQUE, DSP_CW };
const float NOTE_CW_HZ = 500.0f;
void filtre_local(int f);
int filtre_local();
void reserve_visee(int ms);
void accord();                                  // the finger is tuning: short buffer for 0.8 s
bool en_accord();                     // chosen buffer (Settings): the minimum
int reserve_auto_ms();                          // what the buffer added by itself (irregular network)
int reserve_ms();                               // what is waiting to be played
bool en_lecture();                              // false while buffering
uint32_t coupures();                            // number of underruns (network too slow)
int niveau_crete();                             // 0..100, VU meter
void limiteur(bool oui);
// slow leveller of the KiwiSDR sound (in AM, the KiwiSDR AGC sets the carrier: the modulation comes out weak);
// +0 to +18 dB, rises 3 dB/s, falls 20 dB/s, does not rise on silence
void niveleur(bool oui);
// sound statistics since the last call (log every 10 s), then reset
struct Bilan { int res_min_ms, res_max_ms; uint32_t coupures, sauts, silences; float corr_min, corr_max, lim_min_db, niv_db; };
void bilan(Bilan *b);
void tonalite(int graves_db, int aigus_db);     // -8 .. +8 dB; bass: below 250 Hz, treble: above 2.5 kHz
void silence(bool oui);                         // squelch: mutes the loudspeaker smoothly (the raw sound is not touched)
bool silence();
void gain_kiwi(int niveau);      // 0 normal, 1 loud (+6 dB), 2 very loud (+12 dB); KiwiSDR sound only
int gain_kiwi();                        // automatically lowers passages that are too loud

// reading of the raw samples (decoders, recording): each
// reader keeps its own cursor. Returns the number read (0 if nothing new).
uint32_t curseur_brut();
int lire_brut(uint32_t &curseur, int16_t *dst, int nmax);

}  // namespace aud

// moteur.h - background work ("moteur" task): decoders and WAV
// recording, fed by the raw KiwiSDR sound. Everything that writes to the SD card
// goes through here (a single task touches the files).
#pragma once
#include <stdint.h>

namespace mot {

void init();
uint32_t etape(uint32_t ms);          // to call in a loop; returns the advised wait (ms)

// sound recording (mono 16-bit WAV at the KiwiSDR rate)
void enregistrer(bool oui);
bool enregistre();
// voice-triggered recording: only the passes with a signal are written; a text log
// (/kiwi/rec_....txt: time, frequency, duration of each pass) is written at the end
void voix(bool oui);                  // mode chosen before starting the recording
bool voix();
void signal_present(bool oui, const char *quoi);   // at each frame: is there a signal? quoi: "145,500 MHz FM"
uint32_t duree_ecrite_s();            // sound really written
uint32_t duree_s();

// saving of the current decoder (text or image)
void sauver_decodage();

// last report to display ("Enregistré : /kiwi/..."); empty if nothing new
bool compte_rendu(char *s, int n);

}  // namespace mot

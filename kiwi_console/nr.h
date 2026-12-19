// nr.h - noise reduction done by the board (sound of the OpenWebRX receivers, which have none)
// Method: sliding spectrum (256 points, half overlap), noise estimated continuously
// (minimum tracked per frequency band), "decision-directed" Wiener gain (little musical noise).
// Added delay: 256 samples (21 ms at 12 kHz).
#pragma once
#include <stdint.h>

namespace nr {

void niveau(int n);                 // 0 off, 1 soft, 2 strong
int niveau();
void raz();                         // new frequency: the noise is re-learnt (without cutting the sound)
void vider();                       // new connection: everything starts from zero
void traiter(int16_t *x, int n);    // in place (same number of samples out)

}  // namespace nr

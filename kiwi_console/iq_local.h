// iq_local.h - "IQ Expert": demodulation on the board from the KiwiSDR IQ stream
//
// The KiwiSDR then sends the complex samples (I, Q) in 16 bits, uncompressed, already filtered by
// the chosen bandwidth. The board does by itself:
//  - AM: synchronous detection by phase-locked loop (PLL) on the carrier; as long as the loop
//    is not locked (weak signal, vanishing carrier), it slides smoothly towards envelope
//    detection. A single sideband (upper/lower) is chosen through the bandwidth sent to the server.
//  - SSB / CW: real part of the complex signal (the server filter keeps only one sideband).
//  - level: small output AGC (the IQ level depends on the signal).
// This file does not depend on the hardware: it also runs in the PC simulator and in the tests.
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace iql {

const size_t ENTETE = 20;          // "SND" + flags + sequence + S-meter (10) + GPS (10)
const uint8_t DRAPEAU_IQ = 0x08, DRAPEAU_PETIT_BOUTISTE = 0x80;

// number of I/Q pairs in an SND packet (0: not a valid IQ packet)
size_t paires(const uint8_t *d, size_t n);

class Demod {
public:
    // mode: cfg::AM (0), LSB (1), USB (2), CW (3); fs: stream rate (Hz)
    void regler(int mode, float fs);
    void raz();
    // decodes a complete IQ SND packet into out (cap samples); returns the number of samples
    int decoder(const uint8_t *d, size_t n, int16_t *out, int cap);
    int16_t echantillon(float i, float q);
    float accroche() const { return m_blend; }       // 0 (envelope) .. 1 (synchronous locked)
    float ecart_hz() const;                          // carrier offset seen by the loop (Hz)
private:
    int m_mode = -1;
    float m_fs = 12000;
    // PLL
    float m_phase = 0, m_omega = 0, m_alpha = 0, m_beta = 0, m_omax = 0;
    float m_qual = 0, m_blend = 0;
    float m_cr = 0, m_ci = 0, m_k_car = 0;           // filtered carrier (phase detector)
    float m_dc_env = 0, m_dc_sync = 0, m_k_dc = 0;
    bool m_init = false;
    // output AGC
    float m_env = 0, m_gain = 1;
};

}  // namespace iql

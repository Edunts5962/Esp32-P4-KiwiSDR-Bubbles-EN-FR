// garde_adpcm.h - watch over the KiwiSDR compressed sound (IMA-ADPCM).
//
// In compressed mode, the KiwiSDR sends the difference between each sample and the previous one. If the board's
// decoder slips once relative to the server, it never realigns on its own: the sound
// drifts towards a constant or saturated level (silence after the limiter), or becomes tiny (shifted
// quantisation step). A real radio signal never does that for half a second.
// This guard looks at the decoded sound in windows of about 0.5 s and reports:
//   1: constant level, stuck on one side (2 windows in a row, ~1 s); a loud sound, even saturated,
//       goes through zero and is not concerned
//   2: sound suddenly 6 times weaker (-15 dB) than before for ~2 s, while the S-meter did not move
//       (shifted quantisation step: the decoded sound becomes tiny)
// After an alert, it only triggers again after a normal window (no repeated alerts
// if the sound really is like that), and the usual level is learnt again. It also is at each change
// of frequency, mode, filter or AGC (raz()).
#pragma once
#include <stdint.h>
#include <math.h>

struct GardeAdpcm {
    int fenetre = 6000;          // samples per window (~0.5 s at 12 kHz)
    int n = 0;
    double somme = 0, somme2 = 0;
    int sat = 0, pos = 0, neg = 0;
    int mauvais = 0, calme = 0;
    float ref = 0, ref_rssi = 0;  // usual level of the sound and of the S-meter (slow averages of the normal windows)
    bool attente_normal = false; // an alert happened: wait for a normal window before the next one
    // last window (diagnostics)
    float moyenne = 0, ecart = 0, efficace = 0, part_sat = 0;

    void raz()
    {
        n = 0; somme = somme2 = 0; sat = pos = neg = 0; mauvais = calme = 0; attente_normal = false;
        ref = 0; ref_rssi = 0;
    }

    // x: decoded samples; rssi: S-meter (dBm). Return: 0 nothing, 1 or 2: alert.
    int ajouter(const int16_t *x, int k, float rssi)
    {
        for (int i = 0; i < k; i++) {
            int v = x[i];
            somme += v;
            somme2 += (double)v * v;
            if (v >= 32000 || v <= -32000) sat++;
            if (v > 0) pos++; else if (v < 0) neg++;
        }
        n += k;
        if (n < fenetre) return 0;
        moyenne = (float)(somme / n);
        double var = somme2 / n - (somme / n) * (somme / n);
        ecart = (float)sqrt(var > 0 ? var : 0);
        efficace = (float)sqrt(somme2 / n);
        part_sat = (float)sat / n;
        float un_cote = (float)(moyenne > 0 ? pos : neg) / n;   // share of the samples on the side of the mean
        n = 0; somme = somme2 = 0; sat = pos = neg = 0;

        bool continu = fabsf(moyenne) > 8000.0f && (ecart < 3000.0f || un_cote > 0.97f);
        bool sature = false;                                    // (saturation alone is not a sign: loud sound)
        bool meme_signal = ref_rssi != 0 && fabsf(rssi - ref_rssi) < 6.0f;
        bool faible = ref > 300.0f && efficace < ref / 6.0f && meme_signal;
        bool normal = !continu && !sature && efficace > 200.0f && !faible;
        if (normal && fabsf(moyenne) < efficace / 2) {  // usual level: slow average (~5 s), sound without a constant level
            ref = ref ? ref * 0.9f + efficace * 0.1f : efficace;
            ref_rssi = ref_rssi ? ref_rssi * 0.9f + rssi * 0.1f : rssi;
        }
        if (normal) attente_normal = false;
        if (attente_normal) { mauvais = calme = 0; return 0; }
        mauvais = (continu || sature) ? mauvais + 1 : 0;
        calme = faible ? calme + 1 : 0;
        if (mauvais >= 2) { mauvais = calme = 0; attente_normal = true; ref = ref_rssi = 0; return 1; }
        if (calme >= 4) { mauvais = calme = 0; attente_normal = true; ref = ref_rssi = 0; return 2; }
        return 0;
    }
};

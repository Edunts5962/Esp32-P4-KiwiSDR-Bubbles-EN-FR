// nr.cpp - see nr.h
#include "nr.h"
#include "plateforme.h"
#include <math.h>
#include <string.h>

namespace nr {

static const int NF = 256, H = NF / 2, NB = NF / 2 + 1;
static volatile int s_niv = 0;
static volatile bool s_raz = true;
static volatile bool s_reapprendre = false;

static PS_TAB(float, s_fen, [NF]);                // square-root Hann: analysis and synthesis (exact reconstruction)
static PS_TAB(float, s_cos, [NF / 2]); static PS_TAB(float, s_sin, [NF / 2]);
static bool s_init = false;

static PS_TAB(float, s_prec, [H]); static PS_TAB(float, s_neuf, [H]);     // input half-frames
static PS_TAB(float, s_sortie, [H]); static PS_TAB(float, s_queue, [H]);  // output ready, overlap to add
static int s_h = 0;
static PS_TAB(float, s_pl, [NB]);                 // smoothed power
static PS_TAB(float, s_bruit, [NB]);              // estimated noise
static PS_TAB(float, s_g2, [NB]);                 // previous gain squared x previous a posteriori SNR (decision-directed)
static PS_TAB(float, s_gain, [NB]);
static int s_trames = 0;

void niveau(int n) { n = n < 0 ? 0 : (n > 2 ? 2 : n); if (n != s_niv) { s_niv = n; s_raz = true; } }
int niveau() { return s_niv; }
void raz() { s_reapprendre = true; }
void vider() { s_raz = true; }

static void preparer()
{
    for (int i = 0; i < NF; i++) s_fen[i] = sqrtf(0.5f - 0.5f * cosf(2 * (float)M_PI * i / NF));
    for (int i = 0; i < NF / 2; i++) { s_cos[i] = cosf(2 * (float)M_PI * i / NF); s_sin[i] = -sinf(2 * (float)M_PI * i / NF); }
    s_init = true;
}

static void fft(float *re, float *im, bool inverse)
{
    for (int i = 1, j = 0; i < NF; i++) {             // permutation
        int b = NF >> 1;
        for (; j & b; b >>= 1) j ^= b;
        j |= b;
        if (i < j) { float t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (int l = 2; l <= NF; l <<= 1) {
        int pas = NF / l;
        for (int i = 0; i < NF; i += l)
            for (int k = 0; k < l / 2; k++) {
                float c = s_cos[k * pas], s = inverse ? -s_sin[k * pas] : s_sin[k * pas];
                float xr = re[i + k + l / 2] * c - im[i + k + l / 2] * s;
                float xi = re[i + k + l / 2] * s + im[i + k + l / 2] * c;
                re[i + k + l / 2] = re[i + k] - xr; im[i + k + l / 2] = im[i + k] - xi;
                re[i + k] += xr; im[i + k] += xi;
            }
    }
}

// gains of one frame (also used by the test bench)
static void calculer_gains(const float *re, const float *im)
{
    const float plancher = s_niv >= 2 ? 0.10f : 0.22f;      // -20 dB / -13 dB: never total silence (natural sound)
    const float surest = s_niv >= 2 ? 1.6f : 1.1f;          // the noise counts a little more in "strong"
    for (int k = 0; k < NB; k++) {
        float p = re[k] * re[k] + im[k] * im[k] + 1e-3f;
        if (s_trames == 0) { s_pl[k] = p; s_bruit[k] = p; s_g2[k] = 1; }
        s_pl[k] = 0.8f * s_pl[k] + 0.2f * p;
        // noise: follows drops quickly, rises slowly (~ +2 dB/s at 12 kHz); fast learning at the start
        if (s_trames < 30) s_bruit[k] = s_bruit[k] < s_pl[k] ? 0.7f * s_bruit[k] + 0.3f * s_pl[k] : s_pl[k];
        else if (s_pl[k] < s_bruit[k]) s_bruit[k] = 0.9f * s_bruit[k] + 0.1f * s_pl[k];
        else s_bruit[k] *= 1.005f;
        float n = s_bruit[k] * surest;
        float post = p / n;
        float prio = 0.97f * s_g2[k] + 0.03f * (post > 1 ? post - 1 : 0);
        float g = prio / (1 + prio);
        if (g < plancher) g = plancher;
        s_gain[k] = g;
        s_g2[k] = g * g * post;
    }
    // light smoothing between neighbouring bands: less "chirping"
    float a = s_gain[0];
    for (int k = 1; k < NB - 1; k++) { float b = s_gain[k]; s_gain[k] = 0.25f * a + 0.5f * b + 0.25f * s_gain[k + 1]; a = b; }
    s_trames++;
}

static void trame()
{
    float re[NF], im[NF];
    for (int i = 0; i < H; i++) { re[i] = s_prec[i] * s_fen[i]; re[i + H] = s_neuf[i] * s_fen[i + H]; }
    memset(im, 0, sizeof im);
    fft(re, im, false);
    calculer_gains(re, im);
    for (int k = 0; k < NB; k++) { re[k] *= s_gain[k]; im[k] *= s_gain[k]; }
    for (int k = 1; k < NF / 2; k++) { re[NF - k] = re[k]; im[NF - k] = -im[k]; }   // spectrum of a real signal
    fft(re, im, true);
    for (int i = 0; i < H; i++) {
        s_sortie[i] = s_queue[i] + re[i] * s_fen[i] / NF;
        s_queue[i] = re[i + H] * s_fen[i + H] / NF;
    }
    memcpy(s_prec, s_neuf, sizeof s_prec);
}

void traiter(int16_t *x, int n)
{
    if (!s_init) preparer();
    if (s_raz) {
        s_raz = false;
        memset(s_prec, 0, sizeof s_prec); memset(s_neuf, 0, sizeof s_neuf);
        memset(s_sortie, 0, sizeof s_sortie); memset(s_queue, 0, sizeof s_queue);
        s_h = 0; s_trames = 0;
    }
    if (s_reapprendre) { s_reapprendre = false; s_trames = 0; }   // the sound carries on, only the noise is re-learnt
    if (!s_niv) return;
    for (int i = 0; i < n; i++) {
        float y = s_sortie[s_h];
        s_neuf[s_h] = x[i];
        if (++s_h == H) { s_h = 0; trame(); }
        if (y > 32767) y = 32767;
        if (y < -32768) y = -32768;
        x[i] = (int16_t)lrintf(y);
    }
}

}  // namespace nr

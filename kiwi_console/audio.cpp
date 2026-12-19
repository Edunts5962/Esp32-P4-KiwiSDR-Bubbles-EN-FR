// audio.cpp - buffer, 12 kHz -> 48 kHz resampling, soft filter
#include "audio.h"
#include "plateforme.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

namespace aud {

static const uint32_t N = 262144;              // ~5 s at 48 kHz (FM), ~20 s at 12 kHz; in PSRAM
static const uint32_t MASQUE = N - 1;
static int16_t *s_anneau = nullptr;
static volatile uint32_t s_ecrit = 0;          // total written (producer)
static volatile uint32_t s_lu = 0;             // integer read position (consumer)
static volatile float s_fs = 12000.0f;
static volatile int s_vise_ms = 350;
static volatile bool s_lecture = false;
static volatile bool s_raz = false;
static volatile uint32_t s_coupures = 0;
static volatile int s_crete = 0;
// adaptive buffer: each close dropout makes it larger, a long quiet period makes it smaller
static volatile int s_extra_ms = 0;
static uint32_t s_t_coupure = 0, s_t_calme = 0;
static const int EXTRA_MAX = 1000;          // at most 1 s more: beyond that, a frequency change would be heard too late
// fade (5 ms): the sound never stops or restarts abruptly
static float s_fondu = 0;
static float s_dernier = 0;
static bool s_saut = false;                     // catch-up requested (done once the sound has faded down)

static double s_frac = 0;                      // fractional phase (consumer)
static float s_corr = 1.0f;
static float s_lp1 = 0, s_lp2 = 0;             // low-pass filter (resampling images): FM and fallback
// windowed sinc interpolation (Blackman), 32 taps, 128 phases + interpolation between phases.
// Cut-off at 0.45 x the input rate (5.4 kHz for 12 kHz): treble is kept, images at 12 kHz are
// strongly attenuated. Before: linear interpolation + 2 poles (~3.6 kHz at -3 dB: muffled sound, a little grain).
// Table computed at start-up, in PSRAM (16.5 KB), never in internal RAM.
static const int FIR_PTS = 32, FIR_G = 15, FIR_PH = 128;    // taps, taps to the left of the current sample
static float *s_fir = nullptr;                              // [FIR_PH + 1][FIR_PTS]
static void fir_init()
{
    if (s_fir) return;
    s_fir = (float *)plat_malloc_ps((FIR_PH + 1) * FIR_PTS * sizeof(float));
    if (!s_fir) return;
    const float PI = 3.14159265358979f, FC = 0.9f;          // 2 x 0,45
    for (int p = 0; p <= FIR_PH; p++) {
        float fr = (float)p / FIR_PH, somme = 0;
        float *h = s_fir + p * FIR_PTS;
        for (int k = 0; k < FIR_PTS; k++) {
            float t = (float)(k - FIR_G) - fr;              // distance to the wanted instant, in input samples
            float x = PI * FC * t;
            float sinc = fabsf(x) < 1e-6f ? 1.0f : sinf(x) / x;
            float u = t / 16.0f;                            // window over +-16 samples
            float w = fabsf(u) >= 1.0f ? 0.0f : 0.42f + 0.5f * cosf(PI * u) + 0.08f * cosf(2 * PI * u);
            h[k] = FC * sinc * w;
            somme += h[k];
        }
        if (somme > 1e-6f) for (int k = 0; k < FIR_PTS; k++) h[k] /= somme;   // gain 1 at zero frequency
    }
}
// sound value at the read instant + fr (0 <= fr < 1)
static inline float fir_lire(uint32_t lu, float fr)
{
    float pf = fr * FIR_PH;
    int p = (int)pf;
    if (p >= FIR_PH) p = FIR_PH - 1;
    float b = pf - p;
    const float *h0 = s_fir + p * FIR_PTS, *h1 = h0 + FIR_PTS;
    uint32_t d = lu - FIR_G;
    float y0 = 0, y1 = 0;
    for (int k = 0; k < FIR_PTS; k++) {
        float v = s_anneau[(d + k) & MASQUE];
        y0 += h0[k] * v;
        y1 += h1[k] * v;
    }
    return y0 + (y1 - y0) * b;
}
static uint32_t s_fir_hist = 0;                 // samples already read since the reset (history on the left)
static volatile bool s_limiteur = true;
static float s_env = 0;                         // limiter envelope
static const int RETARD = 96;                   // 2 ms at 48 kHz (look-ahead limiter)
static float s_retard[RETARD] = { 0 };
static int s_ret_i = 0;
static float s_lim_g = 1.0f;

void limiteur(bool oui) { s_limiteur = oui; }
static volatile bool s_niveleur = false;        // off by default (it brought the hiss up)
static float s_niv_g = 1.0f;
void niveleur(bool oui) { s_niveleur = oui; }
// statistics: written by the I2S task, read and reset by the log
static volatile int b_res_min = 1 << 30, b_res_max = 0;
static volatile uint32_t b_sauts = 0, b_sil = 0, b_coup0 = 0;
static volatile float b_corr_min = 9, b_corr_max = 0, b_lim_min = 1;
void bilan(Bilan *b)
{
    b->res_min_ms = b_res_min == (1 << 30) ? -1 : b_res_min;
    b->res_max_ms = b_res_max;
    uint32_t c = s_coupures;
    b->coupures = c - b_coup0; b_coup0 = c;
    b->sauts = b_sauts; b->silences = b_sil;
    b->corr_min = b_corr_min > 8 ? 1 : b_corr_min; b->corr_max = b_corr_max < 0.5f ? 1 : b_corr_max;
    b->lim_min_db = b_lim_min > 0.0001f ? 20.0f * log10f(b_lim_min) : -80;
    b->niv_db = 20.0f * log10f(s_niv_g);
    b_res_min = 1 << 30; b_res_max = 0; b_sauts = 0; b_sil = 0; b_corr_min = 9; b_corr_max = 0; b_lim_min = 1;
}

static volatile int s_gain_niv = 0;
static const float GAINS[3] = { 1.0f, 2.0f, 4.0f };   // 0, +6, +12 dB
void gain_kiwi(int n) { s_gain_niv = n < 0 ? 0 : (n > 2 ? 2 : n); }
int gain_kiwi() { return s_gain_niv; }

void init()
{
    if (!s_anneau) s_anneau = (int16_t *)plat_malloc_ps(N * sizeof(int16_t));
    if (s_anneau) memset(s_anneau, 0, N * sizeof(int16_t));
    fir_init();
}

void vider() { s_raz = true; }
// tuning mode (finger sliding on the waterfall). While the finger moves (and 0.8 s after), the target
// buffer drops to 150 ms and the late sound is skipped with a fade: the tuning is heard almost at once, like
// the needle of an old radio. Then the buffer slowly grows back (playback slowed by 1 % at most, inaudible
// on speech) up to the normal buffer, without a gap.
static volatile uint32_t s_t_accord = 0;
static bool s_remonte = false;
void accord() { uint32_t t = plat_ms(); s_t_accord = t ? t : 1; }
bool en_accord() { return s_t_accord && plat_ms() - s_t_accord < 800; }
void debit_entree(float hz) { if (hz > 4000 && hz < 50000) s_fs = hz; }
float debit() { return s_fs; }
void reserve_visee(int ms) { s_vise_ms = ms < 80 ? 80 : (ms > 2000 ? 2000 : ms); }
int reserve_auto_ms() { return s_extra_ms; }

static void coupure()
{
    uint32_t t = plat_ms();
    s_coupures = s_coupures + 1;
    // two dropouts less than 60 s apart: the network is irregular, keep more lead
    if (s_t_coupure && t - s_t_coupure < 60000 && s_extra_ms < EXTRA_MAX) s_extra_ms = s_extra_ms + (s_extra_ms < 400 ? 200 : 100);
    s_t_coupure = t ? t : 1;
    s_t_calme = s_t_coupure;
}
bool en_lecture() { return s_lecture; }
uint32_t coupures() { return s_coupures; }
int niveau_crete() { return s_crete; }

int reserve_ms()
{
    uint32_t n = s_ecrit - s_lu;
    if (n > N) n = N;
    return (int)(n * 1000.0f / s_fs);
}

void pousser(const int16_t *s, int n)
{
    if (!s_anneau) return;
    uint32_t e = s_ecrit;
    for (int i = 0; i < n; i++) s_anneau[(e + i) & MASQUE] = s[i];
    s_ecrit = e + n;
}

uint32_t curseur_brut() { return s_ecrit; }

int lire_brut(uint32_t &c, int16_t *dst, int nmax)
{
    if (!s_anneau) return 0;
    uint32_t e = s_ecrit;
    if (e - c > N / 2) c = e - N / 4;          // reader too late: skip
    int n = (int)(e - c);
    if (n > nmax) n = nmax;
    for (int i = 0; i < n; i++) dst[i] = s_anneau[(c + i) & MASQUE];
    c += n;
    return n;
}

// ---- tone: two shelving filters (bass 250 Hz, treble 2.5 kHz), at the output rate ----
struct Biquad { float b0, b1, b2, a1, a2, z1, z2; };
static Biquad s_grave = { 1, 0, 0, 0, 0, 0, 0 }, s_aigu = { 1, 0, 0, 0, 0, 0, 0 };
static volatile bool s_ton = false;
static void plateau(Biquad &q, float f0, float gain_db, bool haut)
{
    float A = powf(10.0f, gain_db / 40.0f), w = 2 * 3.14159265f * f0 / FS_SORTIE;
    float c = cosf(w), s = sinf(w), al = s / 2 * 1.41421356f, r = 2 * sqrtf(A) * al;
    float b0, b1, b2, a0, a1, a2;
    if (!haut) {
        b0 = A * ((A + 1) - (A - 1) * c + r); b1 = 2 * A * ((A - 1) - (A + 1) * c); b2 = A * ((A + 1) - (A - 1) * c - r);
        a0 = (A + 1) + (A - 1) * c + r; a1 = -2 * ((A - 1) + (A + 1) * c); a2 = (A + 1) + (A - 1) * c - r;
    } else {
        b0 = A * ((A + 1) + (A - 1) * c + r); b1 = -2 * A * ((A - 1) + (A + 1) * c); b2 = A * ((A + 1) + (A - 1) * c - r);
        a0 = (A + 1) - (A - 1) * c + r; a1 = 2 * ((A - 1) - (A + 1) * c); a2 = (A + 1) - (A - 1) * c - r;
    }
    q.b0 = b0 / a0; q.b1 = b1 / a0; q.b2 = b2 / a0; q.a1 = a1 / a0; q.a2 = a2 / a0;
}
void tonalite(int g, int a)
{
    g = g < -8 ? -8 : (g > 8 ? 8 : g);
    a = a < -8 ? -8 : (a > 8 ? 8 : a);
    s_ton = false;
    plateau(s_grave, 250, (float)g, false);
    plateau(s_aigu, 2500, (float)a, true);
    s_ton = g != 0 || a != 0;
}
static inline float biquad(Biquad &q, float x)
{
    float y = q.b0 * x + q.z1;
    q.z1 = q.b1 * x - q.a1 * y + q.z2;
    q.z2 = q.b2 * x - q.a2 * y;
    return y;
}

// ---- local audio DSP (Voice / Music / CW profiles): 2nd-order high-pass + low-pass, at 48 kHz ----
// Profile change with a fade (~10 ms): never a click.
static Biquad s_dsp_hp = { 1, 0, 0, 0, 0, 0, 0 }, s_dsp_lp = { 1, 0, 0, 0, 0, 0, 0 };
static volatile int s_dsp_voulu = 0;
static int s_dsp_cour = 0;
static float s_dsp_mel = 0;                       // 0 = original sound, 1 = filtered sound
static void bq_regler(Biquad &q, int type, float f0, float Q)   // type 0 low-pass, 1 high-pass, 2 band-pass
{
    float w = 2 * 3.14159265f * f0 / FS_SORTIE, c = cosf(w), al = sinf(w) / (2 * Q);
    float b0, b1, b2, a0 = 1 + al, a1 = -2 * c, a2 = 1 - al;
    if (type == 0) { b0 = (1 - c) / 2; b1 = 1 - c; b2 = (1 - c) / 2; }
    else if (type == 1) { b0 = (1 + c) / 2; b1 = -(1 + c); b2 = (1 + c) / 2; }
    else { b0 = al; b1 = 0; b2 = -al; }
    q.b0 = b0 / a0; q.b1 = b1 / a0; q.b2 = b2 / a0; q.a1 = a1 / a0; q.a2 = a2 / a0; q.z1 = q.z2 = 0;
}
static void dsp_appliquer(int f)
{
    switch (f) {
    case DSP_VOIX:    bq_regler(s_dsp_hp, 1, 220, 0.707f); bq_regler(s_dsp_lp, 0, 3000, 0.707f); break;   // speech: 220 - 3000 Hz
    case DSP_MUSIQUE: bq_regler(s_dsp_hp, 1, 50, 0.707f);  bq_regler(s_dsp_lp, 0, 5500, 0.707f); break;   // music: bass kept
    case DSP_CW:      bq_regler(s_dsp_hp, 2, NOTE_CW_HZ, 4.0f); bq_regler(s_dsp_lp, 0, 1200, 0.707f); break; // Morse: around the note
    default: break;
    }
}
void filtre_local(int f) { s_dsp_voulu = f < 0 || f > DSP_CW ? 0 : f; }
int filtre_local() { return s_dsp_voulu; }
static inline float dsp_tick(float x)
{
    const float pas = 1.0f / (FS_SORTIE * 0.010f);
    if (s_dsp_cour != s_dsp_voulu) {                  // go back to the original sound, change, start again
        if (s_dsp_mel > pas) s_dsp_mel -= pas;
        else { s_dsp_mel = 0; s_dsp_cour = s_dsp_voulu; dsp_appliquer(s_dsp_cour); }
    } else if (s_dsp_cour && s_dsp_mel < 1) {
        s_dsp_mel += pas; if (s_dsp_mel > 1) s_dsp_mel = 1;
    }
    if (!s_dsp_cour) return x;
    float y = biquad(s_dsp_lp, biquad(s_dsp_hp, x));
    if (s_dsp_cour == DSP_CW) y *= 1.6f;              // the narrow band-pass removes a lot of energy
    return x + (y - x) * s_dsp_mel;
}

static volatile bool s_silence = false;
static float s_sil_gain = 1.0f;
void silence(bool oui) { if (oui != s_silence && oui) b_sil = b_sil + 1; s_silence = oui; }
bool silence() { return s_silence; }

void lire_sortie(int16_t *st, int trames)
{
    if (s_raz) {
        s_raz = false;
        s_niv_g = 1.0f;                                 // leveller restarted from 0 dB (no loud burst)
        s_lu = s_ecrit;
        s_fir_hist = 0;
        s_frac = 0;
        s_lecture = false;
        s_corr = 1.0f;
        s_fondu = 0;
        s_t_coupure = 0;
        s_saut = false;
    }
    {   // 3 minutes without a dropout: the added buffer slowly comes down
        uint32_t t = plat_ms();
        if (s_extra_ms > 0 && t - s_t_calme > 180000) { s_extra_ms = s_extra_ms > 100 ? s_extra_ms - 100 : 0; s_t_calme = t; }
    }
    float fs = s_fs;
    const bool accord_on = fs < 24000 && en_accord();  // KiwiSDR sound only
    if (accord_on) s_remonte = true;
    uint32_t vise = (uint32_t)(fs * (accord_on ? 150 : s_vise_ms + s_extra_ms) / 1000.0f);
    if (vise > N / 4) vise = N / 4;
    uint32_t dispo = s_ecrit - s_lu;
    if (dispo > N - 4096) { s_lu = s_ecrit - vise; dispo = vise; }           // overflow: catch up at once
    else if (s_lecture && dispo > 3 * vise + (uint32_t)(fs / 2)) s_saut = true;   // too late: catch up, with a fade
    else if (accord_on && s_lecture && dispo > vise + (uint32_t)(fs * 0.08f)) s_saut = true;   // tuning: no delay
    if (s_saut && s_fondu <= 0) {                                            // the sound has faded down: skip, then it comes back up
        b_sauts = b_sauts + 1;
        s_lu = s_ecrit - vise;
        dispo = vise;
        s_saut = false;
    }
    if (!s_lecture && dispo >= vise) s_lecture = true;

    // slow correction of the clock drift (KiwiSDR ~12 001 Hz, board 12 000 Hz).
    // the buffer is measured as an AVERAGE over ~2 s. Before, it followed each packet (2048 samples =
    // 170 ms in compressed sound): the playback speed oscillated ~6 times a second (light vibrato, heard as
    // pulsing on a carrier or a whistle). Correction +-0.5 % at most, very gradual.
    static float s_dispo_moy = -1;
    {
        float dt = (float)trames / FS_SORTIE;
        if (s_dispo_moy < 0 || !s_lecture) s_dispo_moy = (float)dispo;
        else s_dispo_moy += ((float)dispo - s_dispo_moy) * (dt / 2.0f);
    }
    float err = (s_dispo_moy - (float)vise) / (float)(vise + 1);
    // +-0.15 % at most: the real clock difference is about 0.01 %; beyond that, the
    // fade catch-up takes over. Less speed variation = no vibrato.
    float cible = 1.0f + 0.0015f * (err > 1 ? 1 : (err < -1 ? -1 : err));
    // after tuning, the buffer grows back by reading 1 % slower (instead of 0.15 %) up to 90 % of the target
    if (s_remonte && !accord_on) {
        if (s_dispo_moy < 0.9f * vise && s_lecture) cible = 0.99f;
        else s_remonte = false;
    }
    s_corr += (cible - s_corr) * 0.005f;
    double pas = (double)fs / FS_SORTIE * s_corr;
    if (s_lecture) {
        int r = (int)(dispo * 1000.0f / fs);
        if (r < b_res_min) b_res_min = r;
        if (r > b_res_max) b_res_max = r;
        if (s_corr < b_corr_min) b_corr_min = s_corr;
        if (s_corr > b_corr_max) b_corr_max = s_corr;
    }
    float niv_somme = 0;                                // block energy before the leveller
    const bool kiwi_son = fs < 24000;

    int crete = 0;
    const float pas_fondu = 1.0f / (FS_SORTIE * 0.005f);   // 5 ms
    const uint32_t bas = (uint32_t)(fs * 0.006f) + 2;       // less than 6 ms ahead: lower the sound before running out
    const bool fir_ok = s_fir && fs < 24000;           // KiwiSDR sound (12 kHz); FM and web radio at 48 kHz: not needed
    bool a_fir = false;
    for (int i = 0; i < trames; i++) {
        float v = 0;
        if (s_lecture && s_anneau) {
            uint32_t reste = s_ecrit - s_lu;
            if (reste < 2) {                    // nothing left (the sound has already faded down): go back to buffering
                s_lecture = false;
                coupure();
            } else {
                if (fir_ok && s_fir_hist >= (uint32_t)FIR_G && reste > (uint32_t)(FIR_PTS - FIR_G)) {
                    v = fir_lire(s_lu, (float)s_frac);      // real interpolation filter
                    a_fir = true;
                } else {
                    int16_t a = s_anneau[s_lu & MASQUE], b = s_anneau[(s_lu + 1) & MASQUE];
                    v = a + (float)((b - a) * s_frac);
                    a_fir = false;
                }
                s_frac += pas;
                while (s_frac >= 1.0) { s_frac -= 1.0; s_lu = s_lu + 1; if (s_fir_hist < 1000) s_fir_hist++; }
                s_dernier = v;
            }
            float cible = (reste < bas || s_saut) ? 0.0f : 1.0f;
            if (s_fondu < cible) { s_fondu += pas_fondu; if (s_fondu > 1) s_fondu = 1; }
            else if (s_fondu > cible) { s_fondu -= pas_fondu; if (s_fondu < 0) s_fondu = 0; }
        } else {                                // buffering: finish fading down from the last sample
            if (s_fondu > 0) { s_fondu -= pas_fondu; if (s_fondu < 0) s_fondu = 0; }
            v = s_dernier;
        }
        v *= s_fondu;
        // two poles at ~5.5 kHz: removes the grain of linear resampling
        float y = v;
        if (fs < 24000) {
            // KiwiSDR sound (~12 kHz): chosen gain then filter; FM (48 kHz) passes as is
            v *= GAINS[s_gain_niv];
            s_lp1 += (v - s_lp1) * 0.52f;
            s_lp2 += (s_lp1 - s_lp2) * 0.52f;
            y = a_fir ? v : s_lp2;                      // the interpolation filter replaces the 2 poles
        }
        if (fs < 24000) y = dsp_tick(y);                // local DSP profile (KiwiSDR sound only)
        if (s_ton) y = biquad(s_aigu, biquad(s_grave, y));
        if (kiwi_son) { niv_somme += y * y; if (s_niveleur) y *= s_niv_g; }
        if (s_limiteur || (fs < 24000 && s_gain_niv) || (kiwi_son && s_niveleur)) {   // with gain, the limiter always stays active
            // limiter: immediate attack, slow release (~0.3 s); ceiling ~ -9 dB full scale
            // look-ahead gain. The sound is delayed by 2 ms; the gain has time to come down smoothly
            // before the peak goes out. Before, the 1st peak was cut sharply (click on AM interference).
            // ceiling -6 dB (16000) and release in ~0.15 s: a crackle no longer digs into the sound for 0.3 s
            // (pumping heard as pulsing on a noisy AM signal)
            float a = y < 0 ? -y : y;
            s_env = a > s_env ? a : s_env * 0.99986f;
            float cible = s_env > 16000.0f ? 16000.0f / s_env : 1.0f;
            if (cible < s_lim_g) s_lim_g += (cible - s_lim_g) * 0.06f;   // ~0.3 ms: done before the peak goes out
            else s_lim_g = cible;                                         // release: follows the envelope (~0.3 s)
            float d = s_retard[s_ret_i];
            s_retard[s_ret_i] = y;
            s_ret_i = (s_ret_i + 1) % RETARD;
            y = d * s_lim_g;
            if (s_lim_g < b_lim_min) b_lim_min = s_lim_g;
        }
        // squelch: fade of about 10 ms, no click
        s_sil_gain += ((s_silence ? 0.0f : 1.0f) - s_sil_gain) * 0.004f;
        y *= s_sil_gain;
        int s = (int)y;
        if (s > 32767) s = 32767;
        if (s < -32768) s = -32768;
        int a = s < 0 ? -s : s;
        if (a > crete) crete = a;
        st[2 * i] = st[2 * i + 1] = (int16_t)s;
    }
    int c = crete * 100 / 32768;
    s_crete = c > s_crete ? c : (s_crete * 7 + c) / 8;
    // slow leveller. Targets ~3000 RMS (-21 dB full scale); does not rise on an almost silent block
    // (silence, squelch, buffering): no hiss brought up between two sentences.
    if (kiwi_son && trames > 0 && s_lecture && !s_silence) {
        float rms = sqrtf(niv_somme / trames);
        float dt = (float)trames / FS_SORTIE;
        if (rms > 60.0f) {
            float voulu = 3000.0f / rms;
            if (voulu > 8.0f) voulu = 8.0f;             // +18 dB at most
            if (voulu < 1.0f) voulu = 1.0f;             // never attenuates (the limiter does that)
            if (voulu > s_niv_g) { s_niv_g *= powf(10.0f, 3.0f * dt / 20.0f); if (s_niv_g > voulu) s_niv_g = voulu; }
            else { s_niv_g *= powf(10.0f, -20.0f * dt / 20.0f); if (s_niv_g < voulu) s_niv_g = voulu; }
        }
    } else if (!kiwi_son) s_niv_g = 1.0f;
}

}  // namespace aud

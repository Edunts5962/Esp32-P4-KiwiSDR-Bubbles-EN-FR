// interface.cpp - screens of the KiwiSDR client
//
//   RADIO       frequency, S-meter, spectrum, touch waterfall, button bar
//   MENU        8 tiles
//   RECEPTEURS  public list sorted by distance, filters by region, own receivers
//   FREQUENCE   numeric keypad + band shortcuts
//   DECODEURS   CW / RTTY / FAX
//   REGLAGES    scrolling list
//   FAVORIS     stored stations
//   WIFI        network status and web portal address
//
// Gestures: touch = action; slide on the waterfall = tune;
// touch the waterfall = go to that signal; long press = secondary action.
#include "interface.h"
#include "notes_version.h"
#include "gfx.h"
#include "kiwi.h"
#include "fm.h"
#include "fmliste.h"
#include "owrxliste.h"
#include "vhf.h"
#include "geo.h"
#include "quoi.h"
#include "stations.h"
#include "carte_monde.h"
#include <algorithm>
#include <ctype.h>
#include "audio.h"
#include "trad.h"
#include "cascade.h"
#include "serveurs.h"
#include "decodeurs.h"
#include "ft8.h"
#include "webradio.h"
#include "am_sures.h"
#include "moteur.h"
#include "reglages.h"
#include "plateforme.h"
#include <math.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

using namespace gfx;

// width and middle of the logical screen (400 x 240, each logical point = 2 x 2 pixels)
static const int W = gfx::L, CX = gfx::L / 2;

namespace ui {

// ============================ Palette (mock-up) ============================
static const uint16_t FOND    = rgb(11, 18, 32);
static const uint16_t PAN     = rgb(18, 26, 43);
static const uint16_t LIGNE   = rgb(34, 48, 74);
static const uint16_t BTN     = rgb(26, 36, 56);
static const uint16_t TXT     = rgb(230, 237, 247);
static const uint16_t TXT2    = rgb(143, 163, 191);
static const uint16_t CYAN    = rgb(56, 189, 248);
static const uint16_t BLEU    = rgb(14, 165, 233);
static const uint16_t SOMBRE  = rgb(6, 18, 31);
static const uint16_t AMBRE   = rgb(245, 158, 11);
static const uint16_t VERT    = rgb(34, 197, 94);
static const uint16_t JAUNE   = rgb(250, 204, 21);
static const uint16_t ROUGE   = rgb(239, 68, 68);
static const uint16_t PUCE    = rgb(30, 58, 95);
static const uint16_t PUCE_T  = rgb(125, 211, 252);
static const uint16_t NOIR    = rgb(5, 10, 20);
static const uint16_t VERT_T  = rgb(74, 222, 128);

// ============================ Screens ========================================
enum { E_RADIO = 0, E_MENU, E_RECEPTEURS, E_FREQ, E_DECODEURS, E_REGLAGES, E_FAVORIS, E_WIFI, E_FM, E_FM_LISTE, E_CANAUX, E_FM_TROUVEES, E_QUOI, E_CARTE, E_WEBRADIO, E_DIAG, E_AMS, E_NOTES, E_EXPLO, E_ECOUTE, E_ACCUEIL };   // E_ACCUEIL (welcome screen at start-up)   // E_EXPLO (bubbles), E_ECOUTE (light listening)   // E_NOTES (release notes)   // E_AMS (safe AM stations)   // E_DIAG (memory)
static int ecran = E_RADIO;
static uint32_t t_ms = 0;
static uint32_t t_dec_web = 0;      // last request from the portal (decoders)
static float s_ips = 0;
static uint32_t s_ips_t = 0;
static int s_ips_n = 0;

// ============================ Touch zones ================================
enum { Z_GLISSE = 1, Z_LONG = 2, Z_APPUI = 4, Z_COUPE_HAUT = 8, Z_COUPE_BAS = 16 };   // Z_APPUI: acts as soon as the finger touches; Z_COUPE_*: partly hidden (scrolling list)
struct Zone { int16_t x, y, l, h; int16_t id; uint8_t fl; int16_t c0, c1; };   // c0, c1: top and bottom of the drawing area
static PS_TAB(Zone, zs, [96]); static PS_TAB(Zone, zs_prec, [96]);
static int nz = 0, nz_prec = 0;

static void zone(int x, int y, int l, int h, int id, int fl = 0)
{
    // a touch zone does not go beyond the current drawing area: a list line half hidden
    // under the header must not take the touches of the Back button
    int x0, y0, x1, y1;
    gfx::decoupe_lire(&x0, &y0, &x1, &y1);
    if (x < x0) { l -= x0 - x; x = x0; }
    if (y < y0) { h -= y0 - y; y = y0; fl |= Z_COUPE_HAUT; }
    if (x + l > x1) l = x1 - x;
    if (y + h > y1) { h = y1 - y; fl |= Z_COUPE_BAS; }
    if (l <= 0 || h <= 0) return;
    if (nz < 96) zs[nz++] = { (int16_t)x, (int16_t)y, (int16_t)l, (int16_t)h, (int16_t)id, (uint8_t)fl, (int16_t)y0, (int16_t)y1 };
}

// sliders: position and number of steps, recorded while drawing (the rotary knob uses them)
struct CurInfo { int16_t id, x, l, pas; float t; };
static CurInfo cur_inf[12], cur_prec[12];
static int ncur = 0, ncur_prec = 0;
static void reg_curseur(int id, int x, int l, float t, int pas)
{
    if (ncur < 12) cur_inf[ncur++] = CurInfo{ (int16_t)id, (int16_t)x, (int16_t)l, (int16_t)(pas < 1 ? 1 : pas), t };
}

static const Zone *chercher(int x, int y)
{
    for (int i = nz_prec - 1; i >= 0; i--) {
        const Zone &z = zs_prec[i];
        if (x >= z.x && x < z.x + z.l && y >= z.y && y < z.y + z.h) return &z;
    }
    return nullptr;
}

static const Zone *chercher_sous(int x, int y, int sauf)   // the zone under another one
{
    for (int i = nz_prec - 1; i >= 0; i--) {
        const Zone &z = zs_prec[i];
        if (z.id != sauf && x >= z.x && x < z.x + z.l && y >= z.y && y < z.y + z.h) return &z;
    }
    return nullptr;
}

static bool tc_appui = false, tc_glisse = false, tc_long = false;
static int tc_x = 0, tc_y = 0, tc_x0 = 0, tc_y0 = 0, tc_xp = 0, tc_yp = 0;
static uint32_t tc_t0 = 0;
static Zone tc_z = { 0, 0, 0, 0, -1, 0 };

// ============================ Identifiers ===================================
enum {
    B_RETOUR = 1, B_MENU, B_MOINS, B_PLUS, B_MODE, B_BANDE, B_FAV, B_FREQ, B_PAS, B_ZOOM_M, B_ZOOM_P,
    B_CASCADE, B_SERVEUR, B_VOLUME, B_CHOISIR, B_REESSAYER, B_ACTUALISER,
    B_TUILE = 40,                  // + 0..8
    B_REGION = 60,                 // + 0..6
    B_LISTE = 80,                  // + visible line
    B_TOUCHE = 120,                // + 0..14 (keypad)
    B_BANDE_RAC = 140,             // + 0..11
    B_ONGLET = 160,                // + 0..3 (CW, RTTY, FAX, FT8)
    B_DEC_EFFACER = 170, B_DEC_CALER, B_DEC_INV, B_DEC_SAUVER, B_DEC_INFO1, B_DEC_INFO2, B_DEC_SPECTRE, B_DEC_IMAGE, B_DEC_LISTE, B_DEC_CARTE,
    B_REG = 200,                   // + settings line
    B_REG_LISTE = 260,
    B_FAV_LIGNE = 280,             // + line
    B_OUBLIER_WIFI = 320,
    B_AUDIO = 330, B_AUD_VOL, B_AUD_NOTCH, B_AUD_NB, B_AUD_FOND, B_AUD_GAIN, B_VOL_BORD, B_PROCHE,
    B_AUD_AGC = 340,               // + 0..3
    B_AUD_NR = 350,                // + 0..2
    B_ETIQ = 360,                  // + 0..47 (station names on the waterfall)
    B_PRESET = 420,                // + presets
    B_FM_FREQ = 470, B_FM_SERVEURS, B_FM_ARRET, B_FM_CHOISIR, B_FM_MEILLEUR,
    B_SCAN_BAS = 480, B_SCAN_HAUT, B_SCAN_SENS = 484,   // + 0..2
    B_LISTE_HF = 490, B_LISTE_VHF, B_CANAUX, B_CAN_SCAN,
    B_CAN_CAT = 500,               // + 0..4
    B_MOL_REG = 506,               // + 0..2
    B_FMSCAN_BAS = 510, B_FMSCAN_HAUT, B_FM_TROUVEES, B_FMT_EFFACER, B_CAN_ICI, B_LISTE_PROCHES, B_LOCALISER, B_BP, B_BP_CURS, B_BP_PRE0, B_BP_PRE1, B_BP_PRE2, B_BP_ORIG, B_BP_DECAL, B_SMETRE,
    B_Q_CAT = 530,                 // + 0..3 ("Quoi écouter" / What to hear)
    B_Q_MESURER = 534, B_Q_RECEPTEURS, B_QUOI, B_FAV_SCAN, B_OPT_SAM, B_OPT_REPRISE, B_OPT_VOX,
    B_SQUELCH = 544,               // + 0..3
    B_NUIT = 548,                  // + 0..3
    B_CW_BANDEAU = 570, B_OPT_CWTXT, B_AUD_SEUIL,
    B_SD_RELIRE = 590,
    B_OPT_MONITEUR = 591,
    B_TEST_WIFI = 592, B_TEST_LIAISON = 593,
    B_SAM_SEG = 576,               // + 0..3 (synchronous AM: off, both sidebands, upper, lower)
    B_WR_STOP = 600, B_WR_FAV, B_WR_FM, B_WR_VOL, B_FM_WEB,
    B_WR_RAPIDE = 610,             // + 0..5
    B_WR_ETOILE = 620,             // + visible line
    B_PHOTO = 640,                 // ESP32-P4: photo button (JPEG screenshot)
    // side menus, spectrum, quick favourites, FM presets, memory diagnostics
    B_MENU_G = 650, B_MENU_C, B_TIR_FOND, B_TIR_FERMER, B_SPEC, B_FAVR_FOND,
    B_TIR = 660,                   // + side menu line (0..39)
    B_FAVR_ONG = 700,              // + 0..2 (SDR, FM, Web)
    B_FAVR = 704,                  // + line (0..23)
    B_FM_PRE = 730,                // + 0..5 (FM presets)
    B_DIAG_RAZ = 740, B_FM_VOL, B_SEPAR, B_DIAG_OUV, B_VUE, B_ECHELLE,
    B_AMS = 760,                   // + line
    B_AMS_PRES = 784,              // + line: receiver near the transmitter
    B_AM_AUTO = 810, B_DSP_SUIV,
    B_NOTES_OUV = 820, B_NOTES,    // Release notes screen (open, scrolling list)
    B_CARTE = 552, B_CARTE_KIWI, B_CARTE_VHF, B_CARTE_MONDE, B_CARTE_ECOUTER, B_CARTE_OUVRIR, B_MEILLEUR, B_CARTE_PLUS, B_CARTE_MOINS,
};

// ============================ Small tools ==================================
static char toast_txt[96] = "";
static uint32_t toast_t0 = 0;

void message(const char *t)
{
    snprintf(toast_txt, sizeof toast_txt, "%s", t);
    toast_t0 = plat_ms() ? plat_ms() : 1;
}

// copies s into out, cutting with "…" to fit in maxl pixels
static const char *tronquer(const char *s, const PoliceAA &p, int maxl)
{
    static char out[128];
    snprintf(out, sizeof out, "%s", tr::t(s));          // language first, then the cut
    if (largeur_texte(out, p) <= maxl) return out;
    int n = strlen(out);
    while (n > 0) {
        n--;
        while (n > 0 && ((uint8_t)out[n] & 0xC0) == 0x80) n--;
        out[n] = 0;
        char t[132];
        snprintf(t, sizeof t, "%s…", out);
        if (largeur_texte(t, p) <= maxl) { snprintf(out, sizeof out, "%s", t); return out; }
    }
    return "…";
}

// Scrolling text (car-radio style): fixed if it fits in maxl pixels, otherwise
// a 2 s pause on the start then scrolling from right to left at 30 px/s, in a loop.
// Each place (slot) starts again from the beginning when its text changes.
enum { DEF_RECEPTEUR, DEF_FM_SERVEUR, DEF_FM_RT, DEF_NB };
static void texte_defile(int slot, int x, int y, int maxl, const char *s, const PoliceAA &p, uint16_t c, uint16_t fond)
{
    static uint32_t empreinte[DEF_NB], t0[DEF_NB];
    uint32_t h = 2166136261u;                           // FNV-1a hash of the text
    for (const char *q = s; *q; q++) h = (h ^ (uint8_t)*q) * 16777619u;
    if (h != empreinte[slot]) { empreinte[slot] = h; t0[slot] = t_ms; }
    int l = largeur_texte(s, p);
    if (l <= maxl) { texte(x, y, s, p, c); return; }
    const int ECART = 36, VITESSE = 30, PAUSE = 2000;
    int cycle = l + ECART;
    uint32_t periode = PAUSE + (uint32_t)cycle * 1000 / VITESSE;
    uint32_t ph = (t_ms - t0[slot]) % periode;
    int dx = ph < (uint32_t)PAUSE ? 0 : (int)((ph - PAUSE) * VITESSE / 1000);
    decoupe(x, y - 2, x + maxl, y + hauteur(p) + 3);
    texte(x - dx, y, s, p, c);
    if (dx > cycle - maxl) texte(x - dx + cycle, y, s, p, c);   // back to the start
    int ht = hauteur(p) + 5;
    for (int k = 0; k < 10; k++) {                      // fade on the edges
        uint8_t a = (uint8_t)(255 - k * 25);
        rect(x + maxl - 1 - k, y - 2, 1, ht, fond, a);
        if (dx > 0) rect(x + k, y - 2, 1, ht, fond, a);
    }
    sans_decoupe();
}

static void bouton(int x, int y, int l, int h, const char *t, int id, int style = 0,
                   const PoliceAA &p = POLICE_13, int fl = 0)
{
    bool appuye = tc_appui && tc_z.id == id && !tc_glisse;
    uint16_t fond = style == 1 ? BLEU : (style == 2 ? ROUGE : (style == 3 ? BLEU : BTN));
    uint16_t txt = (style == 1 || style == 3) ? SOMBRE : (style == 2 ? TXT : TXT);
    if (appuye) fond = melange(fond, TXT, 90);
    rect_arrondi(x, y, l, h, 5, fond);
    if (style == 0) contour_arrondi(x, y, l, h, 5, 1, appuye ? CYAN : LIGNE);
    else if (appuye) contour_arrondi(x, y, l, h, 5, 1.5f, TXT);
    if (t && *t) texte(x + l / 2, y + (h - hauteur(p)) / 2, t, p, txt, 255, CENTRE);
    zone(x, y, l, h, id, fl);
}

static void etoile(float cx, float cy, float r, uint16_t c, bool pleine)
{
    float px[10], py[10];
    for (int i = 0; i < 10; i++) {
        float a = -1.5708f + i * 0.6283f;
        float rr = (i & 1) ? r * 0.45f : r;
        px[i] = cx + rr * cosf(a);
        py[i] = cy + rr * sinf(a);
    }
    if (pleine) {
        for (int i = 0; i < 10; i++) triangle(cx, cy, px[i], py[i], px[(i + 1) % 10], py[(i + 1) % 10], c);
    } else {
        for (int i = 0; i < 10; i++) trait(px[i], py[i], px[(i + 1) % 10], py[(i + 1) % 10], 1.3f, c);
    }
}

static void icone_wifi(int x, int y, uint16_t c)
{
    arc(x, y + 8, 9, 1.6f, 3.93f, 5.50f, c);
    arc(x, y + 8, 6, 1.6f, 3.93f, 5.50f, c);
    arc(x, y + 8, 3, 1.6f, 3.93f, 5.50f, c);
    disque(x, y + 8, 1.3f, c);
}

static void icone_hp(int x, int y, uint16_t c, bool muet)
{
    rect(x, y + 3, 3, 5, c);
    triangle(x + 2, y + 5.5f, x + 7, y, x + 7, y + 11, c);
    if (muet) { trait(x + 9, y + 3, x + 13, y + 8, 1.4f, ROUGE); trait(x + 13, y + 3, x + 9, y + 8, 1.4f, ROUGE); }
    else arc(x + 7, y + 5.5f, 5, 1.4f, -0.9f, 0.9f, c);
}

static void chevron_retour(int x, int y, uint16_t c)
{
    trait(x + 4, y, x, y + 5, 1.8f, c);
    trait(x, y + 5, x + 4, y + 10, 1.8f, c);
}

// "7 074,00" (kHz, to 10 Hz)
static void fmt_freq(char *s, int n, double khz, int dec = 2)
{
    if (khz < 0) khz = 0;
    long long c = (long long)llround(khz * (dec == 2 ? 100.0 : (dec == 1 ? 10.0 : 1.0)));
    long long div = dec == 2 ? 100 : (dec == 1 ? 10 : 1);
    long long e = c / div, f = c % div;
    char ent[24];
    if (e >= 1000) snprintf(ent, sizeof ent, "%lld %03lld", e / 1000, e % 1000);
    else snprintf(ent, sizeof ent, "%lld", e);
    if (dec == 2) snprintf(s, n, "%s,%02lld", ent, f);
    else if (dec == 1) snprintf(s, n, "%s,%lld", ent, f);
    else snprintf(s, n, "%s", ent);
}

// above 30 MHz (OpenWebRX): in MHz, "145,5000" (to 100 Hz) or "1 296,000"; otherwise in kHz
static const char *fmt_freq_aff(char *s, int n, double khz)
{
    if (khz < 30000) { fmt_freq(s, n, khz); return "kHz"; }
    // to 1 kHz (100 Hz if the step is finer); one digit less above 1 GHz (room on the screen)
    double mhz = khz / 1000.0;
    int dec = cfg::PAS_HZ[cfg::R.pas] < 1000 ? 4 : 3;
    if (mhz >= 1000) dec--;
    long long div = 1;
    for (int i = 0; i < dec; i++) div *= 10;
    long long c = llround(mhz * (double)div);
    snprintf(s, n, "%lld,%0*lld", c / div, dec, c % div);
    return "MHz";
}

// same with the unit: "7 074,00 kHz", "145,5000 MHz"
static void fmt_freq_u(char *s, int n, double khz)
{
    char f[24];
    const char *u = fmt_freq_aff(f, sizeof f, khz);
    snprintf(s, n, "%s %s", f, u);
}

static void fmt_hz(char *s, int n, int hz)
{
    if (hz < 1000) snprintf(s, n, "%d Hz", hz);
    else if (hz % 1000 == 0) snprintf(s, n, "%d kHz", hz / 1000);
    else if (hz % 100 == 0) snprintf(s, n, "%d,%d kHz", hz / 1000, (hz % 1000) / 100);
    else snprintf(s, n, "%d,%02d kHz", hz / 1000, (hz % 1000) / 10);
}

struct Bande { float a, b; const char *nom; };
static const Bande BANDES[] = {
    { 0, 148, "VLF/LF" }, { 148, 284, "GO" }, { 526, 1607, "PO" }, { 1810, 2000, "160 m" }, { 2300, 2495, "120 m" },
    { 3200, 3400, "90 m" }, { 3500, 3800, "80 m" }, { 3900, 4000, "75 m" }, { 4750, 5060, "60 m" },
    { 5351, 5367, "60 m" }, { 5900, 6200, "49 m" }, { 7000, 7200, "40 m" }, { 7200, 7450, "41 m" },
    { 9400, 9900, "31 m" }, { 10100, 10150, "30 m" }, { 11600, 12100, "25 m" }, { 13570, 13870, "22 m" },
    { 14000, 14350, "20 m" }, { 15100, 15800, "19 m" }, { 17480, 17900, "16 m" }, { 18068, 18168, "17 m" },
    { 21000, 21450, "15 m" }, { 21450, 21850, "13 m" }, { 24890, 24990, "12 m" }, { 25670, 26100, "11 m" },
    { 26965, 27405, "CB" }, { 28000, 29700, "10 m" } };

static const Bande BANDES_VHF[] = {
    { 50000, 54000, "6 m" }, { 70000, 70500, "4 m" }, { 87500, 108000, "FM" }, { 108000, 137000, "Aviation" },
    { 137000, 138000, "Satellites" }, { 144000, 146000, "2 m" }, { 156000, 162050, "Marine" },
    { 430000, 440000, "70 cm" }, { 446000, 446200, "PMR" }, { 1240000, 1300000, "23 cm" } };

static const char *nom_bande(double f)
{
    if (f >= 30000) {
        if (cfg::R.proto == cfg::OWRX && kw::nom_profil()[0]) return kw::nom_profil();
        for (auto &b : BANDES_VHF) if (f >= b.a && f <= b.b) return b.nom;
        return f < 300000 ? "VHF" : "UHF";
    }
    for (auto &b : BANDES) if (f >= b.a && f <= b.b) return b.nom;
    return "OC";
}

// ============================ Tone, night mode =====================
struct Options2 { int8_t graves; int8_t aigus; uint8_t nuit; uint8_t sans_cw; };   // night: 0 off, 1 = 1 min, 2 = 5 min, 3 = 15 min; sans_cw: no Morse text on the Radio screen
static Options2 opt2 = { 0, 0, 0, 0 };
// options: KiwiSDR AGC (threshold, fixed gain without AGC), NVS "options3"
struct Options3 { int8_t agc_seuil; uint8_t gain_man; uint8_t libre[2]; };
static Options3 opt3 = { -100, 50, { 0, 0 } };
static void opt3_sauver() { plat_nvs_ecrire("options3", &opt3, sizeof opt3); }
static uint32_t t_opt3 = 0;                     // AGC slider moved: saved 2 s later
static void opt3_appliquer() { kw::agc_niveaux(opt3.agc_seuil, opt3.gain_man); }
static void opt2_sauver() { plat_nvs_ecrire("options2", &opt2, sizeof opt2); }
static void opt2_appliquer() { aud::tonalite(opt2.graves, opt2.aigus); }
static uint32_t t_geste = 0;            // last touch or knob turn
static bool nuit_actif = false;

// ============================ Memory per band ================================
// For each band (40 m, 49 m, 2 m...), the last frequency listened to and its mode. You come back to it with the
// band shortcuts of the keypad and with the bands of "Quoi écouter" (What to hear).
struct MemBande { float f; uint8_t mode; uint8_t libre[3]; };
static const int NB_MEM = (int)(sizeof BANDES / sizeof BANDES[0]) + (int)(sizeof BANDES_VHF / sizeof BANDES_VHF[0]);
static PS_TAB(MemBande, mem_b, [NB_MEM]);          // PSRAM
static bool mem_change = false;
static uint32_t mem_t_change = 0;

static int mem_index(double f)
{
    int n = (int)(sizeof BANDES / sizeof BANDES[0]);
    if (f < 30000) { for (int i = 0; i < n; i++) if (f >= BANDES[i].a && f <= BANDES[i].b) return i; return -1; }
    for (int i = 0; i < (int)(sizeof BANDES_VHF / sizeof BANDES_VHF[0]); i++) if (f >= BANDES_VHF[i].a && f <= BANDES_VHF[i].b) return n + i;
    return -1;
}

// last frequency listened to in the band of f_defaut (if it is between a and b); otherwise f_defaut
static double mem_rappel(double f_defaut, double a, double b, uint8_t *mode)
{
    int i = mem_index(f_defaut);
    if (i < 0 || mem_b[i].f <= 0 || mem_b[i].mode >= cfg::NB_MODES) return f_defaut;
    if (mem_b[i].f < a || mem_b[i].f > b) return f_defaut;
    if (mode) *mode = mem_b[i].mode;
    return mem_b[i].f;
}

// at each frame: a frequency listened to for 3 seconds is kept for its band
static void mem_tic()
{
    static double f_vue = 0;
    static int m_vu = -1;
    static uint32_t t_vue = 0;
    if (kw::etat() != kw::ACTIF) { f_vue = 0; return; }
    if (cfg::R.freq_khz != f_vue || cfg::R.mode != m_vu) { f_vue = cfg::R.freq_khz; m_vu = cfg::R.mode; t_vue = t_ms; }
    else if (t_vue && t_ms - t_vue > 3000) {
        t_vue = 0;
        int i = mem_index(f_vue);
        if (i >= 0 && (mem_b[i].f != (float)f_vue || mem_b[i].mode != m_vu)) {
            mem_b[i].f = (float)f_vue;
            mem_b[i].mode = (uint8_t)m_vu;
            mem_change = true;
            mem_t_change = t_ms;
        }
    }
    if (mem_change && t_ms - mem_t_change > 20000 && !cfg::gele()) { mem_change = false; plat_nvs_ecrire("bandes", mem_b, sizeof mem_b); }   // without wearing the flash
}

// ============================ Listening log =================================
// Every frequency listened to for at least 30 seconds is noted: time, frequency, mode, duration, strongest signal,
// receiver, station (if it is in the directory). The last 60 entries stay in memory (web page);
// with an SD card, everything is appended to /kiwi/journal.csv (opens in a spreadsheet).
struct Ecoute { char quand[16]; double f; uint8_t mode; uint16_t duree_s; int16_t rssi; char rx[32]; char quoi[32]; };
static const int MAX_JOURNAL = 60;
static Ecoute *jr = nullptr;
static int jr_n = 0, jr_debut = 0;                  // ring: jr_n entries starting at jr_debut
static Ecoute jr_cours = { "", 0, 0, 0, -127, "", "" };
static uint32_t jr_t0 = 0;
static const char *const JOURNAL_CSV = "/kiwi/journal.csv";
static const uint32_t JOURNAL_MIN_MS = 30000;

static void journal_ecrire(const Ecoute &e)
{
    if (!jr) jr = (Ecoute *)plat_malloc_ps(sizeof(Ecoute) * MAX_JOURNAL);
    if (!jr) return;
    int k = (jr_debut + jr_n) % MAX_JOURNAL;
    if (jr_n == MAX_JOURNAL) jr_debut = (jr_debut + 1) % MAX_JOURNAL; else jr_n++;
    jr[k] = e;
    if (!plat_sd()) return;
    char l[200];
    static bool entete_vue = false;
    if (!entete_vue) {
        entete_vue = true;
        char *t = plat_texte_lire(JOURNAL_CSV, 64);
        if (t) free(t);
        else { const char *h = "date;heure;frequence_khz;mode;duree_s;signal_max_dbm;recepteur;station\r\n"; plat_texte_ajouter(JOURNAL_CSV, h, strlen(h)); }
    }
    // quand = "20261114-113605"
    char date[12] = "", heure[10] = "";
    if (strlen(e.quand) >= 15) { snprintf(date, sizeof date, "%.4s-%.2s-%.2s", e.quand, e.quand + 4, e.quand + 6); snprintf(heure, sizeof heure, "%.2s:%.2s:%.2s", e.quand + 9, e.quand + 11, e.quand + 13); }
    else snprintf(date, sizeof date, "%.11s", e.quand);
    char f[24];
    snprintf(f, sizeof f, "%.2f", e.f);
    for (char *q = f; *q; q++) if (*q == '.') *q = ',';              // comma: French spreadsheet
    char rx[32], quoi[32];
    snprintf(rx, sizeof rx, "%s", e.rx); snprintf(quoi, sizeof quoi, "%s", e.quoi);
    for (char *q = rx; *q; q++) if (*q == ';') *q = ',';
    for (char *q = quoi; *q; q++) if (*q == ';') *q = ',';
    int n = snprintf(l, sizeof l, "%s;%s;%s;%s;%u;%d;%s;%s\r\n", date, heure, f, cfg::nom_mode(e.mode), e.duree_s, e.rssi, rx, quoi);
    if (n > 0) plat_texte_ajouter(JOURNAL_CSV, l, (size_t)n < sizeof l ? n : sizeof l - 1);
}

static void journal_clore()
{
    if (jr_cours.f > 0 && jr_t0 && t_ms - jr_t0 >= JOURNAL_MIN_MS) {
        jr_cours.duree_s = (uint16_t)((t_ms - jr_t0) / 1000 > 65535 ? 65535 : (t_ms - jr_t0) / 1000);
        journal_ecrire(jr_cours);
    }
    jr_cours.f = 0;
    jr_t0 = 0;
}

// at each frame
static void journal_tic()
{
    bool actif = kw::etat() == kw::ACTIF;
    if (!actif) { if (jr_cours.f > 0) journal_clore(); return; }
    if (jr_cours.f != cfg::R.freq_khz || jr_cours.mode != cfg::R.mode || strncmp(jr_cours.rx, kw::nom(), sizeof jr_cours.rx - 1)) {
        journal_clore();
        jr_cours.f = cfg::R.freq_khz;
        jr_cours.mode = cfg::R.mode;
        jr_cours.rssi = -127;
        snprintf(jr_cours.rx, sizeof jr_cours.rx, "%s", kw::nom());
        plat_horodatage(jr_cours.quand, sizeof jr_cours.quand);
        jr_cours.quoi[0] = 0;
        for (int i = 0; i < sta::nb(); i++) {                           // directory station at this frequency
            const sta::Station *st = sta::station(i);
            if (st && fabs(st->khz - cfg::R.freq_khz) < 0.6) { snprintf(jr_cours.quoi, sizeof jr_cours.quoi, "%s", st->nom); break; }
        }
        if (!jr_cours.quoi[0]) snprintf(jr_cours.quoi, sizeof jr_cours.quoi, "%s", nom_bande(cfg::R.freq_khz));
        jr_t0 = t_ms ? t_ms : 1;
    }
    int r = (int)lroundf(kw::rssi_dbm());
    if (r > jr_cours.rssi && r < 0) jr_cours.rssi = (int16_t)r;
}

// ============================ Signal over time =============================
// The S-meter is recorded twice a second for 2 minutes: you see the fading and whether the station rises or falls.
static const int NB_SIG = 240;
static int8_t sig_h[NB_SIG];                        // dBm + 127 (0 = no measurement)
static int sig_n = 0, sig_i = 0;
static bool sig_affiche = false;
static void signal_tic()
{
    static uint32_t t = 0;
    static double f_prec = 0;
    if (cfg::R.freq_khz != f_prec) { f_prec = cfg::R.freq_khz; sig_n = 0; sig_i = 0; }      // other frequency: start again
    if (t_ms - t < 500) return;
    t = t_ms;
    if (kw::etat() != kw::ACTIF) return;
    float r = kw::rssi_dbm();
    int v = (int)lroundf(r) + 127;
    sig_h[sig_i] = (int8_t)(v < 1 ? 1 : (v > 127 ? 127 : v));
    sig_i = (sig_i + 1) % NB_SIG;
    if (sig_n < NB_SIG) sig_n++;
}

// ============================ Favourites ========================================
struct Favori { double f; uint8_t mode; uint8_t libre; uint16_t bp; uint16_t port; char hote[64]; char nom[48]; char mdp[24]; char chemin[48]; };
struct FavoriV1 { double f; uint8_t mode; uint8_t libre; uint16_t bp; uint16_t port; char hote[64]; char nom[32]; char mdp[24]; };   // up to v0.10.2
static const int MAX_FAV = 20;
static PS_TAB(Favori, favs, [MAX_FAV]);
static int nfav = 0;

// favourites are saved at their real size (number x 200 bytes) instead of
// 20 slots (4000 bytes, almost a whole NVS page, and the NVS writes the new copy before erasing the old one).
// No favourite: the key is erased. The old format (20 slots) is read then rewritten only once in the short format;
// if this rewrite is refused, the old one stays intact (the NVS only erases the old copy after the new one).
static void fav_sauver()
{
    plat_nvs_ecrire("favoris2", favs, sizeof(Favori) * nfav);   // refused: general message (nvs_tic)
}

static void fav_charger()
{
    nfav = 0;
    memset(favs, 0, sizeof favs);
    size_t n = plat_nvs_taille("favoris2");
    bool v1 = false, lu = false;
    if (n && n % sizeof(Favori) == 0 && n <= sizeof favs) lu = plat_nvs_lire("favoris2", favs, n);
    else if (n) plat_journal("NVS", "favoris2", "taille inattendue : ignore");   // damaged data: nothing is erased
    if (!lu && !n) {
        // favourites from previous versions: taken over once (OpenWebRX: the path was stored in the password)
        FavoriV1 *a = (FavoriV1 *)plat_malloc_ps(sizeof(FavoriV1) * MAX_FAV);
        if (a && plat_nvs_lire("favoris", a, sizeof(FavoriV1) * MAX_FAV)) {
            v1 = true;
            for (int i = 0; i < MAX_FAV; i++) {
                Favori &f = favs[i];
                f.f = a[i].f; f.mode = a[i].mode; f.libre = a[i].libre; f.bp = a[i].bp; f.port = a[i].port;
                memcpy(f.hote, a[i].hote, 64);
                a[i].nom[31] = 0; a[i].mdp[23] = 0;
                snprintf(f.nom, sizeof f.nom, "%s", a[i].nom);
                if (f.libre & 1) snprintf(f.chemin, sizeof f.chemin, "%s", a[i].mdp);
                else snprintf(f.mdp, sizeof f.mdp, "%s", a[i].mdp);
            }
        }
        if (a) plat_free_ps(a);
    }
    for (int i = 0; i < MAX_FAV; i++)                 // read in place, packing the empty slots
        if (favs[i].f > 0) {
            if (nfav != i) favs[nfav] = favs[i];
            favs[nfav].hote[63] = 0; favs[nfav].nom[47] = 0; favs[nfav].mdp[23] = 0; favs[nfav].chemin[47] = 0;
            nfav++;
        }
    if (nfav < MAX_FAV) memset(&favs[nfav], 0, sizeof(Favori) * (MAX_FAV - nfav));
    // one-time conversion to the short format (old 20-slot format with empty slots, or v0.10 format)
    if ((lu && n == sizeof favs && nfav < MAX_FAV) || (v1 && nfav > 0)) {
        bool ok = plat_nvs_ecrire("favoris2", favs, sizeof(Favori) * nfav);
        if (ok && v1) plat_nvs_effacer("favoris");    // the old key only once the new one is saved
        char m[80];
        snprintf(m, sizeof m, "%d favoris, %u -> %u octets : %s", nfav, (unsigned)(v1 ? sizeof(FavoriV1) * MAX_FAV : n),
                 (unsigned)(sizeof(Favori) * nfav), ok ? "ok" : "refuse (ancien garde)");
        plat_journal("NVS", "favoris", m);
    }
}

static bool fav_existe()
{
    for (int i = 0; i < nfav; i++)
        if (fabs(favs[i].f - cfg::R.freq_khz) < 0.005 && favs[i].mode == cfg::R.mode && !strcmp(favs[i].hote, cfg::R.hote)) return true;
    return false;
}

static void fav_retirer(int i)
{
    if (i < 0 || i >= nfav) return;
    for (int k = i; k < nfav - 1; k++) favs[k] = favs[k + 1];
    nfav--;
    fav_sauver();
}

static void fav_ajouter();
static void sai_ouvrir_fav(int i);
static void fav_basculer()
{
    for (int i = 0; i < nfav; i++)
        if (fabs(favs[i].f - cfg::R.freq_khz) < 0.005 && favs[i].mode == cfg::R.mode && !strcmp(favs[i].hote, cfg::R.hote)) {
            fav_retirer(i);
            message("Favori retiré");
            return;
        }
    int n0 = nfav;
    fav_ajouter();
    if (nfav > n0) sai_ouvrir_fav(nfav - 1);           // rename? yes / no
}

static void fav_ajouter()
{
    for (int i = 0; i < nfav; i++)
        if (fabs(favs[i].f - cfg::R.freq_khz) < 0.005 && favs[i].mode == cfg::R.mode && !strcmp(favs[i].hote, cfg::R.hote)) {
            message("Déjà dans les favoris");
            return;
        }
    if (nfav >= MAX_FAV) { message("20 favoris maximum : appui long pour en retirer"); return; }
    Favori &f = favs[nfav++];
    memset(&f, 0, sizeof f);
    f.f = cfg::R.freq_khz;
    f.mode = cfg::R.mode;
    f.bp = cfg::R.bp[cfg::R.mode];
    f.port = cfg::R.port;
    if (f.mode == cfg::WFM) f.bp = 0;                   // wide FM width: too large for the field (kept in the settings)
    f.libre = (uint8_t)((cfg::R.proto == cfg::OWRX ? 1 : 0) | (cfg::R.chiffre ? 2 : 0));
    snprintf(f.hote, sizeof f.hote, "%s", cfg::R.hote);
    snprintf(f.nom, sizeof f.nom, "%s", cfg::R.nom);
    snprintf(f.mdp, sizeof f.mdp, "%s", cfg::R.proto == cfg::OWRX ? "" : cfg::R.mdp);
    snprintf(f.chemin, sizeof f.chemin, "%s", cfg::R.proto == cfg::OWRX ? cfg::R.chemin : "");
    fav_sauver();
    char s[32], m[72];
    fmt_freq_u(s, sizeof s, f.f);
    snprintf(m, sizeof m, "Favori ajouté : %s %s", s, cfg::nom_mode(f.mode));
    message(m);
}

// ============================ Presets (stations that do not change) =======
struct Preset { const char *nom; double f; int mode; };
static const Preset PRESETS[] = {
    { "WWV · signal horaire (USA)", 5000, cfg::AM }, { "WWV · signal horaire", 10000, cfg::AM },
    { "WWV · signal horaire", 15000, cfg::AM }, { "WWV · signal horaire", 2500, cfg::AM },
    { "MSF · horloge (Royaume-Uni)", 60, cfg::CW }, { "Shannon Volmet · météo aviation", 5505, cfg::USB },
    { "DCF77 · horloge (Allemagne)", 77.5, cfg::CW }, { "DWD · météo marine RTTY", 10100.8, cfg::USB },
    { "DWD · carte météo FAX", 7878.1, cfg::USB }, { "FT8 · radioamateurs 40 m", 7074, cfg::USB },
    { "FT8 · radioamateurs 20 m", 14074, cfg::USB } };
static const int NB_PRESETS = sizeof(PRESETS) / sizeof(PRESETS[0]);

// ============================ Radio actions ==================================
static void accorder(double khz)
{
    float bmin = kw::bande_min_khz(), bmax = kw::bande_max_khz();
    if (khz < bmin) khz = bmin;
    if (khz > bmax) khz = bmax;
    cfg::R.freq_khz = khz;
    cfg::marquer();
    kw::regler();
}

// zoom suited to the mode (KiwiSDR, 30 MHz): the whole station and its neighbours stay visible.
// AM: zoom 10 = 29 kHz (an AM station is ~10 kHz wide); SSB and narrow FM: 11 = 15 kHz; CW: 12 = 7 kHz.
// The zoom then stays free (+/- buttons, two fingers) until the next mode change.
static int zoom_du_mode(int m) { return m == cfg::CW ? 12 : ((m == cfg::LSB || m == cfg::USB || m == cfg::FM) ? 11 : 10); }
static void appliquer_zoom_mode()
{
    if (cfg::R.proto != cfg::KIWI) return;
    int z = zoom_du_mode(cfg::R.mode);
    if (cfg::R.zoom != z) { cfg::R.zoom = (uint8_t)z; kw::cascade_recentrer(); kw::regler_cascade(); }
}

static void changer_mode(int m)
{
    int nb = cfg::R.proto == cfg::OWRX ? cfg::NB_MODES : cfg::WFM;   // no wide FM on a KiwiSDR
    cfg::R.mode = (uint8_t)((m % nb + nb) % nb);
    appliquer_zoom_mode();
    cfg::R.pas = (uint8_t)cfg::pas_par_defaut(cfg::R.mode, cfg::R.freq_khz);       // step suited to the mode (can be changed)
    cfg::marquer();
    kw::regler();
}

// options, saved in NVS ("options")
struct Options { uint8_t squelch; uint8_t sam; uint8_t reprise; uint8_t vox; };   // squelch: 0 off, 1 low, 2 medium, 3 high
static Options opt = { 0, 0, 1, 0 };
static void opt_sauver() { plat_nvs_ecrire("options", &opt, sizeof opt); }
static void opt_appliquer() { kw::am_synchrone(opt.sam); mot::voix(opt.vox != 0); }
// Auto AM. Suitable filter (9 kHz on LW/MW, 7 kHz on shortwave), light noise blanker, audio buffer
// of at least 300 ms, and synchronous AM when the signal fluctuates (fading).
// becomes "Smart RX" (+ choice of the least disturbed sideband), in a 3-position reception choice:
//   Direct (the KiwiSDR does everything, nothing automatic), Smart RX, IQ Expert (Smart RX + demodulation by the board).
// And a local audio DSP: Off, Auto (depending on the mode), Voice, Music, DX (voice + noise reduction by the board).
enum { RX_DIRECT = 0, RX_SMART, RX_IQ, NB_RX };
enum { DSPP_ARRET = 0, DSPP_AUTO, DSPP_VOIX, DSPP_MUSIQUE, DSPP_DX, NB_DSPP };
static const char *const RX_NOMS[NB_RX] = { "Direct", "Smart RX", "IQ Expert" };
static const char *const DSP_NOMS[NB_DSPP] = { "Arrêt", "Auto", "Voix", "Musique", "DX" };
struct OptRx { uint8_t version, reception, dsp, r; };
static OptRx orx = { 1, RX_SMART, DSPP_ARRET, 0 };
struct OptAM { uint8_t version, actif, r1, r2; };
static void orx_sauver() { plat_nvs_ecrire("rx10", &orx, sizeof orx); }
static void orx_charger()
{
    OptRx o;
    if (plat_nvs_lire("rx10", &o, sizeof o) && o.version == 1) orx = o;
    else { OptAM a; if (plat_nvs_lire("am9", &a, sizeof a) && a.version == 1) orx.reception = a.actif ? RX_SMART : RX_DIRECT; }
    if (orx.reception >= NB_RX) orx.reception = RX_SMART;
    if (orx.dsp >= NB_DSPP) orx.dsp = DSPP_ARRET;
}
static bool smart_actif() { return orx.reception != RX_DIRECT; }
static void rx_etat(char *e, int n);
static void rx_suivant();
static void dsp_suivant();
static int aa_cote = 0;                          // Smart RX: 0 nothing, 2 keep the upper sideband, 3 the lower one
static uint32_t iq_bloque = 0;                   // IQ Expert suspended until (ms)
static const char *iq_raison = "";
static bool aa_sync = false;                     // sync set by Auto AM
static uint32_t aa_t = 0;                        // last change of the sync
static int aa_classe = -1;                       // 0 LW/MW, 1 shortwave: filter already set for this class
static float aa_snr = 0, aa_ecart = 0;           // measured S/N (dB) and signal fluctuation (dB)
static const char *nom_mode_aff();
static bool am_auto_en_jeu();
static quoi::Contexte q_ctx = { 0, 0, 0 };      // time and position of the receiver being listened to ("Quoi écouter", resume)
// automatic resume: we were listening, the connection drops
static bool rp_ecoutait = false, rp_interne = false;
static int rp_essais = 0;
static uint32_t rp_t = 0;
// the resume came back endlessly to an offline receiver. A receiver that has just failed
// (down, refused, full, link lost with no return) is set aside for 10 minutes; 6 hosts kept at most (the oldest
// is replaced).
static const int RP_NB_ECHECS = 6;
static const uint32_t RP_ECART_MS = 600000;
static PS_TAB(char, rp_echec_hote, [RP_NB_ECHECS][64]);           // PSRAM (nothing more in internal memory)
static PS_TAB(uint32_t, rp_echec_t, [RP_NB_ECHECS]);
static void rp_noter_echec(const char *hote)
{
    if (!hote || !hote[0]) return;
    int k = -1;
    for (int i = 0; i < RP_NB_ECHECS && k < 0; i++) if (!strcmp(rp_echec_hote[i], hote)) k = i;      // already noted
    for (int i = 0; i < RP_NB_ECHECS && k < 0; i++) if (!rp_echec_hote[i][0]) k = i;                  // free slot
    if (k < 0) {                                                                                      // the oldest
        k = 0;
        for (int i = 1; i < RP_NB_ECHECS; i++) if (t_ms - rp_echec_t[i] > t_ms - rp_echec_t[k]) k = i;
    }
    snprintf(rp_echec_hote[k], sizeof rp_echec_hote[k], "%s", hote);
    rp_echec_t[k] = t_ms ? t_ms : 1;
    plat_journal("REPRISE", "ecarte 10 min", hote);
}
static bool rp_a_echoue(const char *hote)
{
    for (int i = 0; i < RP_NB_ECHECS; i++)
        if (rp_echec_hote[i][0] && !strcmp(rp_echec_hote[i], hote)) {
            if (t_ms - rp_echec_t[i] < RP_ECART_MS) return true;
            rp_echec_hote[i][0] = 0;                                    // delay over: allowed again
        }
    return false;
}

static void connecter(const char *hote, uint16_t port, const char *mdp, const char *nom,
                      int proto = cfg::KIWI, bool chiffre = false, const char *chemin = "/")
{
    if (!rp_interne) { rp_ecoutait = false; rp_essais = 0; }    // user's choice: no resume on the old one
    if (strcmp(cfg::R.hote, hote) || cfg::R.port != port || cfg::R.proto != proto) cfg::R.profil[0] = 0;   // other receiver: default band
    cfg::R.proto = (uint8_t)proto;
    cfg::R.chiffre = chiffre;
    char ch[sizeof cfg::R.chemin];
    snprintf(ch, sizeof ch, "%s", chemin && chemin[0] == '/' ? chemin : "/");
    snprintf(cfg::R.chemin, sizeof cfg::R.chemin, "%s", ch);
    if (proto == cfg::KIWI && cfg::R.freq_khz > 32000) cfg::R.freq_khz = 7074.0;   // back to shortwave
    if (proto == cfg::KIWI && cfg::R.mode == cfg::WFM) cfg::R.mode = cfg::FM;
    snprintf(cfg::R.hote, sizeof cfg::R.hote, "%s", hote);
    snprintf(cfg::R.nom, sizeof cfg::R.nom, "%s", nom);
    snprintf(cfg::R.mdp, sizeof cfg::R.mdp, "%s", mdp ? mdp : "");
    cfg::R.port = port;
    cfg::marquer();
    fm::deconnecter();                                 // only one sound at a time: KiwiSDR or FM
    kw::connecter(hote, port, mdp, nom, proto, chiffre, cfg::R.chemin);
}

static void reconnecter()
{
    char h[64], n[48], m[24], c[48];
    snprintf(h, sizeof h, "%s", cfg::R.hote); snprintf(n, sizeof n, "%s", cfg::R.nom);
    snprintf(m, sizeof m, "%s", cfg::R.mdp); snprintf(c, sizeof c, "%s", cfg::R.chemin);
    connecter(h, cfg::R.port, m, n, cfg::R.proto, cfg::R.chiffre, c);
}

// OpenWebRX receiver by its address ("https://sdr.exemple.org/" or "hote:8073")
static bool connecter_url(const char *url, const char *nom)
{
    char h[64], base[48], u[128];
    uint16_t p = 0;
    bool tls = false;
    if (!strstr(url, "://")) snprintf(u, sizeof u, "http://%s", url);
    else snprintf(u, sizeof u, "%s", url);
    if (!fml::analyser_url(u, h, sizeof h, &p, &tls, base, sizeof base)) { message("Adresse OpenWebRX invalide"); return false; }
    connecter(h, p, "", nom && nom[0] ? nom : h, cfg::OWRX, tls, base);
    return true;
}

// search in the receiver list (minimal on-screen keyboard)
static bool rech_on = false, rech_kb = true;
static PS_TAB(char, rech_txt, [64]);                // in PSRAM (internal memory kept for DMA)
// Exploration mode: the Radio screen becomes the light listening screen, unless the full screen is requested
static bool nav_exp = false, exp_radio_complet = false;
static bool acc_affiche = true, acc_memo = true;  // ecran d'accueil (NVS "accueil21")
enum { B_ACC_REG_OUVRIR = 2120, B_ACC_REG_AFFICHE = 2121 };   // Settings line
static void exp_liberer_vue();
static void aller(int e)
{
    if (e != E_RECEPTEURS) rech_on = false;            // the search closes when leaving the screen
    if (nav_exp && e == E_RADIO && !exp_radio_complet) e = E_ECOUTE;
    if (e != E_RADIO) exp_radio_complet = false;
    if (e != E_EXPLO) exp_liberer_vue();
    ecran = e;
    dec::actif(e == E_DECODEURS);
}

static void rappeler_preset(int i)
{
    if (i < 0 || i >= NB_PRESETS) return;
    cfg::R.mode = (uint8_t)PRESETS[i].mode;
    cfg::R.pas = (uint8_t)cfg::pas_par_defaut(cfg::R.mode, cfg::R.freq_khz);
    accorder(PRESETS[i].f);
    aller(E_RADIO);
}

// ============================ RADIO ==========================================
// Radio screen "full waterfall": an info bar of 49 points at the top, spectrum of 44, waterfall down to the bottom
// (146 points = 292 physical lines, 89 before). The bottom controls are in the side menus.
// spectrum at the top, split bar movable by finger, waterfall below, scan/zoom buttons at the bottom
static const int Y_SPEC = 50, Y_BOUT = 240 - 26, Y_FIN = Y_BOUT, H_BARRE = 14;   // the bar carries the frequency scale
static const int H_SPEC_MIN = 26, H_SPEC_MAX = 100;
static int H_SPEC = 56, Y_WF = Y_SPEC + 56 + H_BARRE, H_WF = Y_BOUT - (Y_SPEC + 56 + H_BARRE);
static bool sep_modifie = false;
static void radio_disposer(int h)
{
    H_SPEC = h < H_SPEC_MIN ? H_SPEC_MIN : (h > H_SPEC_MAX ? H_SPEC_MAX : h);
    Y_WF = Y_SPEC + H_SPEC + H_BARRE;
    H_WF = Y_BOUT - Y_WF;
}
static const int Y_BAS = 194;                   // bottom bar of the other screens (FM)

// state of the side menus, spectrum options, FM presets (functions further down, before bouton_photo)
static int tiroir = 0;                  // 0 closed, 1 main (left), 2 controls (right), 3 quick favourites (right)
static float tir_dec = 0, tir_v = 0;    // list scrolling
static uint32_t tir_t0 = 0;             // opening (animation)
// spectrum options (NVS "spec6"): peaks, average, lock on the peak
struct OptSpec { uint8_t version, crete, moy, calage; };
static OptSpec ospec = { 1, 0, 1, 0 };
struct FmPre { float mhz; char url[100]; char nom[48]; char ps[12]; };
static const int NB_FMPRE = 6;
static int favr_ong = 0;
static uint32_t mem_t = 0, mem_min_raz = 0xFFFFFFFF;
static void ospec_sauver() { plat_nvs_ecrire("spec6", &ospec, sizeof ospec); }
static void ospec_charger()
{
    OptSpec o;
    if (plat_nvs_lire("spec6", &o, sizeof o) && o.version == 1) ospec = o;
    if (ospec.moy > 4) ospec.moy = 1;
    uint8_t h = 56;
    if (plat_nvs_lire("sep7", &h, 1)) radio_disposer(h);      // spectrum height chosen by finger
}
static PS_TAB(FmPre, fmpre, [NB_FMPRE]);
static bool fmpre_lu = false;
static void fmpre_charger()
{
    if (fmpre_lu) return;
    fmpre_lu = true;
    if (!plat_nvs_lire("fmpre6", fmpre, sizeof fmpre)) memset(fmpre, 0, sizeof fmpre);
    for (int i = 0; i < NB_FMPRE; i++) {
        fmpre[i].url[99] = 0; fmpre[i].nom[47] = 0; fmpre[i].ps[11] = 0;
        if (!(fmpre[i].mhz >= 64 && fmpre[i].mhz <= 108)) fmpre[i].mhz = 0;
    }
}
static void tir_ouvrir(int t);
static void tiroir_action(int i);
static void favr_rappeler(int i);
static void fmpre_rappeler(int k);
static void fmpre_enregistrer(int k);
static bool panneau_audio = false;
static const int L_BORD = 30;                   // right edge strip: slide up/down = volume
static int glisse_vol0 = 0;
static uint32_t t_vol_bord = 0;                  // last gesture (gauge display); 0 = never
static float cf_aff = -1, span_aff = -1;
static double glisse_f0 = 0;
static float glisse_virt = 0;                    // finger movement, in points, slowed down when it moves slowly

static float khz_par_px() { return kw::cascade_largeur_khz() / wf::L; }
static float x_de_f(double f) { return wf::L / 2 + (float)((f - kw::cascade_centre_khz()) / khz_par_px()); }
static double f_de_x(float x) { return kw::cascade_centre_khz() + (x - wf::L / 2) * khz_par_px(); }
// the same in logical screen points (W points for the waterfall width)
static float kpl() { return kw::cascade_largeur_khz() / W; }
static float xl_de_f(double f) { return W / 2 + (float)((f - kw::cascade_centre_khz()) / kpl()); }
static double f_de_xl(float x) { return kw::cascade_centre_khz() + (x - W / 2) * kpl(); }

// ============================ Bandwidth on the Radio screen ================
// Three ways to set it while listening:
//  - two fingers on the waterfall: spreading them widens, bringing them together narrows;
//  - touch "BP ..." under the frequency: slider and three quick values;
//  - KY-040 knob, 3rd mode (long press: frequency -> volume -> bandwidth).
static uint32_t t_bp = 0;               // last change: value shown large for a moment
static uint32_t bp_popup_jusqua = 0;    // slider open until this time (0 = closed)
static bool pince = false, d2_present = false;
static int d2_x = 0, d2_y = 0;
static float pince_d0 = 1;
static uint32_t pince_bp0 = 0;
static bool pince_zoom = false;         // two fingers on the waterfall = zoom (on the spectrum: filter)
static int pince_z0 = 0, pince_z = 0;
static void zoom(int d);
static int doigts_max = 0;              // 2 as soon as the panel has seen two fingers (indicator in Menu > WiFi)

static int bp_pas(int m) { return m == cfg::CW ? 50 : (m == cfg::WFM ? 10000 : ((m == cfg::AM || m == cfg::FM) ? 500 : 100)); }
static const int *bp_rapides(int m)
{
    static const int V[cfg::NB_MODES][3] = { { 4000, 6000, 9000 }, { 1800, 2400, 2800 }, { 1800, 2400, 2800 },
                                             { 100, 250, 500 }, { 8000, 12000, 16000 }, { 100000, 150000, 200000 } };
    return V[m < cfg::NB_MODES ? m : 0];
}

static void bp_regler(int hz)
{
    int m = cfg::R.mode, p = bp_pas(m);
    hz = (hz + p / 2) / p * p;
    if (hz < cfg::bp_min(m)) hz = cfg::bp_min(m);
    if (hz > cfg::bp_max(m)) hz = cfg::bp_max(m);
    t_bp = t_ms ? t_ms : 1;
    if ((uint32_t)hz == cfg::R.bp[m]) return;
    cfg::R.bp[m] = (uint32_t)hz;
    cfg::marquer();
    kw::regler();
}

// ---- AM: one bandwidth for shortwave, another above 30 MHz (aircraft: 6 kHz) ----
// cfg::R.bp[AM] is the value in use; both values are kept apart (NVS "bp_am").
struct BpAm { uint32_t val[2]; uint8_t dom; };          // dom: 0 below 30 MHz, 1 above
static BpAm bp_am = { { 9000, 6000 }, 0 };
static bool bp_am_change = false;
static uint32_t bp_am_t = 0;
static const uint32_t BP_AM_VHF_ORIGINE = 6000;

static void bp_am_init()
{
    BpAm m;
    int dom = cfg::R.freq_khz >= 30000 ? 1 : 0;
    if (plat_nvs_lire("bp_am", &m, sizeof m) && m.dom <= 1 && m.val[0] >= 2000 && m.val[1] >= 2000) bp_am = m;
    else { bp_am.val[0] = cfg::R.bp[cfg::AM]; bp_am.val[1] = BP_AM_VHF_ORIGINE; bp_am.dom = 0; }   // first time
    if (bp_am.dom != dom) { bp_am.dom = (uint8_t)dom; cfg::R.bp[cfg::AM] = bp_am.val[dom]; }
}

static void bp_am_tic()
{
    int dom = cfg::R.freq_khz >= 30000 ? 1 : 0;
    if (dom != bp_am.dom) {                             // switching shortwave <-> VHF: the other value
        bp_am.dom = (uint8_t)dom;
        cfg::R.bp[cfg::AM] = bp_am.val[dom];
        cfg::marquer();
        if (cfg::R.mode == cfg::AM) kw::regler();
        bp_am_change = true;
        bp_am_t = t_ms;
    } else if (bp_am.val[dom] != cfg::R.bp[cfg::AM]) {  // set by the user: kept for this domain
        bp_am.val[dom] = cfg::R.bp[cfg::AM];
        bp_am_change = true;
        bp_am_t = t_ms;
    }
    if (bp_am_change && t_ms - bp_am_t > 3000) { bp_am_change = false; plat_nvs_ecrire("bp_am", &bp_am, sizeof bp_am); }
}

static int bp_origine_ici(int m) { return m == cfg::AM && cfg::R.freq_khz >= 30000 ? (int)BP_AM_VHF_ORIGINE : cfg::bp_origine(m); }

// original values: of the current mode, or of all modes
static void bp_decalage(int x)          // shift slider: x from 20 to W-20, 50 Hz step, snaps to the centre
{
    int m = cfg::R.mode, dmax = cfg::decal_max(m);
    if (!dmax) return;
    float t = (x - 20) / (float)(W - 40);
    t = t < 0 ? 0 : (t > 1 ? 1 : t);
    int d = (int)lroundf((t * 2 - 1) * dmax / 50.0f) * 50;
    if (abs(d) < dmax / 12) d = 0;
    if (d != cfg::decal[m]) { cfg::decal[m] = d; kw::regler(); }
    bp_popup_jusqua = t_ms + 5000;
}

static void bp_origine(bool tous)
{
    for (int k = 0; k < cfg::NB_MODES; k++) if (tous || k == cfg::R.mode) cfg::decal[k] = 0;
    if (tous) {
        for (int m = 0; m < cfg::NB_MODES; m++) cfg::R.bp[m] = (uint32_t)cfg::bp_origine(m);
        bp_am.val[0] = (uint32_t)cfg::bp_origine(cfg::AM);
        bp_am.val[1] = BP_AM_VHF_ORIGINE;
        cfg::R.bp[cfg::AM] = bp_am.val[bp_am.dom];
        bp_am_change = true;
        bp_am_t = t_ms;
        message("Bandes passantes d'origine pour tous les modes");
    } else {
        cfg::R.bp[cfg::R.mode] = (uint32_t)bp_origine_ici(cfg::R.mode);
    }
    cfg::marquer();
    kw::regler();
    t_bp = t_ms ? t_ms : 1;
}

static void bp_curseur(int x)           // panel slider: x from 20 to W-20
{
    int m = cfg::R.mode;
    float t = (x - 20) / (float)(W - 40);
    t = t < 0 ? 0 : (t > 1 ? 1 : t);
    bp_regler(cfg::bp_min(m) + (int)(t * (cfg::bp_max(m) - cfg::bp_min(m))));
    bp_popup_jusqua = t_ms + 5000;
}

static void bp_dessin()
{
    bool popup = bp_popup_jusqua && (int32_t)(bp_popup_jusqua - t_ms) > 0;
    if (!popup) bp_popup_jusqua = 0;
    bool recent = t_bp && t_ms - t_bp < 1500;
    if (!popup && !recent && !(pince && !pince_zoom)) {
        if (pince && pince_zoom) {                      // zoom preview while pinching
            char t[40];
            float sp = kw::cascade_largeur_khz() * powf(2.0f, (float)(cfg::R.zoom - pince_z));
            if (sp >= 10) snprintf(t, sizeof t, "Zoom %d → %d · %d kHz", cfg::R.zoom, pince_z, (int)lroundf(sp));
            else snprintf(t, sizeof t, "Zoom %d → %d · %.1f kHz", cfg::R.zoom, pince_z, sp);
            int l = largeur_texte(t, POLICE_16) + 28;
            rect_arrondi(CX - l / 2, Y_WF + 4, l, 28, 8, PAN, 235);
            contour_arrondi(CX - l / 2, Y_WF + 4, l, 28, 8, 1, CYAN, 220);
            texte(CX, Y_WF + 9, t, POLICE_16, CYAN, 255, CENTRE);
        }
        return;
    }
    int m = cfg::R.mode;
    char v[16], t[40];
    fmt_hz(v, sizeof v, cfg::R.bp[m]);
    if (!popup) {                                       // pinch or button: value shown large
        snprintf(t, sizeof t, "BP %s", v);
        int l = largeur_texte(t, POLICE_22) + 28;
        rect_arrondi(CX - l / 2, Y_WF + 4, l, 32, 8, PAN, 235);
        contour_arrondi(CX - l / 2, Y_WF + 4, l, 32, 8, 1, AMBRE, 220);
        texte(CX, Y_WF + 8, t, POLICE_22, AMBRE, 255, CENTRE);
        return;
    }
    int dmax = cfg::decal_max(m);
    const int h = dmax ? 116 : 74, y = Y_FIN - 3 - h;
    rect_arrondi(6, y, W - 12, h, 8, PAN, 245);
    contour_arrondi(6, y, W - 12, h, 8, 1, AMBRE, 200);
    zone(6, y, W - 12, h, B_BP);                           // touching the panel does not go through to the waterfall
    snprintf(t, sizeof t, "Bande passante %s", v);
    texte(CX, y + 4, t, POLICE_13, AMBRE, 255, CENTRE);
    float f = (float)(cfg::R.bp[m] - cfg::bp_min(m)) / (float)(cfg::bp_max(m) - cfg::bp_min(m));
    rect_arrondi(20, y + 31, (W - 40), 8, 4, LIGNE);
    rect_arrondi(20, y + 31, (int)((W - 40) * f) + 4, 8, 4, AMBRE);
    disque(20 + (W - 40) * f, y + 35, 9, TXT);
    zone(8, y + 20, W - 16, 28, B_BP_CURS, Z_GLISSE | Z_APPUI);
    reg_curseur(B_BP_CURS, 20, (W - 40), f, (cfg::bp_max(m) - cfg::bp_min(m)) / 100);
    int yb = y + 50;
    if (dmax) {                                         // filter shift: moves a neighbouring interferer away
        int d = cfg::decal[m];
        if (d) snprintf(t, sizeof t, "Décalage du filtre %s%d Hz", d > 0 ? "+" : "−", abs(d));
        else snprintf(t, sizeof t, "Décalage du filtre : centré");
        texte(CX, y + 48, t, POLICE_11, d ? AMBRE : TXT2, 255, CENTRE);
        float fd = (float)(d + dmax) / (2.0f * dmax);
        rect_arrondi(20, y + 73, (W - 40), 6, 3, LIGNE);
        rect(CX, y + 69, 1, 14, TXT2);                 // centre
        int xa = CX, xb = 20 + (int)((W - 40) * fd);
        if (xb < xa) { int k = xa; xa = xb; xb = k; }
        if (xb > xa) rect(xa, y + 73, xb - xa, 6, AMBRE);
        disque(20 + (W - 40) * fd, y + 76, 8, TXT);
        zone(8, y + 62, W - 16, 28, B_BP_DECAL, Z_GLISSE | Z_APPUI);
        reg_curseur(B_BP_DECAL, 20, (W - 40), fd, 2 * dmax / 50);
        yb = y + 92;
    }
    const int *r = bp_rapides(m);
    for (int k = 0; k < 3; k++) {
        char b[16];
        fmt_hz(b, sizeof b, r[k]);
        bouton(12 + k * ((W - 24) / 4), yb, (W - 24) / 4 - 4, 20, b, B_BP_PRE0 + k, (uint32_t)r[k] == cfg::R.bp[m] ? 3 : 0, POLICE_11, Z_APPUI);
    }
    // original value of the mode, filter re-centred (long press: all modes)
    bouton(12 + 3 * ((W - 24) / 4), yb, (W - 24) / 4, 20, "Origine", B_BP_ORIG, (int)cfg::R.bp[m] == bp_origine_ici(m) && !cfg::decal[m] ? 3 : 0, POLICE_11, Z_LONG);
    if (tc_appui && tc_z.id == B_BP_ORIG) bp_popup_jusqua = t_ms + 5000;
}

// two fingers on the waterfall: called before toucher()
static bool pince_tic(bool appui, int x, int y)
{
    if (d2_present && appui) doigts_max = 2;
    else if (appui && doigts_max < 1) doigts_max = 1;
    bool zone_ok = ecran == E_RADIO && !panneau_audio;
    if (!pince) {
        if (!(d2_present && appui && zone_ok)) return false;
        if (y < Y_SPEC || y >= Y_FIN || d2_y < Y_SPEC || d2_y >= Y_FIN) return false;
        float d = hypotf((float)(x - d2_x), (float)(y - d2_y));
        if (d < 24) return false;                       // fingers stuck together: the panel mixes them up
        pince = true;
        pince_d0 = d;
        pince_bp0 = cfg::R.bp[cfg::R.mode];
        pince_zoom = y >= Y_WF && d2_y >= Y_WF;         // both fingers on the waterfall: zoom
        pince_z0 = pince_z = cfg::R.zoom;
        bp_popup_jusqua = 0;
        return true;
    }
    if (!appui) {                                       // all fingers lifted: end (zoom: a single command)
        pince = false;
        if (pince_zoom && pince_z != cfg::R.zoom) zoom(pince_z - cfg::R.zoom);
        pince_zoom = false;
        return true;
    }
    if (d2_present) {
        float d = hypotf((float)(x - d2_x), (float)(y - d2_y));
        if (pince_zoom) {                               // spreading x2 = one zoom step
            if (d >= 16) {
                int z = pince_z0 + (int)lroundf(log2f(d / pince_d0) * 1.5f);
                pince_z = z < 0 ? 0 : (z > 14 ? 14 : z);
            }
        } else if (d >= 16) bp_regler((int)lroundf(pince_bp0 * d / pince_d0));
    }
    return true;                                        // one finger remains: wait for it to lift, without changing anything
}

// ============================ Autoscan ======================================
// Search for the next audible station upwards (+1) or downwards (-1).
// The waterfall already shows the band around the frequency: we look there for the
// next peak above the noise (threshold according to sensitivity), tune to it,
// check it is still there, listen for 5 s then move on.
// Without waterfall (channel without cascade): step by step with the S-meter.
enum { SC_ARRET = 0, SC_CHERCHE, SC_ATTENTE_WF, SC_VERIFIE, SC_ECOUTE, SC_PAS, SC_GLISSE };
static int sc_sens = 0;                 // +1 / -1; 0 = stopped
static bool sc_liste = false;           // scan of the VHF channel list (instead of the peak search)
static int fs_sens = 0;                 // FM autoscan (FM-DX server): +1 / -1, 0 = stopped
static bool mol_existe = false;        // the board has a rotary knob (ESP32-P4: no)
static int mol_reglage = 1;             // KY-040 rotary knob: 0 off, 1 normal, 2 reversed
static int sc_phase = SC_ARRET;
static uint32_t sc_t = 0, sc_n0 = 0;    // start of phase, waterfall line counter
static float sc_cf0 = 0;                // waterfall centre at the start of the wait
static bool sc_sauter = false;          // first skip the signal we are on
static double sc_cible = 0;
static float sc_bruit = 0;              // S-meter mode: estimated noise level
static uint8_t sc_sensibilite = 1;      // 0 low, 1 medium, 2 high
static const uint32_t SC_ECOUTE_MS = 5000;
// language of the board and of the web page (NVS "langue": 1 French, 2 English)
static void langue_choisir(bool en)
{
    if (tr::en() == en) return;
    tr::regler(en);
    uint8_t v = en ? 2 : 1;
    plat_nvs_ecrire("langue", &v, 1);
    message(en ? "English" : "Français");
}
enum { B_LANG_FR = 962, B_LANG_EN = 963 };      // language (main menu)
enum { B_SCAN_RESTER = 950, B_SCAN_PAUSEB, B_SCAN_PAUSE = 952, B_SCAN_ZONE = 955, B_SCAN_MIN = 958, B_SCAN_MAX, B_SCAN_BRAZ };
// improved scan. Pause on a station 5, 15 or 30 s; Stay button; MIN / MAX limits;
// active zones (broadcast bands in AM, amateur bands in SSB/CW): the gaps between them are skipped.
static uint8_t sc_pause_i = 0;          // 0: 5 s, 1: 15 s, 2: 30 s (NVS "scan_pause")
static uint8_t sc_zone_mode = 0;        // 0: whole band, 1: active zones, 2: between the limits (NVS "scan_zone")
static float sc_bmin = 0, sc_bmax = 0;  // limits in kHz (0: not set) (NVS "scan_bornes")
static uint32_t sc_ecoute_ms() { static const uint32_t P[3] = { 5000, 15000, 30000 }; return P[sc_pause_i % 3]; }
static const char *const NOMS_PAUSE[3] = { "5 s", "15 s", "30 s" };
static const char *const NOMS_ZONE[3] = { "Toute la bande", "Zones actives", "Entre bornes" };
struct ZoneScan { float a, b; };
static const ZoneScan ZONES_RADIO[] = { { 148.5f, 283.5f }, { 526.5f, 1606.5f }, { 2300, 2495 }, { 3200, 3400 }, { 3900, 4000 },
    { 4750, 5060 }, { 5900, 6200 }, { 7200, 7450 }, { 9400, 9900 }, { 11600, 12100 }, { 13570, 13870 }, { 15100, 15800 },
    { 17480, 17900 }, { 18900, 19020 }, { 21450, 21850 }, { 25670, 26100 } };
static const ZoneScan ZONES_AMATEUR[] = { { 1810, 2000 }, { 3500, 3800 }, { 5351, 5367 }, { 7000, 7200 }, { 10100, 10150 },
    { 14000, 14350 }, { 18068, 18168 }, { 21000, 21450 }, { 24890, 24990 }, { 28000, 29700 } };
static void scan_options_sauver()
{
    uint8_t b[2] = { (uint8_t)(sc_pause_i + 1), (uint8_t)(sc_zone_mode + 1) };
    plat_nvs_ecrire("scan_opt", b, 2);
    float f[2] = { sc_bmin, sc_bmax };
    plat_nvs_ecrire("scan_bornes", f, sizeof f);
}
// next frequency to explore: respects the limits or the active zones (f: wanted frequency, direction +1/-1)
static double scan_limiter(double f, int sens)
{
    float bmin = kw::bande_min_khz(), bmax = kw::bande_max_khz();
    if (sc_zone_mode == 2 && sc_bmin > 0 && sc_bmax > sc_bmin + 1) {
        float a = sc_bmin > bmin ? sc_bmin : bmin, b = sc_bmax < bmax ? sc_bmax : bmax;
        if (b > a + 1) { bmin = a; bmax = b; }
    }
    if (sc_zone_mode == 1 && cfg::R.mode != cfg::FM) {
        const ZoneScan *z = cfg::R.mode == cfg::AM ? ZONES_RADIO : ZONES_AMATEUR;
        int n = cfg::R.mode == cfg::AM ? (int)(sizeof ZONES_RADIO / sizeof ZONES_RADIO[0]) : (int)(sizeof ZONES_AMATEUR / sizeof ZONES_AMATEUR[0]);
        for (int i = 0; i < n; i++) if (f >= z[i].a && f <= z[i].b && z[i].a >= bmin && z[i].b <= bmax) return f;   // inside a zone
        // outside a zone: start of the next zone in the scan direction (wraps around)
        int best = -1;
        for (int k = 0; k < n; k++) {
            int i = sens > 0 ? k : n - 1 - k;
            if (z[i].a < bmin || z[i].b > bmax) continue;
            if ((sens > 0 && z[i].a > f) || (sens < 0 && z[i].b < f)) { best = i; break; }
        }
        if (best < 0) for (int k = 0; k < n; k++) { int i = sens > 0 ? k : n - 1 - k; if (z[i].a >= bmin && z[i].b <= bmax) { best = i; break; } }
        if (best >= 0) return sens > 0 ? z[best].a + 1 : z[best].b - 1;
    }
    if (f > bmax - 1) return bmin + 1;               // end: start again from the other side
    if (f < bmin + 1) return bmax - 1;
    return f;
}
static bool scan_hors_limites(double f)          // station found outside the limits / zones
{
    return fabs(scan_limiter(f, 1) - f) > 0.001;
}
static float sc_seuil_db() { static const float S[3] = { 22, 15, 9 }; return S[sc_sensibilite % 3]; }
static const char *const NOMS_SENSIB[3] = { "Faible", "Moyen", "Fort" };
static int sc_vitesse = 1;              // 1..4: each press on the same button speeds up
static int sc_zoom0 = -1;               // user's zoom, restored when stopping (KiwiSDR: wider view to go faster)
static uint32_t sc_cpt_bande = 0;       // OpenWebRX: last band spectrum examined
// depending on the speed: expected waterfall lines and delays (ms)
static int sc_lignes() { static const int V[4] = { 4, 3, 2, 2 }; return V[(sc_vitesse - 1) & 3]; }
static uint32_t sc_attente() { static const uint32_t V[4] = { 400, 300, 200, 150 }; return V[(sc_vitesse - 1) & 3]; }
static uint32_t sc_verif() { static const uint32_t V[4] = { 600, 450, 350, 300 }; return V[(sc_vitesse - 1) & 3]; }

// KiwiSDR: the view widens by one step per speed (each jump covers more frequencies)
static bool sc_affiner = false;         // station found in the wide view: re-tune at the user's zoom
static float sc_kpp_large = 0;

static bool regler_zoom_scan(int z)
{
    if (z < 0) z = 0;
    if (z == cfg::R.zoom) return false;
    cfg::R.zoom = (uint8_t)z;
    kw::regler_cascade();
    return true;
}
static bool scan_zoom()       // true if the view changes (new lines must be waited for)
{
    if (cfg::R.proto == cfg::OWRX || sc_zoom0 < 0) return false;
    return regler_zoom_scan(sc_zoom0 - (sc_vitesse - 1));
}

static void scan_sensibilite(int v)
{
    sc_sensibilite = (uint8_t)(v < 0 ? 0 : (v > 2 ? 2 : v));
    uint8_t b = sc_sensibilite + 1;                    // 0 = never saved
    plat_nvs_ecrire("scan_sens", &b, 1);
}

static void scan_arreter(const char *pourquoi = nullptr)
{
    if (!sc_sens) return;
    sc_sens = 0;
    sc_phase = SC_ARRET;
    sc_liste = false;
    if (sc_zoom0 >= 0 && cfg::R.zoom != sc_zoom0) { cfg::R.zoom = (uint8_t)sc_zoom0; kw::regler_cascade(); }
    sc_zoom0 = -1;
    if (pourquoi) message(pourquoi);
}

static void scan_lancer(int sens)
{
    if (kw::etat() != kw::ACTIF) { message("Connecte-toi d'abord à un récepteur"); return; }
    if (kw::cascade_forcee()) { message("Mesure des bandes en cours"); return; }    // the waterfall is looking elsewhere
    if (sc_sens) scan_arreter();                       // the other direction: start again from zero
    sc_sens = sens > 0 ? 1 : -1;
    sc_phase = kw::sans_cascade() ? SC_PAS : SC_CHERCHE;
    sc_sauter = true;                                  // we may be starting from a station
    sc_t = t_ms;
    sc_bruit = 0;
    sc_vitesse = 1;
    sc_zoom0 = cfg::R.zoom;
    sc_cpt_bande = 0;
    if (sc_zone_mode && scan_hors_limites(cfg::R.freq_khz)) accorder(scan_limiter(cfg::R.freq_khz, sc_sens));
}

// scan button or command: starts, speeds up (speeds 1 to 4) or stops (5th press)
static void scan_appui(int sens)
{
    int d = sens > 0 ? 1 : -1;
    if (sc_liste) { scan_arreter(); return; }           // list scan: the button stops it
    if (sc_sens != d) { scan_lancer(d); return; }
    if (++sc_vitesse > 4) { scan_arreter(); return; }
    if (sc_phase == SC_CHERCHE || sc_phase == SC_ATTENTE_WF) {
        if (scan_zoom()) { sc_phase = SC_ATTENTE_WF; sc_t = t_ms; sc_n0 = wf::compteur() ? wf::compteur() : 1; sc_cf0 = kw::cascade_centre_khz(); }
    }
}

// frequency to set for a peak seen at f_pic (depending on the mode)
static double grille(double f, double pas_khz) { return floor(f / pas_khz + 0.5) * pas_khz; }

static double scan_caler(double f_pic)
{
    if (f_pic >= 30000) {                               // VHF / UHF: usual channel grids
        switch (cfg::R.mode) {
        case cfg::WFM: return grille(f_pic, 50);                       // FM radio: 50 kHz (100 kHz most often)
        case cfg::FM: return grille(f_pic, 12.5);                      // 12.5 kHz channels
        case cfg::AM: return grille(f_pic, 25.0 / 3);                  // aircraft: 8.33 kHz (multiple of 25 kHz)
        default: break;
        }
    }
    switch (cfg::R.mode) {
    case cfg::USB: return floor((f_pic - 1.0) * 10 + 0.5) / 10;      // the voice is above the carrier
    case cfg::LSB: return floor((f_pic + 1.0) * 10 + 0.5) / 10;
    case cfg::AM: {
        double r5 = floor(f_pic / 5 + 0.5) * 5;
        if (f_pic >= 1800 && fabs(r5 - f_pic) <= 1.5) return r5;    // shortwave: 5 kHz grid
        return floor(f_pic + 0.5);
    }
    default: return floor(f_pic * 100 + 0.5) / 100;
    }
}

// searches in the visible spectrum; returns true and the frequency of the peak found
static bool scan_chercher_spectre(double *f_pic)
{
    const float *sp = wf::spectre();
    float seuil = wf::plancher_db() + sc_seuil_db();
    float kpp = khz_par_px();
    if (kpp <= 0) return false;
    float bmin = kw::bande_min_khz() + 2, bmax = kw::bande_max_khz() - 2;
    int x = (int)lroundf(x_de_f(cfg::R.freq_khz));
    int d = sc_sens;
    auto dedans = [&](int xx) {
        if (xx < 2 || xx > wf::L - 3) return false;
        double f = f_de_x((float)xx);
        return f > bmin && f < bmax;
    };
    // next to the current frequency (half the bandwidth, at least 2 px)
    int bas_hz, haut_hz;
    cfg::bande_passante_ecran(cfg::R.mode, cfg::R.bp[cfg::R.mode], &bas_hz, &haut_hz);
    int ecart = (int)ceilf(((haut_hz - bas_hz) / 2000.0f) / kpp);
    if (ecart < 2) ecart = 2;
    if (sc_sauter) {
        x += d * ecart;
        while (dedans(x) && sp[x] > seuil) x += d;     // end of the signal we are on
    } else {
        x += d;
    }
    while (dedans(x) && sp[x] <= seuil) x += d;        // noise
    if (!dedans(x)) return false;
    // top of the signal found (at most 12 kHz further)
    int xm = x, lim = (int)(12 / kpp) + 1;
    for (int k = 0; k < lim && dedans(x) && sp[x] > seuil; k++, x += d)
        if (sp[x] > sp[xm]) xm = x;
    *f_pic = f_de_x((float)xm);
    return true;
}

static float *tri_bande()                // working array (band spectrum sort) in PSRAM
{
    static float *t = nullptr;
    if (!t) t = (float *)plat_malloc_ps(sizeof(float) * kw::NB_BANDE);
    return t;
}

// OpenWebRX: search in the spectrum of the whole band (looping from one end to the other)
static bool scan_chercher_bande(const float *db, int n, double *f_pic)
{
    float bmin = kw::bande_min_khz(), bmax = kw::bande_max_khz();
    double kpb = (bmax - bmin) / n;                     // kHz per point
    if (kpb <= 0) return false;
    float *tri = tri_bande();
    if (!tri) return false;
    memcpy(tri, db, n * sizeof(float));
    std::nth_element(tri, tri + n / 4, tri + n);
    float seuil = tri[n / 4] + sc_seuil_db();
    int marge = n / 40;                                  // band edges (receiver filter) ignored
    auto dedans = [&](int i) { return i >= marge && i < n - marge; };
    int d = sc_sens;
    int i = (int)((cfg::R.freq_khz - bmin) / kpb);
    int bas_hz, haut_hz;
    cfg::bande_passante_ecran(cfg::R.mode, cfg::R.bp[cfg::R.mode], &bas_hz, &haut_hz);
    int ecart = (int)ceil(((haut_hz - bas_hz) / 2000.0) / kpb);
    if (ecart < 1) ecart = 1;
    int pas_faits = 0;
    auto avancer = [&]() { i += d; pas_faits++; if (!dedans(i)) i = d > 0 ? marge : n - marge - 1; };
    if (sc_sauter) {
        for (int k = 0; k < ecart; k++) avancer();
        while (pas_faits < n && db[i] > seuil) avancer();   // end of the signal we are on
    } else {
        avancer();
    }
    while (pas_faits < n && db[i] <= seuil) avancer();      // noise
    if (pas_faits >= n) return false;
    int im = i, lim = (int)(12 / kpb) + 1;                  // top of the signal
    for (int k = 0; k < lim && dedans(i) && db[i] > seuil; k++, i += d)
        if (db[i] > db[im]) im = i;
    *f_pic = bmin + (im + 0.5) * kpb;
    return true;
}

// ---- scan of the VHF channel list (OpenWebRX): like a radio scanner ----
// We go through the channels of the list that are in the band; in the spectrum of the whole band,
// a channel where someone is talking rises above the noise: tune to it and listen as long as it talks (+ 3 s).
struct CanalScan { double khz; uint8_t mode; char nom[40]; char type[24]; };
static const int MAX_SCAN_LISTE = 96;
static CanalScan *sl = nullptr;           // [MAX_SCAN_LISTE] in PSRAM
static int sl_n = 0, sl_i = -1;
static uint32_t sl_t_actif = 0;
static const uint32_t SL_MAINTIEN_MS = 3000;

static bool sl_actif(const float *db, int nb, float seuil, double khz, int mode)
{
    float bmin = kw::bande_min_khz(), kpb = (kw::bande_max_khz() - bmin) / nb;
    if (kpb <= 0) return false;
    int i = (int)((khz - bmin) / kpb);
    float largeur = mode == cfg::WFM ? 60 : 3.5f;       // channel half-width (kHz)
    int r = (int)(largeur / kpb) + 1;
    for (int k = i - r; k <= i + r; k++) if (k >= 0 && k < nb && db[k] > seuil) return true;
    return false;
}

static void liste_tic()
{
    const float *db;
    uint32_t cpt;
    int nb = kw::spectre_bande(&db, &cpt);
    if (nb <= 0 || !db || !sl_n) return;
    if (cpt == sc_cpt_bande) return;                    // a new spectrum each time
    sc_cpt_bande = cpt;
    float *tri = tri_bande();
    if (!tri) return;
    memcpy(tri, db, nb * sizeof(float));
    std::nth_element(tri, tri + nb / 4, tri + nb);
    float seuil = tri[nb / 4] + sc_seuil_db();
    if (sc_phase == SC_ECOUTE) {                        // is the channel being listened to still talking?
        if (sl_i >= 0 && sl_actif(db, nb, seuil, sl[sl_i].khz, sl[sl_i].mode)) { sl_t_actif = t_ms; return; }
        if (t_ms - sl_t_actif < SL_MAINTIEN_MS) return;
        sc_phase = SC_CHERCHE;
    }
    for (int k = 1; k <= sl_n; k++) {                   // the next one that talks, after the channel being listened to
        int i = ((sl_i < 0 ? -1 : sl_i) + k) % sl_n;
        if (!sl_actif(db, nb, seuil, sl[i].khz, sl[i].mode)) continue;
        sl_i = i;
        cfg::R.mode = sl[i].mode;
        accorder(sl[i].khz);
        sc_phase = SC_ECOUTE;
        sl_t_actif = t_ms;
        return;
    }
}

static bool sl_fav = false;               // the scanned list is the favourites
static void fav_tic();

static void scan_liste_lancer(int cats)
{
    sl_fav = false;
    if (kw::etat() != kw::ACTIF || cfg::R.proto != cfg::OWRX) { message("Scan des canaux : connecte-toi à un récepteur VHF/UHF"); return; }
    if (!sl) sl = (CanalScan *)plat_malloc_ps(sizeof(CanalScan) * MAX_SCAN_LISTE);
    static const vhf::Canal **v = nullptr;
    if (!v) v = (const vhf::Canal **)plat_malloc_ps(sizeof(void *) * 2000);
    if (!sl || !v) return;
    int n = vhf::chercher(cats, "", v, 2000);
    float a = kw::bande_min_khz(), b = kw::bande_max_khz();
    sl_n = 0;
    for (int i = 0; i < n && sl_n < MAX_SCAN_LISTE; i++) {
        if (v[i]->khz < a || v[i]->khz > b) continue;
        bool double_ = false;                           // a frequency shared by two aerodromes: once
        for (int k = 0; k < sl_n && !double_; k++) double_ = fabs(sl[k].khz - v[i]->khz) < 0.5;
        if (double_) continue;
        CanalScan &c = sl[sl_n++];
        c.khz = v[i]->khz;
        c.mode = v[i]->mode;
        snprintf(c.nom, sizeof c.nom, "%s", v[i]->nom);
        snprintf(c.type, sizeof c.type, "%s", v[i]->type);
    }
    if (!sl_n) { message("Aucun canal de la liste dans cette bande : choisis une autre bande"); return; }
    if (sc_sens) scan_arreter();
    sc_sens = 1;
    sc_liste = true;
    sc_phase = SC_CHERCHE;
    sl_i = -1;
    sc_cpt_bande = 0;
    sc_t = t_ms;
}

// ---- sweep: the scan goes through the intermediate frequencies (display and sound), like an old scanner ----
static double sg_f0 = 0, sg_f1 = 0;
static uint32_t sg_t = 0, sg_duree = 0;
static int sg_suite = SC_CHERCHE;

static double sg_grille()               // step of the intermediate frequencies (kHz)
{
    double f = cfg::R.freq_khz;
    if (f >= 30000) return cfg::R.mode == cfg::WFM ? 100 : 12.5;
    switch (cfg::R.mode) {
    case cfg::AM: return f < 1800 ? 9 : 5;
    case cfg::CW: return 0.5;
    case cfg::FM: return 5;
    default: return 1;
    }
}

static void sg_arrivee()
{
    accorder(sg_f1);
    sc_phase = sg_suite;
    sc_t = t_ms;
    sc_n0 = wf::compteur();
    sc_cf0 = kw::cascade_centre_khz();
    uint32_t cpt;
    if (kw::spectre_bande(nullptr, &cpt) > 0 && sg_suite == SC_VERIFIE) sc_cpt_bande = cpt;   // new spectra after arrival
}

// goes towards "cible" through the intermediate frequencies, then moves to the "suite" phase
static void glisser(double cible, int suite)
{
    sg_f0 = cfg::R.freq_khz;
    sg_f1 = cible;
    sg_suite = suite;
    double dist = (cible - sg_f0) * sc_sens;                // in the scan direction
    bool owrx = kw::spectre_bande(nullptr, nullptr) > 0;
    double ref = owrx ? (kw::bande_max_khz() - kw::bande_min_khz()) * 0.25 : kw::cascade_largeur_khz() * 0.45;
    if (dist <= sg_grille() * 1.5 || ref <= 0 || (!owrx && dist > ref * 1.6)) { sg_arrivee(); return; }   // very close, or end of band
    static const uint32_t DMAX[4] = { 1400, 900, 550, 320 };
    double r = dist / ref;
    if (r > 1) r = 1;
    sg_duree = (uint32_t)(DMAX[(sc_vitesse - 1) & 3] * (0.35 + 0.65 * r));
    sg_t = t_ms;
    sc_phase = SC_GLISSE;
}

static void sg_tic()
{
    uint32_t e = t_ms - sg_t;
    if (e >= sg_duree) { sg_arrivee(); return; }
    double g = sg_grille();
    double f = sg_f0 + (sg_f1 - sg_f0) * e / sg_duree;
    f = floor(f / g + 0.5) * g;
    if (fabs(f - cfg::R.freq_khz) >= g * 0.5) accorder(f);
}

static void molette_dessin();
static void signal_dessin();
static void cw_bandeau();
static bool cw_bandeau_visible();
static void mr_dessin();
static void fb_dessin();
static void fb_lancer();
static int mfm_phase();
static void af_station_trouvee();
static void scan_tic()
{
    kw::pause_etiquettes(sc_sens && !sc_liste && sc_phase != SC_ECOUTE);   // no labels requested during the search
    if (!sc_sens) return;
    if (sc_phase == SC_GLISSE) { if (kw::etat() != kw::ACTIF) scan_arreter(); else sg_tic(); return; }
    if (sc_liste) {
        if (kw::etat() != kw::ACTIF) { scan_arreter(); return; }
        if (sl_fav && cfg::R.proto != cfg::OWRX) fav_tic(); else liste_tic();
        return;
    }
    if (kw::etat() != kw::ACTIF) { scan_arreter(); return; }
    uint32_t age = t_ms - sc_t;
    switch (sc_phase) {
    case SC_CHERCHE: {
        if (kw::sans_cascade()) { sc_phase = SC_PAS; sc_t = t_ms; break; }
        if (scan_zoom()) {                              // view widened according to speed: new lines first
            sc_phase = SC_ATTENTE_WF; sc_t = t_ms; sc_n0 = wf::compteur() ? wf::compteur() : 1; sc_cf0 = kw::cascade_centre_khz();
            break;
        }
        double fp;
        const float *bdb;
        uint32_t cpt;
        int nb = kw::spectre_bande(&bdb, &cpt);
        if (nb > 0 && bdb) {                            // OpenWebRX: the whole band at once
            if (cpt == sc_cpt_bande) break;             // wait for a new spectrum
            sc_cpt_bande = cpt;
            if (scan_chercher_bande(bdb, nb, &fp)) {
                sc_cible = scan_caler(fp);
                sc_t = t_ms;
                sc_n0 = wf::compteur();
                glisser(sc_cible, SC_VERIFIE);
            }
            break;
        }
        if (scan_chercher_spectre(&fp) && sc_zone_mode && scan_hors_limites(fp)) {
            // peak outside the limits or zones: go straight to the next step
            sc_sauter = false;
            sc_t = t_ms;
            sc_n0 = wf::compteur();
            sc_cf0 = kw::cascade_centre_khz();
            glisser(scan_limiter(fp + sc_sens * kw::cascade_largeur_khz() * 0.45, sc_sens), SC_ATTENTE_WF);
            break;
        }
        if (scan_chercher_spectre(&fp)) {
            sc_cible = scan_caler(fp);
            sc_affiner = false;
            if (sc_zoom0 >= 0 && cfg::R.zoom != sc_zoom0) {   // wide view: back to the user's zoom to aim precisely
                sc_kpp_large = khz_par_px();
                regler_zoom_scan(sc_zoom0);
                sc_affiner = true;
            }
            sc_t = t_ms;
            sc_n0 = wf::compteur();
            sc_cf0 = kw::cascade_centre_khz();
            glisser(sc_cible, SC_VERIFIE);
            break;
        } else {
            // nothing in the visible part: move on by almost half a width
            float sp = kw::cascade_largeur_khz();
            double f = scan_limiter(cfg::R.freq_khz + sc_sens * sp * 0.45, sc_sens);   // limits / zones
            sc_sauter = false;
            sc_t = t_ms;
            sc_n0 = wf::compteur();
            sc_cf0 = kw::cascade_centre_khz();
            glisser(f, SC_ATTENTE_WF);
        }
        break;
    }
    case SC_ATTENTE_WF: {
        // the waterfall must have moved, then received a few new lines
        static uint32_t n_depl = 0;
        if (fabsf(kw::cascade_centre_khz() - sc_cf0) > 1e-3f) { sc_cf0 = kw::cascade_centre_khz(); n_depl = wf::compteur(); sc_n0 = 0; }
        uint32_t ref = sc_n0 ? sc_n0 : n_depl;
        if ((wf::compteur() - ref >= (uint32_t)sc_lignes() + 1 && age > sc_attente()) || age > 6000) { sc_phase = SC_CHERCHE; sc_t = t_ms; }
        break;
    }
    case SC_VERIFIE: {
        if (kw::spectre_bande(nullptr, nullptr) > 0) {   // OpenWebRX: check in the band spectrum
            const float *bdb;
            uint32_t cpt;
            int nb = kw::spectre_bande(&bdb, &cpt);
            if (cpt - sc_cpt_bande < 2 || age < sc_verif()) break;
            float bmin = kw::bande_min_khz(), kpb = (kw::bande_max_khz() - bmin) / nb;
            float *tri = tri_bande();
            if (!tri) break;
            memcpy(tri, bdb, nb * sizeof(float));
            std::nth_element(tri, tri + nb / 4, tri + nb);
            float seuil = tri[nb / 4] + sc_seuil_db();
            double fv = cfg::R.mode == cfg::USB ? sc_cible + 1.0 : (cfg::R.mode == cfg::LSB ? sc_cible - 1.0 : sc_cible);
            int i = (int)((fv - bmin) / kpb), r = 2 + (int)(1.5f / kpb);
            bool ok = false;
            for (int k = i - r; k <= i + r; k++) if (k >= 0 && k < nb && bdb[k] > seuil) ok = true;
            sc_cpt_bande = cpt;
            sc_sauter = true;
            sc_phase = ok ? SC_ECOUTE : SC_CHERCHE;
            sc_t = t_ms;
            break;
        }
        uint32_t lignes = sc_affiner ? 5 : (uint32_t)(sc_lignes() > 2 ? 3 : 2);
        if (wf::compteur() - sc_n0 < lignes || age < (sc_affiner ? 900 : sc_verif())) break;
        // still above the noise around the target?
        const float *sp = wf::spectre();
        float seuil = wf::plancher_db() + sc_seuil_db();
        double fv = cfg::R.mode == cfg::USB ? sc_cible + 1.0 : (cfg::R.mode == cfg::LSB ? sc_cible - 1.0 : sc_cible);
        int x = (int)lroundf(x_de_f(fv));
        int r = 2 + (int)((sc_affiner ? sc_kpp_large * 1.5f : 1.5f) / khz_par_px());
        bool ok = false;
        int xm = -1;
        for (int k = x - r; k <= x + r; k++)
            if (k >= 0 && k < wf::L && sp[k] > seuil) { ok = true; if (xm < 0 || sp[k] > sp[xm]) xm = k; }
        if (ok && sc_affiner && xm >= 0) {             // re-tune on the top seen with more detail
            double fp = f_de_x((float)xm);
            sc_cible = scan_caler(fp);
            accorder(sc_cible);
        }
        sc_affiner = false;
        sc_sauter = true;
        sc_phase = ok ? SC_ECOUTE : SC_CHERCHE;
        sc_t = t_ms;
        if (ok) af_station_trouvee();                   // automatic fine tuning on the station
        break;
    }
    case SC_ECOUTE:
        if (age >= sc_ecoute_ms()) { sc_phase = kw::sans_cascade() ? SC_PAS : SC_CHERCHE; sc_sauter = true; sc_t = t_ms; }
        break;
    case SC_PAS: {
        // without waterfall: one step, then read the S-meter 400 ms later
        if (!kw::sans_cascade()) { sc_phase = SC_CHERCHE; sc_t = t_ms; break; }
        if (age < 400) break;
        float r = kw::rssi_dbm();
        if (sc_bruit == 0) sc_bruit = r;
        else if (r < sc_bruit) sc_bruit += (r - sc_bruit) * 0.5f;
        else sc_bruit += (r - sc_bruit) * 0.05f;
        if (!sc_sauter && r > sc_bruit + sc_seuil_db()) { sc_phase = SC_ECOUTE; sc_t = t_ms; break; }
        sc_sauter = false;
        double p = cfg::R.mode == cfg::AM ? (cfg::R.freq_khz < 1800 ? 9 : 5) : (cfg::R.mode == cfg::CW ? 0.5 : 2);
        double f = scan_limiter(cfg::R.freq_khz + sc_sens * p, sc_sens);   // limits / zones
        accorder(f);
        sc_t = t_ms;
        break;
    }
    default: break;
    }
}

// banner on the waterfall during the scan
static void scan_dessin()
{
    if (!sc_sens) return;
    if (sc_liste) {
        bool ec = sc_phase == SC_ECOUTE && sl_i >= 0;
        char t[80], l2[80];
        if (ec) {
            snprintf(t, sizeof t, "%s", tronquer(sl[sl_i].nom, POLICE_13, 270));
            if (sl_fav && cfg::R.proto != cfg::OWRX) snprintf(l2, sizeof l2, "favori · 10 s au plus · touche l'écran pour rester");
            else snprintf(l2, sizeof l2, "%s · touche l'écran pour arrêter", sl[sl_i].type);
        } else {
            int pts = (t_ms / 350) % 4;
            snprintf(t, sizeof t, sl_fav ? "Scan de %d favoris%.*s" : "Scan de %d canaux%.*s", sl_n, pts, "...");
            snprintf(l2, sizeof l2, sl_fav ? "Arrêt sur le favori qui parle · touche l'écran pour arrêter" : "Arrêt sur le canal qui parle · touche l'écran pour arrêter");
        }
        int l = largeur_texte(t, POLICE_13) + 24;
        int l2l = largeur_texte(l2, POLICE_11) + 24;
        if (l < l2l) l = l2l;
        if (l > W - 4) l = W - 4;
        int x = CX - l / 2, y = Y_WF + 30;
        uint16_t c = ec ? VERT : AMBRE;
        rect_arrondi(x, y, l, 40, 8, PAN, 225);
        contour_arrondi(x, y, l, 40, 8, 1, c, 220);
        texte(CX, y + 4, t, POLICE_13, c, 255, CENTRE);
        texte(CX, y + 22, tronquer(l2, POLICE_11, l - 8), POLICE_11, TXT2, 255, CENTRE);
        return;
    }
    char t[64];
    const char *fl = sc_sens > 0 ? "▲" : "▼";
    if (sc_phase == SC_ECOUTE) {
        int reste = (int)((sc_ecoute_ms() - (t_ms - sc_t) + 999) / 1000);
        if (reste < 1) reste = 1;
        snprintf(t, sizeof t, "Station trouvée · reprise dans %d s", reste);
    } else {
        int pts = (t_ms / 350) % 4;
        snprintf(t, sizeof t, "Recherche %s · vitesse %d/4%.*s", fl, sc_vitesse, pts, "...");
    }
    int l = largeur_texte(t, POLICE_13) + 24;
    if (l < 250) l = 250;
    int x = CX - l / 2, y = Y_WF + 30;
    rect_arrondi(x, y, l, 40, 8, PAN, 225);
    contour_arrondi(x, y, l, 40, 8, 1, sc_phase == SC_ECOUTE ? VERT : AMBRE, 220);
    texte(CX, y + 4, t, POLICE_13, sc_phase == SC_ECOUTE ? VERT : AMBRE, 255, CENTRE);
    char l2[64];
    if (sc_phase == SC_ECOUTE) snprintf(l2, sizeof l2, "Ailleurs sur l'écran : arrêt");
    else if (sc_zone_mode) snprintf(l2, sizeof l2, "%s · %s", NOMS_ZONE[sc_zone_mode], sc_vitesse < 4 ? "même bouton : plus vite" : "toucher : arrêt");
    else snprintf(l2, sizeof l2, "%s", sc_vitesse < 4 ? "Même bouton : plus vite · ailleurs : arrêt" : "Touche l'écran pour arrêter");
    texte(CX, y + 22, l2, POLICE_11, TXT2, 255, CENTRE);
    // on a station: Stay (the scan stops here) and pause duration (5 / 15 / 30 s)
    if (sc_phase == SC_ECOUTE) {
        int yb = y + 44;
        char p[24];
        snprintf(p, sizeof p, "Pause %s", NOMS_PAUSE[sc_pause_i % 3]);
        bouton(CX - 124, yb, 120, 26, "Rester ici", B_SCAN_RESTER, 1, POLICE_13);
        bouton(CX + 4, yb, 120, 26, p, B_SCAN_PAUSEB, 0, POLICE_13);
    }
}

// search buttons (double triangle, car-radio style)
static void bouton_scan(int x, int y, int sens, int id, int l = 28, int h = 20)
{
    bool fmid = id == B_FMSCAN_BAS || id == B_FMSCAN_HAUT;
    bool actif = (fmid ? fs_sens : sc_sens) == sens;
    bouton(x, y, l, h, "", id, actif ? 3 : 0, POLICE_16, Z_APPUI);
    uint16_t c = actif ? SOMBRE : TXT;
    float cx = x + l / 2.0f, cy = y + h / 2.0f;
    for (int k = 0; k < 2; k++) {
        float ox = cx + (sens > 0 ? (k ? 0 : -6) : (k ? 0 : 6));
        triangle(ox, cy - 5, ox, cy + 5, ox + 6 * sens, cy, c);
    }
}

static double arrondi_pas(double f, int pas_hz)
{
    double p = pas_hz / 1000.0;
    return floor(f / p + 0.5) * p;
}

// the waterfall follows the centre / zoom changes sent to the KiwiSDR
static void suivre_cascade()
{
    // KiwiSDR: the image is already shifted by the network task when the lines arrive (position read in each
    // line); here only for OpenWebRX (spectrum cut by the board) or if the header cannot be used.
    if (kw::cascade_geometrie_reelle()) { cf_aff = kw::cascade_centre_khz(); span_aff = kw::cascade_largeur_khz(); return; }
    float cf = kw::cascade_centre_khz(), sp = kw::cascade_largeur_khz();
    if (span_aff < 0 || fabsf(sp - span_aff) > 1e-4f) {
        if (span_aff >= 0) wf::effacer();
    } else if (fabsf(cf - cf_aff) > 1e-5f) {
        int px = (int)lroundf((cf_aff - cf) / (sp / wf::L));
        if (px) wf::decaler(px);
        else return;                                   // shift < 1 pixel: wait
    }
    cf_aff = cf;
    span_aff = sp;
}

// ============================ Signal present? (squelch, favourites scan, voice-activated recording) ==========
// We look at the waterfall where the filter is: a signal there rises above the background noise (25th percentile of the view).
// connu = false when it cannot be known (no waterfall, view busy with a measurement): the sound is then let through.
static bool signal_ici(float seuil_db, bool *connu)
{
    *connu = false;
    if (kw::etat() != kw::ACTIF || kw::sans_cascade() || kw::cascade_forcee() || wf::compteur() == 0) return true;
    float kpp = khz_par_px();
    if (kpp <= 0) return true;
    int bas, haut;
    cfg::bande_passante_ecran(cfg::R.mode, cfg::R.bp[cfg::R.mode], &bas, &haut);
    double f0 = kw::cascade_centre_khz() - kw::cascade_largeur_khz() / 2;
    double a = cfg::R.freq_khz + bas / 1000.0, b = cfg::R.freq_khz + haut / 1000.0;
    if (b - a < 3 * kpp) { double m = (a + b) / 2; a = m - 1.5 * kpp; b = m + 1.5 * kpp; }   // at least 3 points
    int n = quoi::compter(wf::spectre(), wf::L, f0, kpp, a, b, seuil_db, 0, nullptr, nullptr);
    if (n < 0) return true;
    *connu = true;
    return n > 0;
}

static const uint32_t FAV_ECOUTE_MS = 10000;
// ---- favourites scan on a KiwiSDR: go to each favourite, see if there is a signal, listen as long as it lasts ----
static void fav_tic()
{
    uint32_t age = t_ms - sc_t;
    bool connu;
    switch (sc_phase) {
    case SC_CHERCHE:
        sl_i = (sl_i + 1) % sl_n;
        cfg::R.mode = sl[sl_i].mode;
        cfg::R.pas = (uint8_t)cfg::pas_par_defaut(cfg::R.mode, sl[sl_i].khz);
        accorder(sl[sl_i].khz);
        sc_phase = SC_ATTENTE_WF;
        sc_t = t_ms;
        break;
    case SC_ATTENTE_WF:                                 // the time for the waterfall to reach the new frequency
        if (age < 450) break;
        wf::effacer();
        span_aff = -1;
        sc_n0 = wf::compteur();
        sc_phase = SC_VERIFIE;
        sc_t = t_ms;
        break;
    case SC_VERIFIE: {
        bool lignes = wf::compteur() - sc_n0 >= 3;
        if (!lignes && age < 2500) break;
        bool s = lignes && signal_ici(sc_seuil_db(), &connu) && connu;
        if (s) { sc_phase = SC_ECOUTE; sl_t_actif = t_ms; sc_t = t_ms; }
        else sc_phase = SC_CHERCHE;
        break;
    }
    case SC_ECOUTE:                                     // as long as it talks, 10 s at most (a continuous station does not block the scan)
        if (signal_ici(sc_seuil_db(), &connu)) sl_t_actif = t_ms;
        if (t_ms - sl_t_actif > SL_MAINTIEN_MS || age > FAV_ECOUTE_MS) sc_phase = SC_CHERCHE;
        break;
    default: sc_phase = SC_CHERCHE; break;
    }
}

static void scan_favoris_lancer()
{
    if (kw::etat() != kw::ACTIF) { message("Connecte-toi d'abord à un récepteur"); return; }
    if (kw::cascade_forcee()) { message("Mesure des bandes en cours"); return; }
    if (!sl) sl = (CanalScan *)plat_malloc_ps(sizeof(CanalScan) * MAX_SCAN_LISTE);
    if (!sl) return;
    bool owrx = cfg::R.proto == cfg::OWRX;
    float a = kw::bande_min_khz(), b = kw::bande_max_khz();
    sl_n = 0;
    for (int i = 0; i < nfav && sl_n < MAX_SCAN_LISTE; i++) {
        if (favs[i].f < a || favs[i].f > b) continue;
        if (favs[i].mode == cfg::WFM && !owrx) continue;
        bool double_ = false;
        for (int k = 0; k < sl_n && !double_; k++) double_ = fabs(sl[k].khz - favs[i].f) < 0.05;
        if (double_) continue;
        CanalScan &c = sl[sl_n++];
        c.khz = favs[i].f;
        c.mode = favs[i].mode;
        char f[32];
        fmt_freq_u(f, sizeof f, favs[i].f);
        snprintf(c.nom, sizeof c.nom, "%s %s", f, cfg::nom_mode(favs[i].mode));
        snprintf(c.type, sizeof c.type, "favori");
    }
    if (sl_n < 2) {
        message(sl_n ? "Un seul favori ici : rien à scanner" : (owrx ? "Aucun favori dans cette bande" : "Aucun favori pour ce récepteur"));
        sl_n = 0;
        return;
    }
    if (sc_sens) scan_arreter();
    sc_sens = 1;
    sc_liste = true;
    sl_fav = true;
    sc_phase = SC_CHERCHE;
    sl_i = -1;
    sc_cpt_bande = 0;
    sc_t = t_ms;
}

// ---- squelch: the loudspeaker is silent when nobody is there; also used for voice-activated recording ----
static bool sq_present = true, sq_muet = false;
static uint32_t sq_t_signal = 0;
static const uint32_t SQ_MAINTIEN_MS = 2000;            // stays open during the pauses between two sentences

static void squelch_tic()
{
    static const float SEUIL[4] = { 12, 8, 12, 18 };    // off (detection for recording), low, medium, high
    static double f_prec = 0;
    static int mode_prec = -1;
    static uint32_t t_chg = 0, n_prec = 0, t_ligne = 0;
    if (cfg::R.freq_khz != f_prec || cfg::R.mode != mode_prec) { f_prec = cfg::R.freq_khz; mode_prec = cfg::R.mode; t_chg = t_ms; }
    if (wf::compteur() != n_prec) { n_prec = wf::compteur(); t_ligne = t_ms; }
    bool connu = false;
    bool s = signal_ici(SEUIL[opt.squelch & 3], &connu);
    if (t_ms - t_ligne > 3000) connu = false;           // frozen waterfall: we no longer know
    if (t_ms - t_chg < 1500) connu = false;             // frequency just changed: the spectrum has not followed
    if (!connu || s) sq_t_signal = t_ms;
    sq_present = t_ms - sq_t_signal < SQ_MAINTIEN_MS;
    bool kiwi_actif = kw::etat() == kw::ACTIF && !fm::actif();
    bool muet = kiwi_actif && opt.squelch && !sq_present;
    if (kiwi_actif && sc_sens && sc_liste && sl_fav && cfg::R.proto != cfg::OWRX && sc_phase != SC_ECOUTE) muet = true;   // favourites scan: silence between two
    sq_muet = muet;
    aud::silence(muet);
    char q[40], f[24];
    fmt_freq_u(f, sizeof f, cfg::R.freq_khz);
    snprintf(q, sizeof q, "%s %s", f, cfg::nom_mode(cfg::R.mode));
    mot::signal_present(kiwi_actif ? sq_present : true, q);
}

// ---- automatic resume: the connection drops while listening -> reconnect, otherwise another nearby KiwiSDR ----
static void reprise_tic()
{
    kw::Etat e = kw::etat();
    if (e == kw::ACTIF) { rp_ecoutait = true; rp_essais = 0; rp_t = 0; return; }
    if (!opt.reprise || !rp_ecoutait) return;
    if (e == kw::ARRET) { rp_ecoutait = false; return; }                // stop requested
    if (e != kw::PERDU && e != kw::OCCUPE && e != kw::REFUS && e != kw::PANNE) { rp_t = 0; return; }   // connecting
    if (!rp_t) { rp_t = t_ms ? t_ms : 1; return; }
    if (t_ms - rp_t < 4000) return;                                     // time to read the message
    rp_t = 0;
    rp_essais++;
    rp_interne = true;
    plat_journal("REPRISE", "apres", kw::message());   // serial monitor: why the board reconnects
    if (e != kw::PERDU || rp_essais > 2) rp_noter_echec(cfg::R.hote);   // set aside for 10 min (resume, Nearby button)
    if (e == kw::PERDU && rp_essais <= 2) {
        message("Reprise : nouvelle connexion…");
        reconnecter();
    } else if (cfg::R.proto == cfg::KIWI && rp_essais <= 5) {
        uint16_t km = 0;
        float la = q_ctx.lat, lo = q_ctx.lon;
        if (la == 0 && lo == 0) { la = cfg::R.lat; lo = cfg::R.lon; }
        const srv::Serveur *r = srv::plus_proche_libre(la, lo, &km, cfg::R.hote, rp_a_echoue);
        if (r) {
            char m[96];
            snprintf(m, sizeof m, "Reprise sur %s", r->nom);
            message(m);
            connecter(r->hote, r->port, r->mdp, r->nom);
        } else { rp_ecoutait = false; message("Reprise impossible : aucun récepteur libre"); }
    } else {
        rp_ecoutait = false;
        message("Reprise impossible : choisis un récepteur");
    }
    rp_interne = false;
}


static void barre_haut()
{
    rect(0, 0, W, 22, PAN);
    rect(0, 22, W, 1, LIGNE);
    kw::Etat e = kw::etat();
    uint16_t c = e == kw::ACTIF ? VERT : ((e == kw::CONNEXION || e == kw::ATTENTE) ? AMBRE : (e == kw::ARRET ? TXT2 : ROUGE));
    if ((e == kw::CONNEXION || e == kw::ATTENTE) && (t_ms / 300) % 2) c = melange(c, PAN, 140);
    disque(9, 11, 3.5f, c);
    int x = W - 6;
    // volume
    char v[8];
    snprintf(v, sizeof v, "%d", cfg::R.volume);
    int lv = texte(x, 5, v, POLICE_11, TXT, 255, DROITE);
    icone_hp(x - lv - 17, 5, TXT, cfg::R.volume == 0);
    zone(x - lv - 20, 0, lv + 26, 22, B_VOLUME);
    x -= lv + 26;
    // wifi
    int w = plat_wifi_etat();
    icone_wifi(x - 8, 3, w == WIFI_OK ? TXT : (w == WIFI_POINT_ACCES ? AMBRE : ROUGE));
    x -= 24;
    // indicators of the KiwiSDR processing
    {
        const char *t[5];
        uint16_t c[5];
        int n = 0;
        bool kiwi = cfg::R.proto == cfg::KIWI;          // OpenWebRX: this processing does not exist
        if (opt.squelch) { t[n] = "SQ"; c[n++] = sq_muet ? AMBRE : VERT; }     // amber: the squelch mutes the sound
        if (kiwi && opt.sam && cfg::R.mode == cfg::AM) { static const char *SY[4] = { "", "SYNC", "SYNC+", "SYNC-" }; t[n] = SY[opt.sam & 3]; c[n++] = CYAN; }
        if ((kiwi && (cfg::R.nr || cfg::R.notch)) || (cfg::R.proto == cfg::OWRX && cfg::R.nr && cfg::R.mode != cfg::WFM)) { t[n] = "NR"; c[n++] = VERT; }
        if (kiwi && cfg::R.nb) { t[n] = "NB"; c[n++] = VERT; }
        if (kiwi && cfg::R.agc) { t[n] = "AGC"; c[n++] = CYAN; }
        for (int i = n - 1; i >= 0; i--) {
            int l = largeur_texte(t[i], POLICE_11) + 8;
            rect_arrondi(x - l, 5, l, 13, 3, melange(PAN, c[i], 60));
            texte(x - l / 2, 5, t[i], POLICE_11, c[i], 255, CENTRE);
            x -= l + 4;
        }
    }
    // audio buffer / recording
    if (mot::enregistre()) {
        rect_arrondi(x - 30, 5, 30, 13, 3, ROUGE);
        texte(x - 15, 5, "REC", POLICE_11, TXT, 255, CENTRE);
        x -= 36;
    }
    // receiver name in the remaining space (scrolls if too long)
    const char *n = cfg::R.hote[0] ? (cfg::R.nom[0] ? cfg::R.nom : cfg::R.hote) : "Aucun récepteur";
    texte_defile(DEF_RECEPTEUR, 17, 4, x - 4 - 17, n, POLICE_13, TXT, PAN);
    zone(0, 0, x, 22, B_SERVEUR);
}

// signal-to-noise ratio: the strongest in the listening filter, compared with the background noise of the screen (5th of the lowest 20 %)
static float sb_db = -1;                         // < 0: unknown
static uint32_t sb_t = 0, sb_n0 = 0;
static void sb_tic()
{
    if (t_ms - sb_t < 250) return;
    sb_t = t_ms;
    if (kw::etat() != kw::ACTIF || wf::compteur() == sb_n0 || kw::cascade_largeur_khz() <= 0 || kw::sans_cascade()) {
        if (kw::etat() != kw::ACTIF || kw::sans_cascade()) sb_db = -1;
        return;
    }
    sb_n0 = wf::compteur();
    const float *sp = wf::spectre();
    int bas, haut;
    cfg::bande_passante_ecran(cfg::R.mode, cfg::R.bp[cfg::R.mode], &bas, &haut);
    int x0 = (int)floorf(x_de_f(cfg::R.freq_khz + bas / 1000.0)), x1 = (int)ceilf(x_de_f(cfg::R.freq_khz + haut / 1000.0));
    if (x1 < x0 + 1) x1 = x0 + 1;
    if (x0 < 0) x0 = 0;
    if (x1 > wf::L - 1) x1 = wf::L - 1;
    if (x0 > x1) return;
    float pic = -999;
    for (int x = x0; x <= x1; x++) if (sp[x] > pic) pic = sp[x];
    // noise: value at the 20th percentile of the points outside the filter (0.5 dB histogram)
    static PS_TAB(uint16_t, hist, [400]);
    memset(hist, 0, sizeof hist);
    int n = 0; float mn = 1e9f;
    for (int x = 0; x < wf::L; x++) if (x < x0 - 2 || x > x1 + 2) { if (sp[x] < mn) mn = sp[x]; }
    for (int x = 0; mn < 1e8f && x < wf::L; x++) if (x < x0 - 2 || x > x1 + 2) { int k = (int)((sp[x] - mn) * 2); if (k > 399) k = 399; if (k < 0) k = 0; hist[k]++; n++; }
    // tight zoom: the signal can fill the screen; keep the lowest noise seen recently on this frequency
    // (it rises by 0.2 dB/s at most, up to the current measurement)
    static float b_suivi = 0;
    static double f_suivi = 0;
    static uint32_t gen_suivi = 0xFFFFFFFF;
    bool meme = gen_suivi == kw::generation() && fabs(cfg::R.freq_khz - f_suivi) <= 50 && b_suivi != 0;
    float bruit;
    if (n >= 20) {
        int cible = n / 5, c = 0, k = 0;
        for (; k < 400; k++) { c += hist[k]; if (c >= cible) break; }
        bruit = mn + k * 0.5f;
        if (!meme || bruit < b_suivi) b_suivi = bruit;
        else if (b_suivi + 0.05f < bruit) b_suivi += 0.05f;
        else b_suivi = bruit;
    } else if (!meme) { sb_db = -1; return; }           // the filter covers the whole screen and no reference: unknown
    gen_suivi = kw::generation();
    f_suivi = cfg::R.freq_khz;
    bruit = b_suivi;
    float v = pic - bruit;
    if (v < 0) v = 0;
    sb_db = sb_db < 0 ? v : sb_db + (v - sb_db) * 0.35f;
}

int signal_bruit() { return sb_db < 0 ? -1 : (int)lroundf(sb_db); }
static int ft8_bande_proche();
int ft8_bande_web() { return ft8_bande_proche(); }

// ============================ info bar of the Radio screen =============================
// Badge of the reception family: HF green, VHF blue, UHF dark cyan, SHF purple, FM orange, WEB pink
// (white text). It only depends on the frequency listened to (or on the FM / Web source).
static const char *famille(double khz, uint16_t *c)
{
    if (khz < 30000) { *c = rgb(34, 150, 70); return "HF"; }
    if (khz < 300000) { *c = rgb(37, 99, 235); return "VHF"; }
    if (khz < 3000000) { *c = rgb(8, 128, 140); return "UHF"; }
    *c = rgb(126, 58, 200); return "SHF";
}
static int cartouche(int x, int y, const char *t, uint16_t c)
{
    int l = largeur_texte(t, POLICE_13) + 12;
    rect_arrondi(x, y, l, 18, 4, c);
    texte(x + l / 2, y + 1, t, POLICE_13, rgb(255, 255, 255), 255, CENTRE);
    return l;
}
static const uint16_t C_FM = rgb(234, 108, 10), C_WEB = rgb(219, 39, 119);

// icons of the two side menus: main (three lines, top left) and controls (three dots, right)
static void icone_menu_g(int x, int y)
{
    bool ap = tc_appui && tc_z.id == B_MENU_G;
    rect_arrondi(x, y, 26, 24, 5, ap ? melange(BTN, TXT, 60) : BTN);
    for (int i = 0; i < 3; i++) rect_arrondi(x + 7, y + 6 + i * 5, 12, 2, 1, TXT);
    zone(x - 3, 0, 33, y + 27, B_MENU_G, Z_APPUI);
}
static void icone_menu_c(int x, int y)
{
    bool ap = tc_appui && tc_z.id == B_MENU_C;
    rect_arrondi(x, y, 26, 24, 5, ap ? melange(BTN, TXT, 60) : BTN);
    for (int i = 0; i < 3; i++) disque(x + 13, y + 6 + i * 6, 1.8f, TXT);
    zone(x - 3, 0, W - x + 3, y + 27, B_MENU_C, Z_APPUI);
}

// compact S-meter (x0 .. x0 + 56): value, bars below
static void smetre_compact(int x0, int y)
{
    zone(x0 - 2, 0, 56, 32, B_SMETRE);
    float r = kw::rssi_dbm();
    bool actif = kw::etat() == kw::ACTIF;
    int sv = (int)((r + 127) / 6);
    if (sv < 0) sv = 0;
    if (sv > 9) sv = 9;
    int plus = r > -73 ? (int)((r + 73) / 10) : 0;
    if (plus > 3) plus = 3;
    char sm[16];
    if (!actif) snprintf(sm, sizeof sm, "S–");
    else if (plus > 0 || r > -73) snprintf(sm, sizeof sm, "S9+%d", (int)(r + 73));
    else snprintf(sm, sizeof sm, "S%d", sv);
    texte(x0 + 52, y, sm, POLICE_16, TXT, 255, DROITE);
    int allumes = actif ? sv + plus : 0;
    for (int i = 0; i < 12; i++) {
        uint16_t c = i < allumes ? (i < 7 ? VERT : (i < 9 ? JAUNE : ROUGE)) : LIGNE;
        rect(x0 + i * 4 + 5, y + 19, 3, 6, c);
    }
}

static void radio_haut()
{
    rect(0, 0, W, Y_SPEC - 1, PAN);
    rect(0, Y_SPEC - 1, W, 1, LIGNE);
    // --- line 1: main menu, family, frequency, mode, favourite | S-meter, controls menu
    icone_menu_g(3, 3);
    uint16_t cc;
    const char *fam = famille(cfg::R.freq_khz, &cc);
    int x = 33 + cartouche(33, 6, fam, cc) + 4;
    char s[24];
    const char *unite = fmt_freq_aff(s, sizeof s, cfg::R.freq_khz);
    kw::Etat ek = kw::etat();
    uint16_t cf = AMBRE;
    if ((ek == kw::CONNEXION || ek == kw::ATTENTE) && (t_ms / 300) % 2) cf = melange(AMBRE, PAN, 150);
    const int XS = W - 30 - 56;                         // S-meter
    // large frequency (29-point digits; the 30 font only has capitals). Room: frequency, unit, mode.
    // Too long: first without the unit (the badge colour already says HF or VHF), then in 22 points.
    int l40 = largeur_texte(s, POLICE_40), lun = largeur_texte(unite, POLICE_13) + 3;
    bool unite_vue = x + l40 + lun + 6 + 44 <= XS;
    const PoliceAA &pf = (unite_vue || x + l40 + 6 + 44 <= XS) ? POLICE_40 : POLICE_22;
    if (&pf == &POLICE_22) unite_vue = true;
    // the comma of the 40 font goes down onto the 2nd line of the header (it hid the receiver name):
    // digits cut at line 34 and comma drawn separately, shorter
    int l;
    if (&pf == &POLICE_40 && strchr(s, ',')) {
        char ent[24];
        const char *v = strchr(s, ',');
        snprintf(ent, sizeof ent, "%.*s", (int)(v - s), s);
        decoupe(0, 0, W, 34);
        int l1 = texte(x, -5, ent, pf, cf);
        disque(x + l1 + 4.5f, 28.5f, 2.8f, cf);
        trait(x + l1 + 6.5f, 29, x + l1 + 3.5f, 33.5f, 2.2f, cf);
        int l2 = texte(x + l1 + 10, -5, v + 1, pf, cf);
        sans_decoupe();
        l = l1 + 10 + l2;
    } else l = texte(x, &pf == &POLICE_40 ? -5 : 5, s, pf, cf);
    int lu = unite_vue ? texte(x + l + 3, 15, unite, POLICE_13, TXT2) + 3 : 0;
    // touch = keypad; slide = fine tuning (1 step every 10 points); long press = favourite
    zone(x - 4, 0, l + lu + 8, 32, B_FREQ, Z_LONG | Z_GLISSE);
    int xm = x + l + lu + 6;
    bool ap = tc_appui && tc_z.id == B_MODE;
    rect_arrondi(xm, 6, 42, 18, 4, ap ? melange(PUCE, TXT, 60) : PUCE);
    texte(xm + 21, 7, nom_mode_aff(), POLICE_13, PUCE_T, 255, CENTRE);
    zone(xm - 2, 0, 46, 32, B_MODE, Z_APPUI);
    if (xm + 46 + 20 <= XS) {                            // favourites star if there is room left (otherwise: controls menu)
        bool deja = fav_existe();
        etoile(xm + 58, 15, 8, AMBRE, deja);
        zone(xm + 46, 0, 24, 32, B_FAV, Z_APPUI);
    }
    smetre_compact(XS, 2);
    icone_menu_c(W - 29, 3);

    // --- line 2 (POLICE_11): status + receiver | band, filter, step, S/N, dBm | indicators, Wi-Fi, volume
    const int y2 = 34;
    kw::Etat e = kw::etat();
    uint16_t c = e == kw::ACTIF ? VERT : ((e == kw::CONNEXION || e == kw::ATTENTE) ? AMBRE : (e == kw::ARRET ? TXT2 : ROUGE));
    if ((e == kw::CONNEXION || e == kw::ATTENTE) && (t_ms / 300) % 2) c = melange(c, PAN, 140);
    disque(8, y2 + 7, 3.5f, c);
    int xd = W - 4;
    char v[8];
    snprintf(v, sizeof v, "%d", cfg::R.volume);
    int lv = texte(xd, y2, v, POLICE_11, TXT, 255, DROITE);
    icone_hp(xd - lv - 17, y2 + 1, TXT, cfg::R.volume == 0);
    zone(xd - lv - 20, 33, lv + 24, 16, B_VOLUME);
    xd -= lv + 24;
    int w = plat_wifi_etat();
    icone_wifi(xd - 8, y2 - 1, w == WIFI_OK ? TXT : (w == WIFI_POINT_ACCES ? AMBRE : ROUGE));
    xd -= 22;
    {   // processing indicators
        const char *t[9];
        uint16_t ct[9];
        int n = 0;
        bool kiwi = cfg::R.proto == cfg::KIWI;
        if (mot::enregistre()) { t[n] = "REC"; ct[n++] = ROUGE; }
        if (kiwi && orx.reception == RX_IQ) { t[n] = "IQ"; ct[n++] = kw::iq_expert_actif() ? VERT : AMBRE; }
        else if (kiwi && orx.reception == RX_SMART && cfg::R.mode == cfg::AM) { t[n] = "SMART"; ct[n++] = CYAN; }
        if (orx.dsp && cfg::R.mode != cfg::WFM) { t[n] = "DSP"; ct[n++] = VERT; }
        if (opt.squelch) { t[n] = "SQ"; ct[n++] = sq_muet ? AMBRE : VERT; }
        if (kiwi && opt.sam && cfg::R.mode == cfg::AM) { static const char *SY[4] = { "", "SYNC", "SYNC+", "SYNC-" }; t[n] = SY[opt.sam & 3]; ct[n++] = CYAN; }
        if ((kiwi && (cfg::R.nr || cfg::R.notch)) || (cfg::R.proto == cfg::OWRX && cfg::R.nr && cfg::R.mode != cfg::WFM)) { t[n] = "NR"; ct[n++] = VERT; }
        if (kiwi && cfg::R.nb) { t[n] = "NB"; ct[n++] = VERT; }
        if (kiwi && cfg::R.agc) { t[n] = "AGC"; ct[n++] = CYAN; }
        for (int i = n - 1; i >= 0; i--) {
            int lt = largeur_texte(t[i], POLICE_11) + 8;
            rect_arrondi(xd - lt, y2 + 1, lt, 13, 3, melange(PAN, ct[i], 60));
            texte(xd - lt / 2, y2 + 1, t[i], POLICE_11, ct[i], 255, CENTRE);
            xd -= lt + 4;
        }
    }
    // on the left: receiver name (at most 150 points, scrolls if longer)
    const char *nr = cfg::R.hote[0] ? (cfg::R.nom[0] ? cfg::R.nom : cfg::R.hote) : "Aucun récepteur";
    int ln = largeur_texte(nr, POLICE_11);
    int maxn = xd - 16 - 130;                           // leaves at least 130 points for the info
    if (maxn > 150) maxn = 150;
    if (maxn < 60) maxn = 60;
    if (ln > maxn) ln = maxn;
    texte_defile(DEF_RECEPTEUR, 16, y2, ln, nr, POLICE_11, TXT, PAN);
    zone(0, 33, 16 + ln + 4, 16, B_SERVEUR);
    // info: band · BW · step · S/N · dBm (what fits)
    int xi = 16 + ln + 10;
    char b[16], p[16], t[96];
    fmt_hz(b, sizeof b, cfg::R.bp[cfg::R.mode]);
    fmt_hz(p, sizeof p, cfg::PAS_HZ[cfg::R.pas]);
    if (cfg::decal[cfg::R.mode]) snprintf(t, sizeof t, "BP %s %s%d", b, cfg::decal[cfg::R.mode] > 0 ? "+" : "−", abs(cfg::decal[cfg::R.mode]));
    else snprintf(t, sizeof t, "%s · BP %s", nom_bande(cfg::R.freq_khz), b);
    int lb = texte(xi, y2, tronquer(t, POLICE_11, xd - xi - 6), POLICE_11, bp_popup_jusqua || cfg::decal[cfg::R.mode] ? AMBRE : TXT2);
    zone(xi - 3, 33, lb + 6, 16, B_BP);                // touch: bandwidth slider
    xi += lb + 8;
    snprintf(t, sizeof t, "Pas %s", p);
    int lp = largeur_texte(t, POLICE_11);
    if (xi + lp < xd - 6) {
        texte(xi, y2, t, POLICE_11, TXT2);
        zone(xi - 3, 33, lp + 6, 16, B_PAS, Z_APPUI);
        xi += lp + 8;
    }
    if (kw::etat() == kw::ACTIF) {
        float r = kw::rssi_dbm();
        snprintf(t, sizeof t, "%d dBm", (int)lroundf(r));
        int ld = largeur_texte(t, POLICE_11);
        if (sb_db >= 0) {
            char sb[16];
            snprintf(sb, sizeof sb, "S/B %d dB", (int)lroundf(sb_db));
            int ls = largeur_texte(sb, POLICE_11);
            if (xi + ls < xd - 6) { texte(xi, y2, sb, POLICE_11, sb_db >= 20 ? VERT : (sb_db >= 8 ? JAUNE : AMBRE)); xi += ls + 8; }
        }
        if (xi + ld < xd - 6) texte(xi, y2, t, POLICE_11, kw::surcharge_adc() ? ROUGE : TXT2);
    }
}

static void ligne_frequence()
{
    const int XM_MAX = W - 114;                       // the mode chip does not go under the S-meter
    char s[24];
    const char *unite = fmt_freq_aff(s, sizeof s, cfg::R.freq_khz);
    // while the connection is requested, the frequency blinks; it gets its colour back once connected
    kw::Etat ek = kw::etat();
    uint16_t cf = AMBRE;
    if ((ek == kw::CONNEXION || ek == kw::ATTENTE) && (t_ms / 300) % 2) cf = melange(AMBRE, FOND, 150);
    int l = texte(6, 11, s, POLICE_40, cf);
    texte(6 + l + 3, 34, unite, POLICE_13, TXT2);
    // touch = keypad; slide = fine tuning (1 step every 10 pixels); long press = favourite
    zone(0, 23, 6 + l + 28, 30, B_FREQ, Z_LONG | Z_GLISSE);

    // step button + band and filter
    char p[16], b[16], t[48];
    fmt_hz(p, sizeof p, cfg::PAS_HZ[cfg::R.pas]);
    snprintf(t, sizeof t, "Pas %s", p);
    bouton(5, 52, 86, 17, t, B_PAS, 0, POLICE_11, Z_APPUI);
    fmt_hz(b, sizeof b, cfg::R.bp[cfg::R.mode]);
    if (cfg::decal[cfg::R.mode]) snprintf(t, sizeof t, "BP %s %s%d", b, cfg::decal[cfg::R.mode] > 0 ? "+" : "−", abs(cfg::decal[cfg::R.mode]));   // shifted filter
    else snprintf(t, sizeof t, "%s · BP %s", nom_bande(cfg::R.freq_khz), b);
    int xm0 = 6 + l + 36;
    texte(97, 54, tronquer(t, POLICE_11, (xm0 > XM_MAX ? XM_MAX : xm0) - 101), POLICE_11, bp_popup_jusqua || cfg::decal[cfg::R.mode] ? AMBRE : TXT2);
    zone(93, 50, (xm0 > XM_MAX ? XM_MAX : xm0) - 93, 20, B_BP);   // touch: bandwidth slider

    // mode chip + favourites star
    int xm = 6 + l + 36;
    if (xm > XM_MAX) xm = XM_MAX;
    bool ap = tc_appui && tc_z.id == B_MODE;
    rect_arrondi(xm, 25, 42, 18, 4, ap ? melange(PUCE, TXT, 60) : PUCE);
    texte(xm + 21, 26, nom_mode_aff(), POLICE_13, PUCE_T, 255, CENTRE);
    zone(xm - 2, 23, 46, 22, B_MODE, Z_APPUI);
    bool deja = fav_existe();
    bouton(xm, 46, 42, 22, "", B_FAV, 0, POLICE_11, Z_APPUI);
    etoile(xm + 21, 57, 8, AMBRE, deja);

    // S-meter (touch it: graph of the signal over 2 minutes)
    zone(W - 70, 20, 70, 30, B_SMETRE);
    float r = kw::rssi_dbm();
    bool actif = kw::etat() == kw::ACTIF;
    int sv = (int)((r + 127) / 6);
    if (sv < 0) sv = 0;
    if (sv > 9) sv = 9;
    int plus = r > -73 ? (int)((r + 73) / 10) : 0;
    if (plus > 3) plus = 3;
    char sm[16];
    if (!actif) snprintf(sm, sizeof sm, "S–");
    else if (plus > 0 || r > -73) snprintf(sm, sizeof sm, "S9+%d", (int)(r + 73));
    else snprintf(sm, sizeof sm, "S%d", sv);
    texte(W - 6, 23, sm, POLICE_16, TXT, 255, DROITE);
    int allumes = actif ? sv + plus : 0;
    for (int i = 0; i < 12; i++) {
        uint16_t c = i < allumes ? (i < 7 ? VERT : (i < 9 ? JAUNE : ROUGE)) : LIGNE;
        rect(W - 66 + i * 5, 44, 4, 10, c);
    }
    if (actif) {
        char d[16], sb[16];
        snprintf(d, sizeof d, "%d dBm", (int)lroundf(r));
        snprintf(sb, sizeof sb, "S/B %d dB", (int)lroundf(sb_db));
        int ld = largeur_texte(d, POLICE_11), ls = largeur_texte(sb, POLICE_11);
        uint16_t csb = sb_db >= 20 ? VERT : (sb_db >= 8 ? JAUNE : AMBRE);
        if (sb_db < 0) texte(W - 6, 57, d, POLICE_11, kw::surcharge_adc() ? ROUGE : TXT2, 255, DROITE);
        else if (W - 6 - ld - 6 - ls >= xm + 46) {        // room for both
            texte(W - 6, 57, d, POLICE_11, kw::surcharge_adc() ? ROUGE : TXT2, 255, DROITE);
            texte(W - 6 - ld - 6, 57, sb, POLICE_11, csb, 255, DROITE);
        } else if ((t_ms / 2500) % 2) texte(W - 6, 57, sb, POLICE_11, csb, 255, DROITE);   // otherwise both in turn
        else texte(W - 6, 57, d, POLICE_11, kw::surcharge_adc() ? ROUGE : TXT2, 255, DROITE);
    }
}

static void graduation()
{
    float sp = kw::cascade_largeur_khz();
    static const float PAS[] = { 0.1f, 0.2f, 0.5f, 1, 2, 5, 10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000 };
    float pas = PAS[0];
    for (float p : PAS) { pas = p; if (sp / p <= 4.5f) break; }
    double f0 = f_de_xl(0), f1 = f_de_xl((float)W);
    double f = ceil(f0 / pas) * pas;
    for (; f < f1; f += pas) {
        float x = xl_de_f(f);
        rect((int)x, Y_SPEC + H_SPEC - 4, 1, 4, TXT2);
        char s[24];
        if (f >= 30000) {                               // in MHz above 30 MHz
            int dec = pas >= 1000 ? 0 : (pas >= 100 ? 1 : (pas >= 10 ? 2 : 3));
            snprintf(s, sizeof s, "%.*f", dec, f / 1000.0);
            for (char *q = s; *q; q++) if (*q == '.') *q = ',';
        } else {
            fmt_freq(s, sizeof s, f, pas < 1 ? 1 : 0);
        }
        texte((int)x, Y_SPEC + H_SPEC - 17, s, POLICE_11, rgb(195, 208, 226), 220, CENTRE);
    }
}

// frequency scale in the central bar: 1-2-5 step chosen for ~7 values, minor ticks,
// decimals according to the step (7 074,25 at high zoom)
static void graduation_barre(int yb)
{
    float sp = kw::cascade_largeur_khz();
    if (sp <= 0) return;
    static const float PAS[] = { 0.01f, 0.02f, 0.05f, 0.1f, 0.2f, 0.5f, 1, 2, 5, 10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000 };
    float pas = PAS[0];
    for (float p : PAS) { pas = p; if (sp / p <= 7.5f) break; }
    int dec = pas < 0.1f ? 2 : (pas < 1 ? 1 : 0);
    double f0 = f_de_xl(0), f1 = f_de_xl((float)W);
    double sous = pas / 5;
    for (double f = ceil(f0 / sous) * sous; f < f1; f += sous) {
        int x = (int)lroundf(xl_de_f(f) * S);
        rect_p(x, yb * S + 1, 1, 4, TXT2, 140);
    }
    for (double f = ceil(f0 / pas) * pas; f < f1; f += pas) {
        float x = xl_de_f(f);
        rect_p((int)lroundf(x * S), yb * S + 1, 1, 8, TXT, 200);
        char s[24];
        if (f >= 30000) {
            int d = pas >= 1000 ? 0 : (pas >= 100 ? 1 : (pas >= 10 ? 2 : 3));
            snprintf(s, sizeof s, "%.*f", d, f / 1000.0);
            for (char *q = s; *q; q++) if (*q == '.') *q = ',';
        } else fmt_freq(s, sizeof s, f, dec);
        int l = largeur_texte(s, POLICE_11);
        if (x - l / 2 < 22 || x + l / 2 > W - 2) continue;      // not on the handle nor off the screen
        texte((int)x, yb + 1, s, POLICE_11, rgb(205, 216, 232), 255, CENTRE);
    }
}

// station names sent by the KiwiSDR, on two rows at the top of the waterfall
static kw::Marqueur *mk = nullptr;              // [MAX_MARQUEURS] in PSRAM
static int nmk = 0;
static uint32_t v_mk = 0xFFFFFFFF;

static void etiquettes()
{
    if (!cfg::R.etiquettes || kw::etat() != kw::ACTIF) return;
    if (kw::version_marqueurs() != v_mk) {
        v_mk = kw::version_marqueurs();
        nmk = mk ? kw::marqueurs(mk, kw::MAX_MARQUEURS) : 0;
        // sort by frequency (few elements)
        for (int i = 1; i < nmk; i++)
            for (int j = i; j > 0 && mk[j].khz < mk[j - 1].khz; j--) { kw::Marqueur t = mk[j]; mk[j] = mk[j - 1]; mk[j - 1] = t; }
    }
    // taller waterfall: three rows, longer names (100 points), the station listened to first and
    // highlighted (amber frame), the others from left to right where there is room left; thin marker down to the name.
    int fin[3] = { -100, -100, -100 };
    int iec = -1; float dmin = 1e9f;
    for (int i = 0; i < nmk; i++) { float d = fabsf((float)(mk[i].khz - cfg::R.freq_khz)); if (d < dmin) { dmin = d; iec = i; } }
    if (iec >= 0 && dmin > 0.6f * (cfg::R.bp[cfg::R.mode] / 1000.0f) + 0.05f) iec = -1;   // not in the filter
    // place reserved for the station listened to (row 0)
    int ec_x0 = -1, ec_l = 0;
    if (iec >= 0) {
        int x = (int)xl_de_f(mk[iec].khz);
        const char *t = tronquer(mk[iec].nom, POLICE_11, 140);
        ec_l = largeur_texte(t, POLICE_11) + 8;
        ec_x0 = x - ec_l / 2;
        if (ec_x0 < 0) ec_x0 = 0;
        if (ec_x0 + ec_l > W - L_BORD) ec_x0 = W - L_BORD - ec_l;
    }
    for (int pass = 0; pass < 2; pass++)
    for (int i = 0; i < nmk; i++) {
        bool ec = i == iec;
        if ((pass == 0) != ec) continue;
        int x = (int)xl_de_f(mk[i].khz);
        if (x < 0 || x >= W) continue;
        const char *t = tronquer(mk[i].nom, POLICE_11, ec ? 140 : 100);
        int l = largeur_texte(t, POLICE_11) + (ec ? 8 : 6);
        int x0 = ec ? ec_x0 : x - l / 2;
        if (x0 < 0) x0 = 0;
        if (x0 + l > W - L_BORD) x0 = W - L_BORD - l;
        int r = -1;
        if (ec) r = 0;
        else {
            bool gene0 = ec_x0 >= 0 && x0 < ec_x0 + ec_l + 2 && x0 + l > ec_x0 - 2;   // overlaps the station listened to
            for (int k = 0; k < 3 && r < 0; k++) if (x0 > fin[k] + 2 && !(k == 0 && gene0)) r = k;
        }
        if (r < 0) continue;                                // no room: do not clutter
        if (!ec && x0 + l > fin[r]) fin[r] = x0 + l;      // the place of the station listened to is kept apart (gene0)
        int y = Y_WF + 1 + r * 15;
        rect(x, Y_WF, 1, y - Y_WF + 1, ec ? AMBRE : rgb(255, 255, 255), ec ? 230 : 140);
        rect_arrondi(x0, y, l, 13, 3, rgb(12, 20, 40), ec ? 235 : 200);
        if (ec) contour_arrondi(x0, y, l, 13, 3, 1, AMBRE, 230);
        texte(x0 + (ec ? 4 : 3), y, t, POLICE_11, ec ? AMBRE : rgb(255, 230, 160));
        zone(x0, y - 1, l, 15, B_ETIQ + i, Z_APPUI);
    }
}

static void dessin_journal(kw::Etat e);

// lock on the peak: the strongest point of the spectrum within +-12 points of the finger, if it exceeds the noise by 6 dB
static bool caler_pic(int xl)
{
    if (kw::etat() != kw::ACTIF || kw::cascade_largeur_khz() <= 0) return false;
    const float *sp = wf::spectre();
    int c = xl * wf::L / W, r = 12 * wf::L / W;
    int a = c - r < 0 ? 0 : c - r, b = c + r >= wf::L ? wf::L - 1 : c + r;
    int im = -1; float m = -999;
    for (int i = a; i <= b; i++) if (sp[i] > m) { m = sp[i]; im = i; }
    if (im < 0 || m < wf::plancher_db() + 6) return false;
    // top refined by a parabola (finer than one screen point); to the Hz at high zoom, 10 Hz otherwise
    float d = 0;
    if (im > 0 && im < wf::L - 1) {
        float y0 = sp[im - 1], y1 = sp[im], y2 = sp[im + 1], den = y0 - 2 * y1 + y2;
        if (den < 0) d = 0.5f * (y0 - y2) / den;
        if (d > 0.5f) d = 0.5f;
        if (d < -0.5f) d = -0.5f;
    }
    double f = f_de_x((float)im + d + 0.5f);
    accorder(cfg::R.zoom >= 10 ? floor(f * 1000 + 0.5) / 1000 : arrondi_pas(f, 10));
    return true;
}

// ============================ spectrum, magnifiers, fine tuning ==============================
// Spectrum views ("View" button of the bottom bar, remembered):
//  0 filled curve (smoothed, gradient by level)       1 thin line (the background stays visible)
//  2 bars + peaks (raw spectrum)                      3 average (filled) + recent maximum (amber trace)
//  4 "phosphor" persistence                           5 audio magnifier (fine analysis of the sound, ~1.5 Hz per point)
// Automatic vertical scale (noise at the bottom, strong signals at the top), shiftable by finger on the left edge.
static const int NB_VUES = 6;
static const char *const VUE_NOMS[NB_VUES] = { "Courbe", "Ligne", "Barres", "Moy+max", "Phosphore", "Loupe" };
struct OptVue { uint8_t version, vue, contraste, rien; };
static OptVue ovue = { 1, 0, 1, 0 };
static const uint8_t CONTRASTE_DB[3] = { 70, 50, 35 };      // soft, normal, strong
static const char *const CONTRASTE_NOMS[3] = { "doux", "normal", "fort" };
static void ovue_sauver() { plat_nvs_ecrire("vue8", &ovue, sizeof ovue); }
static void ovue_charger()
{
    OptVue o;
    if (plat_nvs_lire("vue8", &o, sizeof o) && o.version == 1) ovue = o;
    if (ovue.vue >= NB_VUES) ovue.vue = 0;
    if (ovue.contraste > 2) ovue.contraste = 1;
    wf::contraste(CONTRASTE_DB[ovue.contraste]);
}
static float ech_bas = -130, ech_haut = -70, ech_decal = 0;   // spectrum scale (dB)
static const int L_ECH = 22;                                  // left strip: slide = shift the scale

// smoothed spectrum and tracking values (PSRAM)
static PS_TAB(float, sp_moy, [wf::L]);      // time averaging ("Average" setting)
static PS_TAB(float, sp_lisse, [wf::L]);    // + frequency smoothing (3 points): curve and line
static PS_TAB(float, sp_lent, [wf::L]);     // slow average (view 3)
static PS_TAB(float, sp_cr, [wf::L]);       // peaks / recent maximum
static PS_TAB(uint8_t, phos, [100 * 2 * wf::L]);   // persistence: maximum spectrum height (100 logical points)
static PS_TAB(int16_t, sp_y, [wf::L]);      // y of the curve (physical pixels), per column

static void spectre_suivre(bool *neuf_out)
{
    const float *brut = wf::spectre();
    static uint32_t n_vu = 0, gen_vue = 0xFFFFFFFF;
    static float cf_vu = 0, span_vu = 0;
    uint32_t nl = wf::compteur();
    bool neuf = nl != n_vu;
    if (gen_vue != kw::generation() || cf_vu != kw::cascade_centre_khz() || span_vu != kw::cascade_largeur_khz()) {
        memcpy(sp_moy, brut, sizeof sp_moy);           // other receiver, tuning or zoom: start again from the raw data
        memcpy(sp_cr, brut, sizeof sp_cr);
        memcpy(sp_lent, brut, sizeof sp_lent);
        memset(phos, 0, sizeof phos);
        gen_vue = kw::generation(); cf_vu = kw::cascade_centre_khz(); span_vu = kw::cascade_largeur_khz();
        neuf = true;
    }
    if (neuf) {
        n_vu = nl;
        float k = ospec.moy ? 1.0f / (float)(1 << ospec.moy) : 1.0f;
        for (int x = 0; x < wf::L; x++) {
            sp_moy[x] += (brut[x] - sp_moy[x]) * k;
            sp_lent[x] += (brut[x] - sp_lent[x]) * 0.12f;
            float d = sp_cr[x] - 0.4f;
            sp_cr[x] = brut[x] > d ? brut[x] : d;
        }
        for (int x = 0; x < wf::L; x++) {
            float a = sp_moy[x > 0 ? x - 1 : 0], b = sp_moy[x], c = sp_moy[x < wf::L - 1 ? x + 1 : x];
            sp_lisse[x] = 0.25f * a + 0.5f * b + 0.25f * c;
        }
        // automatic scale: the bottom follows the noise, the top follows the strongest signal (rises fast, falls slowly)
        float bruit = wf::plancher_db(), mx = -200;
        for (int x = 0; x < wf::L; x++) if (sp_lisse[x] > mx) mx = sp_lisse[x];
        float vb = bruit - 8, vh = mx + 6;
        if (vh < bruit + 30) vh = bruit + 30;
        if (ech_bas < -129) { ech_bas = vb; ech_haut = vh; }
        ech_bas += (vb - ech_bas) * 0.15f;
        ech_haut += (vh - ech_haut) * (vh > ech_haut ? 0.35f : 0.04f);
    }
    if (neuf_out) *neuf_out = neuf;
}

// the curve of a dB array -> physical y values
static inline int sp_ord(float v, float bas, float plage, int YT, int HP)
{
    int h = (int)((v - bas) * HP / plage);
    if (h < 1) h = 1;
    if (h > HP) h = HP;
    return YT + HP - h;
}

// continuous trace: each column joins its value to the previous one (no more "dust" of dots)
static void sp_trace(const int16_t *yy, uint16_t c, int epaisseur)
{
    uint16_t *fb = gfx::fb;
    for (int x = 0; x < wf::L && x < PL; x++) {
        int y0 = yy[x], y1 = x ? yy[x - 1] : yy[x];
        int a = y0 < y1 ? y0 : y1, b = (y0 < y1 ? y1 : y0) + epaisseur - 1;
        if (b > PH - 1) b = PH - 1;
        for (int y = a; y <= b; y++) fb[y * PL + x] = c;
    }
}

static void spectre_dessin()
{
    bool neuf = false;
    spectre_suivre(&neuf);
    const int YT = Y_SPEC * S, HP = H_SPEC * S;
    const uint16_t FOND_SP = rgb(10, 17, 32);
    rect(0, Y_SPEC, W, H_SPEC, FOND_SP);
    float bas = ech_bas + ech_decal, plage = ech_haut - ech_bas;
    if (plage < 30) plage = 30;
    // grid: a line every 10 dB, value on the left
    {
        float pg = HP * 10 / plage < 26 ? 20 : 10;     // 20 dB step if the spectrum is low
        float g0 = ceilf(bas / pg) * pg;
        for (float g = g0; g < bas + plage; g += pg) {
            int y = sp_ord(g, bas, plage, YT, HP);
            if (y < YT + 6 || y > YT + HP - 4) continue;
            rect_p(0, y, PL, 1, LIGNE, 110);
            if (HP >= 70 && y / S + 12 < Y_SPEC + H_SPEC) { char t[8]; snprintf(t, sizeof t, "%d", (int)g); texte(3, y / S, t, POLICE_11, TXT2, 170); }
        }
    }
    uint16_t *fb = gfx::fb;
    const int vue = ovue.vue;
    if (vue == 0 || vue == 3) {
        // filled curve: colour by height (gradient from night blue to light cyan)
        const float *v = vue == 0 ? sp_lisse : sp_lent;
        static PS_TAB(uint16_t, grad, [240]);
        for (int r = 0; r < HP && r < 240; r++) {
            float t = 1.0f - (float)r / HP;                // 1 at the top
            grad[r] = melange(rgb(16, 40, 80), vue == 0 ? CYAN : melange(CYAN, PAN, 80), (uint8_t)(40 + 200 * t));
        }
        for (int x = 0; x < wf::L && x < PL; x++) sp_y[x] = (int16_t)sp_ord(v[x], bas, plage, YT, HP);
        for (int x = 0; x < wf::L && x < PL; x++)
            for (int y = sp_y[x]; y < YT + HP; y++) fb[y * PL + x] = grad[y - YT];
        sp_trace(sp_y, vue == 0 ? melange(CYAN, TXT, 140) : melange(CYAN, TXT, 60), 2);
        if (vue == 3) {                                   // recent maximum
            for (int x = 0; x < wf::L && x < PL; x++) sp_y[x] = (int16_t)sp_ord(sp_cr[x], bas, plage, YT, HP);
            sp_trace(sp_y, AMBRE, 1);
        }
    } else if (vue == 1) {
        for (int x = 0; x < wf::L && x < PL; x++) sp_y[x] = (int16_t)sp_ord(sp_lisse[x], bas, plage, YT, HP);
        sp_trace(sp_y, melange(CYAN, TXT, 90), 2);
    } else if (vue == 2) {
        const float *brut = wf::spectre();
        const uint16_t c_sp = melange(FOND_SP, CYAN, 150), c_haut = melange(CYAN, TXT, 200), c_cr = rgb(250, 204, 21);
        for (int x = 0; x < wf::L && x < PL; x++) {
            int y = sp_ord(brut[x], bas, plage, YT, HP);
            for (int k = y; k < YT + HP; k++) fb[k * PL + x] = c_sp;
            fb[y * PL + x] = c_haut;
            int yc = sp_ord(sp_cr[x], bas, plage, YT, HP);
            if (yc < y - 1) { fb[yc * PL + x] = c_cr; fb[(yc + 1) * PL + x] = c_cr; }
        }
    } else if (vue == 4) {
        // persistence: each line received leaves a fading trace; stable signals stay bright
        const int HM = 200;
        const float *brut = wf::spectre();
        if (neuf) {
            for (int i = 0; i < HM * wf::L; i++) phos[i] = (uint8_t)((phos[i] * 218) >> 8);
            for (int x = 0; x < wf::L; x++) {
                int y = sp_ord(brut[x], bas, plage, 0, HP);
                int yp = x ? sp_ord(brut[x - 1], bas, plage, 0, HP) : y;
                int a = y < yp ? y : yp, b = y < yp ? yp : y;
                for (int k = a; k <= b && k < HM; k++) { int v = phos[k * wf::L + x] + 70; phos[k * wf::L + x] = (uint8_t)(v > 255 ? 255 : v); }
            }
        }
        static PS_TAB(uint16_t, lut, [256]);
        static bool lut_ok = false;
        if (!lut_ok) {
            for (int i = 0; i < 256; i++) lut[i] = i < 128 ? melange(FOND_SP, CYAN, (uint8_t)(i * 2)) : melange(CYAN, rgb(255, 255, 255), (uint8_t)((i - 128) * 2));
            lut_ok = true;
        }
        for (int y = 0; y < HP && y < HM; y++) {
            const uint8_t *src = &phos[y * wf::L];
            uint16_t *d = &fb[(YT + y) * PL];
            for (int x = 0; x < wf::L && x < PL; x++) if (src[x]) d[x] = lut[src[x]];
        }
    }
    if (vue != 5 && ospec.crete && vue != 2 && vue != 3) {   // optional peaks on the other views
        const uint16_t c_cr = rgb(250, 204, 21);
        for (int x = 0; x < wf::L && x < PL; x++) {
            int yc = sp_ord(sp_cr[x], bas, plage, YT, HP);
            fb[yc * PL + x] = c_cr;
        }
    }
}

// ---- audio magnifier: fine analysis of the demodulated sound (8192 points, ~1.5 Hz), around the tuning frequency ----
static const int LA_N = 8192;
static PS_TAB(float, la_buf, [LA_N]);       // last samples
static PS_TAB(float, la_re, [LA_N]);
static PS_TAB(float, la_im, [LA_N]);
static PS_TAB(float, la_db, [LA_N / 2]);    // sound spectrum (dB), smoothed
static uint32_t la_cur = 0;
static int la_neufs = 0;
static bool la_pret = false;

static void la_fft(float *re, float *im, int n)
{
    for (int i = 1, j = 0; i < n; i++) {
        int b = n >> 1;
        for (; j & b; b >>= 1) j ^= b;
        j ^= b;
        if (i < j) { float t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (int len = 2; len <= n; len <<= 1) {
        float a = -2 * 3.14159265f / len;
        float wr = cosf(a), wi = sinf(a);
        for (int i = 0; i < n; i += len) {
            float cr = 1, ci = 0;
            for (int k = 0; k < len / 2; k++) {
                int u = i + k, v = i + k + len / 2;
                float tr = re[v] * cr - im[v] * ci, ti = re[v] * ci + im[v] * cr;
                re[v] = re[u] - tr; im[v] = im[u] - ti;
                re[u] += tr; im[u] += ti;
                float t = cr * wr - ci * wi;
                ci = cr * wi + ci * wr;
                cr = t;
            }
        }
    }
}

static void loupe_audio_tic()
{
    if (ovue.vue != 5 || ecran != E_RADIO) { la_cur = aud::curseur_brut(); la_neufs = 0; return; }
    static PS_TAB(int16_t, tmp, [1024]);
    int n;
    while ((n = aud::lire_brut(la_cur, tmp, 1024)) > 0) {
        memmove(la_buf, la_buf + n, (LA_N - n) * sizeof(float));
        for (int i = 0; i < n; i++) la_buf[LA_N - n + i] = tmp[i];
        la_neufs += n;
    }
    if (la_neufs < 2048) return;                        // one analysis every 2048 samples (~0.17 s)
    la_neufs = 0;
    for (int i = 0; i < LA_N; i++) {
        float w = 0.5f - 0.5f * cosf(2 * 3.14159265f * i / (LA_N - 1));   // Hann window
        la_re[i] = la_buf[i] * w;
        la_im[i] = 0;
    }
    la_fft(la_re, la_im, LA_N);
    for (int i = 0; i < LA_N / 2; i++) {
        float p = la_re[i] * la_re[i] + la_im[i] * la_im[i];
        float d = 10 * log10f(p + 1e-3f) - 120;
        la_db[i] = la_pret ? la_db[i] * 0.5f + d * 0.5f : d;
    }
    la_pret = true;
}

// RF offset (Hz, relative to the displayed frequency) -> frequency of the sound heard
static float la_audio_hz(float rf)
{
    switch (cfg::R.mode) {
    case cfg::USB: return rf;
    case cfg::LSB: return -rf;
    case cfg::CW: return rf + cfg::NOTE_CW;
    default: return fabsf(rf);
    }
}
static float la_rf0 = 0, la_rf1 = 0;                // width shown (Hz around the tuning)

static void loupe_audio_dessin()
{
    const int YT = Y_SPEC * S, HP = H_SPEC * S;
    rect(0, Y_SPEC, W, H_SPEC, rgb(8, 20, 24));
    int bas_hz, haut_hz;
    cfg::bande_passante_ecran(cfg::R.mode, cfg::R.bp[cfg::R.mode], &bas_hz, &haut_hz);
    float m = (haut_hz - bas_hz) * 0.15f;
    la_rf0 = bas_hz - m; la_rf1 = haut_hz + m;
    if (cfg::R.mode == cfg::AM || cfg::R.mode == cfg::FM) { la_rf0 = 0; la_rf1 = haut_hz * 1.1f; }   // demodulated sound: 0..BW/2
    float fs = aud::debit() > 1000 ? aud::debit() : 12000, hzb = fs / LA_N;
    if (!la_pret) {
        texte(CX, Y_SPEC + H_SPEC / 2 - 8, "Loupe audio : analyse du son en cours…", POLICE_13, TXT2, 255, CENTRE);
        return;
    }
    // scale: sound noise at the bottom, strongest at the top
    float mn = 999, mx = -999;
    for (int x = 0; x < PL; x += 2) {
        float rf = la_rf0 + (la_rf1 - la_rf0) * x / PL;
        int i = (int)(la_audio_hz(rf) / hzb);
        if (i < 1 || i >= LA_N / 2) continue;
        if (la_db[i] < mn) mn = la_db[i];
        if (la_db[i] > mx) mx = la_db[i];
    }
    static float lb = 0, lh = 60;
    lb += (mn - lb) * 0.2f; lh += ((mx + 3 > mn + 25 ? mx + 3 : mn + 25) - lh) * 0.2f;
    float plage = lh - lb;
    uint16_t *fb = gfx::fb;
    for (int x = 0; x < PL; x++) {
        float rf = la_rf0 + (la_rf1 - la_rf0) * (x + 0.5f) / PL;
        float a = la_audio_hz(rf) / hzb;
        int i = (int)a;
        float v = -200;
        if (i >= 1 && i < LA_N / 2 - 1) { float t = a - i; v = la_db[i] * (1 - t) + la_db[i + 1] * t; }
        sp_y[x] = (int16_t)sp_ord(v, lb, plage, YT, HP);
    }
    for (int x = 0; x < PL; x++) for (int y = sp_y[x]; y < YT + HP; y++) fb[y * PL + x] = melange(rgb(10, 40, 46), VERT, (uint8_t)(60 + 150 * (YT + HP - y) / HP));
    sp_trace(sp_y, melange(VERT, TXT, 120), 2);
    // marks: 0 (displayed frequency) and graduations in Hz
    float pas = (la_rf1 - la_rf0) > 2500 ? 500 : ((la_rf1 - la_rf0) > 1000 ? 200 : ((la_rf1 - la_rf0) > 400 ? 100 : 50));
    for (float r = ceilf(la_rf0 / pas) * pas; r < la_rf1; r += pas) {
        int x = (int)((r - la_rf0) / (la_rf1 - la_rf0) * W);
        rect(x, Y_SPEC + H_SPEC - 4, 1, 4, TXT2);
        char t[16];
        snprintf(t, sizeof t, "%+d", (int)r);
        if (r == 0) snprintf(t, sizeof t, "0 Hz");
        texte(x, Y_SPEC + H_SPEC - 16, t, POLICE_11, TXT2, 200, CENTRE);
    }
    char t[64];
    snprintf(t, sizeof t, "Loupe audio · %.1f Hz par point%s", hzb, (cfg::R.mode == cfg::AM || cfg::R.mode == cfg::FM) ? " · son démodulé" : " · toucher une raie = s'y caler");
    texte(L_ECH + 4, Y_SPEC + 2, t, POLICE_11, VERT, 220);
}

// touch in the audio magnifier: the strongest line within +-15 points becomes the displayed frequency (to the Hz)
static bool loupe_audio_caler(int xl)
{
    if (!la_pret || cfg::R.mode == cfg::AM || cfg::R.mode == cfg::FM) return false;
    float fs = aud::debit() > 1000 ? aud::debit() : 12000, hzb = fs / LA_N;
    float best = -999, rf_best = 0;
    for (int dx = -15; dx <= 15; dx++) {
        int x = xl * S + dx;
        if (x < 0 || x >= PL) continue;
        float rf = la_rf0 + (la_rf1 - la_rf0) * (x + 0.5f) / PL;
        int i = (int)lroundf(la_audio_hz(rf) / hzb);
        if (i < 2 || i >= LA_N / 2 - 2) continue;
        // local top, refined by a parabola over 3 points
        int k = i;
        while (k + 1 < LA_N / 2 && la_db[k + 1] > la_db[k]) k++;
        while (k - 1 > 0 && la_db[k - 1] > la_db[k]) k--;
        if (la_db[k] > best) {
            float a = la_db[k - 1], b = la_db[k], c = la_db[k + 1], den = a - 2 * b + c;
            float d = den < 0 ? 0.5f * (a - c) / den : 0;
            float audio = (k + d) * hzb;
            float rf_l = cfg::R.mode == cfg::LSB ? -audio : (cfg::R.mode == cfg::CW ? audio - cfg::NOTE_CW : audio);
            best = b; rf_best = rf_l;
        }
    }
    if (best < -500) return false;
    accorder(cfg::R.freq_khz + lroundf(rf_best) / 1000.0);
    char t[64];
    snprintf(t, sizeof t, "Calé sur la raie : %+d Hz", (int)lroundf(rf_best));
    message(t);
    return true;
}

// ---- touch magnifier: long press on the spectrum or the waterfall; slide = to the point; release = lock ----
static bool lp_on = false;
static float lp_x = 0;                     // position (physical spectrum points, fractional)

static double sommet_precis(const float *sp, int c, int r, float *niveau)
{
    int a = c - r < 1 ? 1 : c - r, b = c + r > wf::L - 2 ? wf::L - 2 : c + r;
    int im = -1; float m = -999;
    for (int i = a; i <= b; i++) if (sp[i] > m) { m = sp[i]; im = i; }
    if (im < 0) return -1;
    float y0 = sp[im - 1], y1 = sp[im], y2 = sp[im + 1], den = y0 - 2 * y1 + y2;
    float d = den < 0 ? 0.5f * (y0 - y2) / den : 0;   // top of the parabola: finer than one point
    if (d > 0.5f) d = 0.5f;
    if (d < -0.5f) d = -0.5f;
    if (niveau) *niveau = m;
    return im + d + 0.5;
}

static void loupe_dessin()
{
    if (!lp_on) return;
    if (!(tc_appui && (tc_z.id == B_SPEC || tc_z.id == B_CASCADE))) { lp_on = false; return; }
    const float *sp = sp_lisse;
    const int N = 24, BL = 200, BH = 70;            // +-24 points, magnified 8 times (physical point -> 8 logical points / 2)
    int xc = (int)(lp_x / S);
    int bx = xc - BL / 2;
    if (bx < 4) bx = 4;
    if (bx + BL > W - 4) bx = W - 4 - BL;
    int by = Y_SPEC + 2;
    rect_arrondi(bx, by, BL, BH, 8, PAN, 240);
    contour_arrondi(bx, by, BL, BH, 8, 1.2f, CYAN);
    float mn = 999, mx = -999;
    for (int k = -N; k <= N; k++) { int i = (int)lp_x + k; if (i < 0 || i >= wf::L) continue; if (sp[i] < mn) mn = sp[i]; if (sp[i] > mx) mx = sp[i]; }
    float plage = mx - mn < 10 ? 10 : mx - mn;
    int gy = (by + 18) * S, gh = (BH - 22) * S, gx = bx * S + 4, gl = BL * S - 8;
    uint16_t *fb = gfx::fb;
    int yprev = -1;
    for (int px = 0; px < gl; px++) {
        float pos = lp_x - N + (2.0f * N) * px / gl;
        int i = (int)floorf(pos);
        float t = pos - i, v = mn;
        if (i >= 0 && i + 1 < wf::L) v = sp[i] * (1 - t) + sp[i + 1] * t;
        int y = gy + gh - 1 - (int)((v - mn) * (gh - 2) / plage);
        for (int k = y; k < gy + gh; k++) fb[k * PL + gx + px] = melange(PAN, CYAN, 120);
        int a = yprev < 0 ? y : (y < yprev ? y : yprev), b = yprev < 0 ? y : (y < yprev ? yprev : y);
        for (int k = a; k <= b + 1; k++) fb[k * PL + gx + px] = melange(CYAN, TXT, 140);
        yprev = y;
    }
    rect_p(gx + gl / 2, gy, 1, gh, AMBRE);           // crosshair
    float niv = 0;
    double ps = sommet_precis(sp, (int)lroundf(lp_x), 3, &niv);
    double f = f_de_x(ps >= 0 && niv > wf::plancher_db() + 6 ? (float)ps : lp_x + 0.5f);
    char t[48], fq[24];
    fmt_freq(fq, sizeof fq, f, 2);
    snprintf(t, sizeof t, "%s kHz%s", fq, ps >= 0 && niv > wf::plancher_db() + 6 ? " · sommet" : "");
    texte(bx + BL / 2, by + 2, t, POLICE_13, AMBRE, 255, CENTRE);
}

static void loupe_finir()
{
    if (!lp_on) return;
    lp_on = false;
    float niv = 0;
    double ps = sommet_precis(sp_lisse, (int)lroundf(lp_x), 3, &niv);
    double f = (ps >= 0 && niv > wf::plancher_db() + 6) ? f_de_x((float)ps) : f_de_x(lp_x + 0.5f);
    accorder(floor(f * 1000 + 0.5) / 1000);           // to the Hz
}

// bottom bar of the Radio screen: search (scan) on the left, zoom on the right, displayed width and photo in the middle
static void radio_boutons_bas()
{
    const int y = Y_BOUT, h = 240 - Y_BOUT;
    rect(0, y, W, h, PAN);
    rect(0, y, W, 1, LIGNE);
    const int bh = h - 5, by = y + 3;
    bouton_scan(4, by, -1, B_SCAN_BAS, 46, bh);
    bouton_scan(54, by, +1, B_SCAN_HAUT, 46, bh);
    char z[32];
    float spk = kw::cascade_largeur_khz();
    if (spk >= 10) snprintf(z, sizeof z, "%d kHz", (int)lroundf(spk));
    else snprintf(z, sizeof z, "%.1f kHz", spk);
    char zz[16];
    snprintf(zz, sizeof zz, " · z%d", cfg::R.zoom);
    strncat(z, zz, sizeof z - strlen(z) - 1);
    texte(106, by + 5, z, POLICE_11, TXT2);
    // "View": cycles through the spectrum representations (the view name on the button)
    {
        bool ap = tc_appui && tc_z.id == B_VUE;
        rect_arrondi(176, by, 80, bh, 6, ap ? melange(BTN, TXT, 60) : BTN);
        texte(216, by + 4, VUE_NOMS[ovue.vue], POLICE_13, ovue.vue == 5 ? VERT : CYAN, 255, CENTRE);
        zone(174, y, 84, h, B_VUE, Z_APPUI);
    }
    bouton(W - 112, by, 52, bh, "−", B_ZOOM_M, 0, POLICE_16, Z_APPUI);
    bouton(W - 56, by, 52, bh, "+", B_ZOOM_P, 0, POLICE_16, Z_APPUI);
}

static void spectre_et_cascade()
{
    suivre_cascade();
    // spectrum (views, automatic scale) or audio magnifier
    if (ovue.vue == 5) { spectre_suivre(nullptr); loupe_audio_dessin(); }
    else spectre_dessin();

    // waterfall
    // one waterfall row per pixel line (H_WF x 2 lines, 800 points)
    for (int r = 0; r < H_WF * S && r < wf::H; r++) ligne_p(0, Y_WF * S + r, wf::rangee(r), wf::L < PL ? wf::L : PL);

    // filter and tuning marker
    int bas_hz, haut_hz;
    cfg::bande_passante_ecran(cfg::R.mode, cfg::R.bp[cfg::R.mode], &bas_hz, &haut_hz);
    float xa = xl_de_f(cfg::R.freq_khz + bas_hz / 1000.0), xb = xl_de_f(cfg::R.freq_khz + haut_hz / 1000.0);
    if (xb - xa < 2) { float c = (xa + xb) / 2; xa = c - 1; xb = c + 1; }
    // split bar between spectrum and waterfall, movable by finger (spectrum height)
    {
        const int yb = Y_SPEC + H_SPEC;
        bool tire = tc_appui && tc_z.id == B_SEPAR;
        rect(0, yb, W, H_BARRE, tire ? melange(PAN, CYAN, 70) : PAN);
        rect(0, yb, W, 1, LIGNE);
        rect(0, yb + H_BARRE - 1, W, 1, LIGNE);
        // handle on the left; frequency scale in the bar
        for (int k = -1; k <= 1; k++) rect(4, yb + H_BARRE / 2 + k * 3, 14, 1, tire ? CYAN : TXT2, 220);
        graduation_barre(yb);
    }
    // discreet filter (light veil on the spectrum only, thin edges), thin tuning marker (1 pixel) and
    // triangle at the top of the spectrum; in the audio magnifier, the spectrum has another scale: no filter on it
    decoupe(0, Y_SPEC, W, Y_WF + H_WF);
    bool bp_actif = (pince && !pince_zoom) || bp_popup_jusqua || (t_bp && t_ms - t_bp < 1500);
    {
        int pxa = (int)(xa * S), pxb = (int)(xb * S), yt = Y_SPEC * S, ys = (Y_SPEC + H_SPEC) * S, yw = Y_WF * S, ye = (Y_WF + H_WF) * S;
        if (ovue.vue != 5) rect_p(pxa, yt, pxb - pxa + 1, ys - yt, AMBRE, bp_actif ? 70 : 30);
        uint8_t ab = bp_actif ? 255 : 150;
        if (ovue.vue != 5) { rect_p(pxa, yt, 1, ys - yt, AMBRE, ab); rect_p(pxb, yt, 1, ys - yt, AMBRE, ab); }
        for (int y = yw; y < ye; y += 6) { rect_p(pxa, y, 1, 3, AMBRE, ab); rect_p(pxb, y, 1, 3, AMBRE, ab); }   // dotted lines on the waterfall
        float xf = xl_de_f(cfg::R.freq_khz);
        int pf = (int)lroundf(xf * S);
        if (ovue.vue != 5) rect_p(pf, yt, 1, ys - yt, AMBRE, 235);
        rect_p(pf, yw, 1, ye - yw, AMBRE, 200);
        triangle(xf - 4, (float)Y_SPEC, xf + 4, (float)Y_SPEC, xf, (float)Y_SPEC + 5, AMBRE);
    }
    sans_decoupe();
    if (!panneau_audio) {
        // spectrum (touch = lock on the peak, 2 fingers = filter) and waterfall (2 fingers = zoom) separated
        zone(0, Y_SPEC + 6, W - L_BORD, H_SPEC - 6, B_SPEC, Z_GLISSE);       // no more magnifier (long press)
        zone(0, Y_WF, W - L_BORD, H_WF, B_CASCADE, Z_GLISSE);
        if (ovue.vue != 5) zone(0, Y_SPEC + 6, L_ECH, H_SPEC - 6, B_ECHELLE, Z_GLISSE);   // left edge: scale
        zone(W - L_BORD, Y_SPEC + 12, L_BORD, Y_BOUT - Y_SPEC - 12, B_VOL_BORD, Z_GLISSE);   // volume by finger
        zone(0, Y_SPEC + H_SPEC - 5, W - L_BORD, H_BARRE + 10, B_SEPAR, Z_GLISSE);          // bar (has priority)
    }
    if (!panneau_audio) etiquettes();
    if (!panneau_audio) scan_dessin();
    if (!panneau_audio) { cw_bandeau(); signal_dessin(); molette_dessin(); mr_dessin(); }
    if (!panneau_audio) bp_dessin();
    if (!panneau_audio) loupe_dessin();                 // touch magnifier on top

    // not connected: explain what to do
    kw::Etat e = kw::etat();
    if (e != kw::ACTIF && !panneau_audio) {
        rect(0, Y_WF, W, H_WF, FOND, 200);
        int w = plat_wifi_etat();
        if (w == WIFI_POINT_ACCES) {
            texte(CX, Y_WF + 4, "Configure le WiFi", POLICE_16, TXT, 255, CENTRE);
            char s[96];
            snprintf(s, sizeof s, "Connecte-toi au réseau \"%s\"", plat_wifi_nom());
            texte(CX, Y_WF + 28, s, POLICE_11, TXT2, 255, CENTRE);
            snprintf(s, sizeof s, "mot de passe %s", plat_wifi_mdp());
            texte(CX, Y_WF + 44, s, POLICE_11, TXT2, 255, CENTRE);
            snprintf(s, sizeof s, "puis ouvre http://%s", plat_wifi_ip());
            texte(CX, Y_WF + 60, s, POLICE_11, TXT2, 255, CENTRE);
        } else if (w != WIFI_OK) {
            texte(CX, Y_WF + 30, "Connexion au WiFi…", POLICE_16, TXT, 255, CENTRE);
        } else if (kw::journal_visible()) {
            dessin_journal(e);
        } else {
            texte(CX, Y_WF + 8, tronquer(kw::message(), POLICE_16, W - 20), POLICE_16, e == kw::CONNEXION || e == kw::ATTENTE ? TXT : AMBRE, 255, CENTRE);
            if (e == kw::CONNEXION || e == kw::ATTENTE) {
                for (int i = 0; i < 3; i++) {
                    float a = (sinf(t_ms / 180.0f - i * 0.8f) + 1) / 2;
                    disque(CX - 12 + i * 12, Y_WF + 46, 3.5f, CYAN, (uint8_t)(60 + a * 195));
                }
            } else {
                bouton(cfg::R.hote[0] ? CX - 100 : CX - 48, Y_WF + 36, 96, 32, "Récepteurs", B_CHOISIR, 1);
                if (cfg::R.hote[0]) bouton(CX + 4, Y_WF + 36, 96, 32, "Réessayer", B_REESSAYER, 0);
            }
        }
    }
}

// connection log, instead of the waterfall
static void dessin_journal(kw::Etat e)
{
    bool echec = !(e == kw::CONNEXION || e == kw::ATTENTE || e == kw::ACTIF);
    rect(0, Y_WF, W, H_WF, FOND);
    rect(0, Y_WF, W, 1, LIGNE);
    kw::LigneJ j[kw::MAX_J];
    int max = echec ? 4 : 6;
    int n = kw::journal(j, max);
    for (int i = 0; i < n; i++) {
        int y = Y_WF + 4 + i * 14;
        float cx = 10, cy = y + 7;
        if (j[i].e == kw::J_OK) {
            trait(cx - 4, cy, cx - 1, cy + 3, 1.6f, VERT);
            trait(cx - 1, cy + 3, cx + 4, cy - 3, 1.6f, VERT);
        } else if (j[i].e == kw::J_ECHEC) {
            trait(cx - 3, cy - 3, cx + 3, cy + 3, 1.6f, ROUGE);
            trait(cx - 3, cy + 3, cx + 3, cy - 3, 1.6f, ROUGE);
        } else {
            float a0 = t_ms / 120.0f;
            arc(cx, cy, 4, 1.5f, a0, a0 + 4.2f, AMBRE);
        }
        texte(20, y, tronquer(j[i].t, POLICE_11, W - 24), POLICE_11, j[i].e == kw::J_ECHEC ? AMBRE : (j[i].e == kw::J_OK ? TXT : TXT2));
    }
    if (echec) {
        int y = Y_WF + H_WF - 26;
        bouton(6, y, 126, 24, "Récepteurs", B_CHOISIR, 1, POLICE_13);
        if (cfg::R.hote[0]) bouton(136, y, 126, 24, "Réessayer", B_REESSAYER, 0, POLICE_13);
        bouton(266, y, 128, 24, "Plus proche", B_PROCHE, 0, POLICE_13);
    }
}

// large button of the bottom bar (- / + symbol drawn, sharp at any size)
static void gros_bouton(int x, int y, int l, int h, const char *t, int id, int style, int signe = 0)
{
    bouton(x, y, l, h, signe ? "" : t, id, style, POLICE_16, Z_APPUI | (signe ? Z_LONG : 0));
    if (signe) {
        uint16_t c = TXT;
        rect_arrondi(x + l / 2 - 10, y + h / 2 - 2, 20, 4, 2, c);
        if (signe > 0) rect_arrondi(x + l / 2 - 2, y + h / 2 - 10, 4, 20, 2, c);
    }
}

static void barre_bas()
{
    rect(0, Y_BAS, W, 240 - Y_BAS, PAN);
    rect(0, Y_BAS, W, 1, LIGNE);
    int y = Y_BAS + 3, h = 240 - Y_BAS - 6;
    gros_bouton(4, y, 72, h, "", B_MOINS, 0, -1);
    gros_bouton(80, y, 72, h, "", B_PLUS, 0, +1);
    gros_bouton(156, y, 76, h, "MODE", B_MODE, 0);
    gros_bouton(236, y, 80, h, "AUDIO", B_AUDIO, panneau_audio ? 3 : 0);
    gros_bouton(320, y, 76, h, "MENU", B_MENU, 1);
}

static void segment_audio(int x, int y, int l, const char *const *noms, int n, int sel, int id0)
{
    int w = (l - (n - 1) * 4) / n;
    for (int i = 0; i < n; i++) bouton(x + i * (w + 4), y, w, 22, noms[i], id0 + i, i == sel ? 3 : 0, POLICE_13, Z_APPUI);
}

// AGC slider: with AGC, its threshold (-130 to -60 dB); without AGC, the fixed gain (0 to 120 dB)
static const int CUR_L = 260;                    // length of the Audio panel sliders (x from 86 to 346)
static float seuil_pos() { return cfg::R.agc ? (opt3.agc_seuil + 130) / 70.0f : opt3.gain_man / 120.0f; }
static void reglage_seuil(int x)
{
    float t = (x - 86) / (float)CUR_L;
    t = t < 0 ? 0 : (t > 1 ? 1 : t);
    if (cfg::R.agc) opt3.agc_seuil = (int8_t)(-130 + (int)lroundf(t * 14) * 5);
    else opt3.gain_man = (uint8_t)((int)lroundf(t * 24) * 5);
    opt3_appliquer();
    t_opt3 = t_ms ? t_ms : 1;                           // saved on release (see tic)
}

static void panneau()
{
    const int y0 = Y_SPEC, h = Y_FIN - Y_SPEC;
    rect(0, y0, W, h, FOND, 240);
    zone(0, y0, W, h, B_AUD_FOND);                    // swallows the touches outside the controls
    // volume
    int y = y0 + 1;
    texte(8, y + 5, "Volume", POLICE_13, TXT);
    float t = cfg::R.volume / 100.0f;
    rect_arrondi(86, y + 9, CUR_L, 8, 4, LIGNE);
    rect_arrondi(86, y + 9, (int)(CUR_L * t) + 4, 8, 4, CYAN);
    disque(86 + CUR_L * t, y + 13, 9, TXT);
    char v[12];
    snprintf(v, sizeof v, "%d", cfg::R.volume);
    texte(W - 6, y + 5, v, POLICE_16, TXT, 255, DROITE);
    zone(70, y, CUR_L + 32, 25, B_AUD_VOL, Z_GLISSE | Z_APPUI);
    reg_curseur(B_AUD_VOL, 86, CUR_L, t, 50);
    // AGC
    y += 26;
    texte(8, y + 4, "AGC", POLICE_13, TXT);
    static const char *AGC[4] = { "Off", "Lent", "Moyen", "Rapide" };
    segment_audio(86, y, W - 92, AGC, 4, cfg::R.agc, B_AUD_AGC);
    // AGC threshold (or fixed gain without AGC)
    y += 24;
    texte(8, y + 5, cfg::R.agc ? "Seuil AGC" : "Gain fixe", POLICE_11, TXT2);
    t = seuil_pos();
    rect_arrondi(86, y + 9, CUR_L, 6, 3, LIGNE);
    rect_arrondi(86, y + 9, (int)(CUR_L * t) + 4, 6, 3, AMBRE);
    disque(86 + CUR_L * t, y + 12, 7, TXT);
    if (cfg::R.agc) snprintf(v, sizeof v, "%d dB", opt3.agc_seuil);
    else snprintf(v, sizeof v, "%d dB", opt3.gain_man);
    texte(W - 6, y + 5, v, POLICE_11, TXT, 255, DROITE);
    zone(70, y, CUR_L + 32, 23, B_AUD_SEUIL, Z_GLISSE | Z_APPUI);
    reg_curseur(B_AUD_SEUIL, 86, CUR_L, t, cfg::R.agc ? 14 : 24);
    // noise reduction
    y += 24;
    texte(8, y + 4, "Réd. bruit", POLICE_13, TXT);
    static const char *NR[3] = { "Off", "Douce", "Forte" };
    segment_audio(86, y, W - 92, NR, 3, cfg::R.nr, B_AUD_NR);
    // switches
    y += 24;
    bouton(6, y, 126, 24, "Anti-siffl.", B_AUD_NOTCH, cfg::R.notch ? 3 : 0, POLICE_13, Z_APPUI);
    static const char *NB[4] = { "Anti-paras.", "Paras. faible", "Paras. moyen", "Paras. fort" };
    bool nb_auto = !cfg::R.nb && am_auto_en_jeu();      // set by Auto AM
    bouton(136, y, 126, 24, nb_auto ? "Paras. auto" : NB[cfg::R.nb > 3 ? 2 : cfg::R.nb], B_AUD_NB, cfg::R.nb ? 3 : 0, cfg::R.nb || nb_auto ? POLICE_11 : POLICE_13, Z_APPUI);
    static const char *G[3] = { "Gain normal", "Gain +6 dB", "Gain +12 dB" };
    bouton(266, y, 128, 24, G[aud::gain_kiwi()], B_AUD_GAIN, aud::gain_kiwi() ? 3 : 0, POLICE_11, Z_APPUI);
    // reception (Direct / Smart RX / IQ Expert) and local DSP; a status line below
    y += 27;
    char b1[40], b2[32];
    snprintf(b1, sizeof b1, "Réception : %s", RX_NOMS[orx.reception]);
    snprintf(b2, sizeof b2, "DSP : %s", DSP_NOMS[orx.dsp]);
    bouton(6, y, 192, 22, b1, B_AM_AUTO, orx.reception ? 3 : 0, POLICE_13, Z_APPUI);
    bouton(202, y, 192, 22, b2, B_DSP_SUIV, orx.dsp ? 3 : 0, POLICE_13, Z_APPUI);
    char e[112];
    rx_etat(e, sizeof e);
    texte(8, y + 25, tronquer(e, POLICE_11, W - 14), POLICE_11, TXT2);
}

// ---- Morse text at the bottom of the waterfall (listening in CW) ----
static bool cw_bandeau_visible()
{
    return ecran == E_RADIO && cfg::R.mode == cfg::CW && !opt2.sans_cw && kw::etat() == kw::ACTIF && !panneau_audio;
}

static void cw_bandeau()
{
    if (!cw_bandeau_visible()) return;
    const int y = Y_FIN - 19, h = 17;
    rect(0, y, W, h, rgb(4, 8, 16), 225);
    rect(0, y, W, 1, LIGNE);
    bool cale = dec::cale();
    disque(8, y + 9, 3.5f, cale ? VERT : TXT2);         // green: a Morse signal is locked
    char v[16];
    snprintf(v, sizeof v, "%s", dec::info1());           // "20 mots/min"
    if (char *p = strstr(v, " mots/min")) strcpy(p, " m/m");
    texte(16, y + 3, cale ? v : "CW", POLICE_11, cale ? VERT : TXT2);
    const int x0 = 74, l = W - x0 - 6;
    // the last characters that fit, right-aligned (the text scrolls to the left)
    const char *t = dec::texte();
    int n = (int)strlen(t);
    static char ligne[128];
    int k = 0, debut = n > 100 ? n - 100 : 0;
    for (int i = debut; i < n && k < (int)sizeof ligne - 1; i++) ligne[k++] = (t[i] == '\n' || t[i] == '\r') ? ' ' : t[i];
    ligne[k] = 0;
    const char *aff = ligne;
    while (*aff && largeur_texte(aff, POLICE_13) > l) aff++;
    if (*aff) texte(W - 6, y + 1, aff, POLICE_13, TXT, 255, DROITE);
    else texte(x0, y + 3, "en attente d'un signal morse…", POLICE_11, TXT2);
    zone(0, y, W - L_BORD, h, B_CW_BANDEAU);          // touching it opens the Decoders screen
}

// graph of the signal over 2 minutes (touch the S-meter)
static void signal_dessin()
{
    if (!sig_affiche) return;
    const int x0 = 6, y0 = Y_WF + 4 < 110 ? Y_WF + 4 : 110, l = W - 12, h = Y_FIN - 3 - y0;
    rect_arrondi(x0, y0, l, h, 8, PAN, 245);
    contour_arrondi(x0, y0, l, h, 8, 1, CYAN, 200);
    zone(x0, y0, l, h, B_SMETRE);
    int mn = 127, mx = 0;
    for (int k = 0; k < sig_n; k++) { int v = sig_h[(sig_i - 1 - k + 2 * NB_SIG) % NB_SIG]; if (v < mn) mn = v; if (v > mx) mx = v; }
    char t[64];
    if (sig_n < 4) { texte(CX, y0 + h / 2 - 7, "Signal : la mesure commence…", POLICE_13, TXT2, 255, CENTRE); return; }
    snprintf(t, sizeof t, "Signal sur %d s · de %d à %d dBm (écart %d dB)", sig_n / 2, mn - 127, mx - 127, mx - mn);
    texte(CX, y0 + 3, t, POLICE_11, CYAN, 255, CENTRE);
    // scale: at least 30 dB, aligned on tens
    int bas = (mn - 127 - 5) / 10 * 10 - 10, haut = bas + 30;
    while (haut < mx - 127 + 3) haut += 10;
    const int gx = x0 + 34, gy = y0 + 20, gl = l - 42, gh = h - 28;
    for (int d = bas; d <= haut; d += 10) {
        int y = gy + gh - (d - bas) * gh / (haut - bas);
        rect(gx, y, gl, 1, LIGNE);
        snprintf(t, sizeof t, "%d", d);
        texte(gx - 4, y - 6, t, POLICE_11, TXT2, 255, DROITE);
    }
    float xp = 0, yp = 0;
    for (int k = 0; k < sig_n; k++) {                   // the most recent on the right
        int v = sig_h[(sig_i - 1 - k + 2 * NB_SIG) % NB_SIG] - 127;
        float x = gx + gl - 1 - k * (float)(gl - 1) / (NB_SIG - 1);
        float y = gy + gh - (float)(v - bas) * gh / (haut - bas);
        if (k) trait(xp, yp, x, y, 1.6f, VERT);
        xp = x; yp = y;
    }
}

// night mode: dimmed screen, large time and frequency; a touch or a knob step wakes it up
static void ecran_nuit()
{
    rect(0, 0, W, 240, rgb(0, 0, 0));
    char h[24], heure[8] = "";
    plat_horodatage(h, sizeof h);                       // "20261114-113605"
    char hh[4] = "", mm[4] = "";
    if (strlen(h) >= 13 && h[8] == '-') { snprintf(hh, sizeof hh, "%.2s", h + 9); snprintf(mm, sizeof mm, "%.2s", h + 11); snprintf(heure, sizeof heure, "%s%s", hh, mm); }
    // everything moves slowly: the image does not stay in the same place
    int dx = (int)((t_ms / 60000) % 5) * 8 - 16, dy = (int)((t_ms / 60000) % 3) * 10 - 10;
    uint16_t c1 = rgb(150, 110, 40), c2 = rgb(90, 96, 110);
    int y = 60 + dy;
    if (heure[0]) {                                     // "06:12": the large font only has digits, the colon is drawn
        int l1 = largeur_texte(hh, POLICE_40), l2 = largeur_texte(mm, POLICE_40), x0 = CX + dx - (l1 + 16 + l2) / 2;
        texte(x0, y, hh, POLICE_40, c1);
        disque(x0 + l1 + 8, y + 16, 3, c1);
        disque(x0 + l1 + 8, y + 32, 3, c1);
        texte(x0 + l1 + 16, y, mm, POLICE_40, c1);
        y += 56;
    }
    else y += 20;
    if (kw::etat() == kw::ACTIF || fm::actif()) {
        char f[24], t[64];
        if (fm::actif()) { fm::Info i; fm::info(&i); snprintf(t, sizeof t, "%.1f MHz · FM", i.mhz); for (char *q = t; *q; q++) if (*q == '.') *q = ','; }
        else { fmt_freq_u(f, sizeof f, cfg::R.freq_khz); snprintf(t, sizeof t, "%s · %s", f, cfg::nom_mode(cfg::R.mode)); }
        texte(CX + dx, y, t, POLICE_22, c2, 255, CENTRE);
        if (!fm::actif()) texte(CX + dx, y + 30, tronquer(kw::nom(), POLICE_11, W - 40), POLICE_11, rgb(60, 66, 80), 255, CENTRE);
    } else texte(CX + dx, y, "pas de récepteur", POLICE_13, c2, 255, CENTRE);
    zone(0, 0, W, 240, B_SMETRE);                     // the whole screen wakes up (the touch is swallowed first)
}

static void nuit_tic()
{
    static const uint32_t DELAI[4] = { 0, 60000, 300000, 900000 };
    if (nuit_actif || !opt2.nuit) return;
    if (t_ms - t_geste < DELAI[opt2.nuit & 3]) return;
    if (ecran != E_RADIO && ecran != E_FM) return;      // only while listening, not in the middle of a menu
    if (sc_sens || fs_sens || kw::cascade_forcee()) return;
    nuit_actif = true;
    plat_luminosite(6);
}

// right edge of the finger volume clearly shown without clutter:
// permanent 3-pixel strip + small loudspeaker at the bottom; on first display it blinks 3 times with "Volume";
// during the gesture (and 1 s after): wide contrasted gauge + large percentage next to the finger.
static uint32_t t_vol_rappel = 0;
static void vol_bord_dessin(int y0, int h)
{
    bool actif = (tc_appui && tc_z.id == B_VOL_BORD) || (t_vol_bord && t_ms - t_vol_bord < 1000);
    if (!t_vol_rappel) t_vol_rappel = t_ms ? t_ms : 1;
    uint32_t dr = t_ms - t_vol_rappel;
    if (!actif) {
        bool rappel = dr < 3000;
        bool allume = rappel && (dr / 500) % 2 == 0;
        rect(W - 2, y0, 2, h, CYAN, allume ? 230 : 80);                  // strip (3 screen pixels)
        rect_arrondi(W - 4, y0 + h / 2 - 20, 3, 40, 1, CYAN, allume ? 255 : 130);
        icone_hp(W - 16, y0 + h - 14, allume ? CYAN : TXT2, cfg::R.volume == 0);
        if (rappel) {
            rect_arrondi(W - 72, y0 + h / 2 - 11, 62, 22, 6, PAN, 220);
            texte(W - 41, y0 + h / 2 - 8, "Volume", POLICE_13, allume ? CYAN : TXT, 255, CENTRE);
        }
        return;
    }
    // wide gauge
    rect_arrondi(W - 44, y0, 42, h, 9, NOIR, 220);
    contour_arrondi(W - 44, y0, 42, h, 9, 1.2f, CYAN);
    int hb = h - 34;
    int hv = hb * cfg::R.volume / 100;
    rect_arrondi(W - 31, y0 + 8, 16, hb, 5, LIGNE);
    rect_arrondi(W - 31, y0 + 8 + (hb - hv), 16, hv + 1, 5, CYAN);
    icone_hp(W - 30, y0 + h - 20, TXT, cfg::R.volume == 0);
    // large percentage, next to the finger
    char v[8];
    snprintf(v, sizeof v, "%d %%", cfg::R.volume);
    int yd = (tc_appui && tc_z.id == B_VOL_BORD ? tc_y : y0 + 8 + (hb - hv)) - 16;
    if (yd < y0) yd = y0;
    if (yd > y0 + h - 32) yd = y0 + h - 32;
    int lt = largeur_texte(v, POLICE_22) + 16;
    rect_arrondi(W - 50 - lt, yd, lt, 32, 8, NOIR, 230);
    contour_arrondi(W - 50 - lt, yd, lt, 32, 8, 1, CYAN);
    texte(W - 50 - lt / 2, yd + 3, v, POLICE_22, CYAN, 255, CENTRE);
}
// same finger volume on the other listening screens (decoders, FM, What to hear, favourites).
// Slide up/down on the right edge = volume; a simple touch goes to what is underneath (list line).
static void vol_bord(int y0, int h)
{
    sans_decoupe();
    zone(W - L_BORD, y0, L_BORD, h, B_VOL_BORD, Z_GLISSE);
    vol_bord_dessin(y0, h);
}

static void ecran_radio()
{
    // no full-screen clear: header, spectrum, bar, waterfall and bottom bar cover everything
    radio_haut();                                       // a single info bar (46 points)
    spectre_et_cascade();
    if (kw::etat() == kw::ACTIF && !panneau_audio && kw::journal_visible()) dessin_journal(kw::ACTIF);
    else if (kw::sans_cascade()) {                          // the KiwiSDR sends no waterfall on this channel
        rect_arrondi(20, Y_WF + 18, W - 40, 52, 8, PAN, 235);
        char l1[64];
        snprintf(l1, sizeof l1, "Pas de waterfall sur le canal %d", kw::canal_rx() + 1);
        texte(CX, Y_WF + 24, l1, POLICE_13, AMBRE, 255, CENTRE);
        char l2[80];
        snprintf(l2, sizeof l2, "Le waterfall est réservé aux canaux 1 à %d (le son marche)", kw::canaux_cascade());
        texte(CX, Y_WF + 44, l2, POLICE_11, TXT2, 255, CENTRE);
    }
    if (!panneau_audio) vol_bord_dessin(Y_SPEC + 14, Y_BOUT - 4 - (Y_SPEC + 14));
    if (panneau_audio) panneau();
    radio_boutons_bas();
}

static void pas_freq(int sens)
{
    int p = cfg::PAS_HZ[cfg::R.pas];
    double f = arrondi_pas(cfg::R.freq_khz, p) + sens * p / 1000.0;
    if (fabs(arrondi_pas(cfg::R.freq_khz, p) - cfg::R.freq_khz) > 1e-6 && ((sens > 0) == (arrondi_pas(cfg::R.freq_khz, p) > cfg::R.freq_khz)))
        f = arrondi_pas(cfg::R.freq_khz, p);       // first align on the step
    accorder(f);
}

static void zoom(int d)
{
    int z = cfg::R.zoom + d;
    if (z < 0) z = 0;
    if (z > 14) z = 14;
    if (z == cfg::R.zoom) return;
    cfg::R.zoom = (uint8_t)z;
    cfg::marquer();
    kw::regler_cascade();
}

// ============================ Common header ================================
// place of the photo button in the header (logical x), just after the title or the tabs, where there is
// no control. -1: no known place on this screen (no button). Reset to -1 at each frame.
static int photo_x = -1;
static const int PHOTO_L = 24;          // width of the button in the header (height 20)

static void entete(const char *titre, const char *droite = nullptr, uint16_t cd = AMBRE)
{
    rect(0, 0, W, 26, PAN);
    rect(0, 26, W, 1, LIGNE);
    bool ap = tc_appui && tc_z.id == B_RETOUR;
    rect_arrondi(5, 3, 26, 20, 4, ap ? melange(BTN, TXT, 60) : BTN);
    chevron_retour(15, 8, TXT);
    zone(0, 0, 40, 26, B_RETOUR);
    texte(38, 5, titre, POLICE_16, TXT);
    if (droite) texte(W - 6, 7, droite, POLICE_13, cd, 255, DROITE);
    if (titre[0]) photo_x = 38 + largeur_texte(titre, POLICE_16) + 8;
}

static void freq_mode(char *s, int n)
{
    char f[24];
    fmt_freq_aff(f, sizeof f, cfg::R.freq_khz);
    snprintf(s, n, "%s %s", f, cfg::nom_mode(cfg::R.mode));
}

// ============================ MENU ==========================================
static void dessin_tuile(int i, float cx, float cy)
{
    uint16_t c = CYAN;
    switch (i) {
    case 11:  // AM stations: lattice tower
        trait(cx - 6, cy + 11, cx, cy - 8, 1.5f, c);
        trait(cx + 6, cy + 11, cx, cy - 8, 1.5f, c);
        trait(cx - 4, cy + 5, cx + 4, cy + 5, 1.2f, c);
        trait(cx - 2, cy - 1, cx + 2, cy - 1, 1.2f, c);
        trait(cx - 4, cy + 5, cx + 2, cy - 1, 1.0f, c);
        disque(cx, cy - 9, 2.2f, AMBRE);
        arc(cx, cy - 9, 6, 1.4f, -0.9f, 0.9f, AMBRE);
        arc(cx, cy - 9, 6, 1.4f, 2.24f, 4.04f, AMBRE);
        break;
    case 8:   // FM: antenna and waves
        trait(cx, cy - 2, cx, cy + 12, 1.8f, c);
        trait(cx - 5, cy + 12, cx + 5, cy + 12, 1.6f, c);
        disque(cx, cy - 4, 2.5f, c);
        arc(cx, cy - 4, 7, 1.5f, -0.9f, 0.9f, c);
        arc(cx, cy - 4, 7, 1.5f, 2.24f, 4.04f, c);
        arc(cx, cy - 4, 12, 1.5f, -0.8f, 0.8f, c);
        arc(cx, cy - 4, 12, 1.5f, 2.34f, 3.94f, c);
        break;
    case 0:   // radio
        rect_arrondi(cx - 13, cy - 6, 26, 16, 3, PAN);
        contour_arrondi(cx - 13, cy - 6, 26, 16, 3, 1.6f, c);
        trait(cx - 9, cy - 6, cx + 7, cy - 13, 1.6f, c);
        anneau(cx + 5, cy + 2, 4, 1.5f, c);
        trait(cx - 9, cy - 1, cx - 3, cy - 1, 1.4f, c);
        trait(cx - 9, cy + 4, cx - 3, cy + 4, 1.4f, c);
        break;
    case 1:   // globe
        anneau(cx, cy, 12, 1.6f, c);
        trait(cx - 12, cy, cx + 12, cy, 1.4f, c);
        arc(cx - 9, cy, 15, 1.4f, -0.93f, 0.93f, c);
        arc(cx + 9, cy, 15, 1.4f, 2.21f, 4.07f, c);
        break;
    case 2:   // what to hear: activity levels and a star
        for (int k = 0; k < 4; k++) rect_arrondi(cx - 13 + k * 6, cy + 10 - (5 + k * 5), 4, 5 + k * 5, 1, k < 3 ? c : melange(PAN, c, 110));
        etoile(cx + 9, cy - 8, 5, AMBRE, true);
        break;
    case 3: etoile(cx, cy, 12, AMBRE, false); break;
    case 4:   // text lines
        for (int j = 0; j < 3; j++) {
            trait(cx - 12, cy - 6 + j * 6, cx - 12 + 8 + j * 4, cy - 6 + j * 6, 1.6f, c);
            trait(cx - 1 + j * 2, cy - 6 + j * 6, cx + 12, cy - 6 + j * 6, 1.6f, c);
        }
        break;
    case 5: {   // record
        bool rec = mot::enregistre();
        anneau(cx, cy, 11, 1.6f, ROUGE);
        float r = rec ? 5 + 1.5f * sinf(t_ms / 200.0f) : 5;
        disque(cx, cy, r, ROUGE);
        break;
    }
    case 6:   // sliders
        trait(cx - 12, cy - 5, cx + 12, cy - 5, 1.6f, c);
        trait(cx - 12, cy + 5, cx + 12, cy + 5, 1.6f, c);
        disque(cx + 4, cy - 5, 3.2f, c);
        disque(cx - 4, cy + 5, 3.2f, c);
        break;
    case 7: icone_wifi((int)cx, (int)cy - 6, c); break;
    case 9:   // map (position marker)
        disque(cx, cy - 4, 7.5f, c);
        triangle(cx - 6.5f, cy - 1, cx + 6.5f, cy - 1, cx, cy + 12, c);
        disque(cx, cy - 4, 3, PAN);
        break;
    case 10:  // more (grid of dots)
        for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) disque(cx - 8 + a * 8, cy - 8 + b * 8, 2.4f, c);
        break;
    }
}

static void ecran_menu()
{
    rect(0, 0, W, 240, FOND);
    char fm[40];
    freq_mode(fm, sizeof fm);
    entete("Menu", fm);
    static const char *T[9] = { "Radio", "Récepteurs", "Quoi écouter", "Favoris", "Décodeurs", "Enregistrer", "Réglages", "WiFi", "Radio FM" };
    char sous[9][40];
    snprintf(sous[0], 40, "%s", kw::etat() == kw::ACTIF ? "En écoute" : "Écoute");
    snprintf(sous[1], 40, "%s", srv::nb_publics() ? "Monde" : "À charger");
    snprintf(sous[2], 40, "Suggestions");
    snprintf(sous[3], 40, "%d station%s", nfav, nfav > 1 ? "s" : "");
    snprintf(sous[4], 40, "CW · RTTY · FAX");
    if (mot::enregistre()) snprintf(sous[5], 40, "En cours %u:%02u", (unsigned)(mot::duree_s() / 60), (unsigned)(mot::duree_s() % 60));
    else snprintf(sous[5], 40, "%s", plat_sd() ? "Carte SD" : "Pas de SD");
    snprintf(sous[6], 40, "Audio · Écran");
    snprintf(sous[7], 40, "%s", plat_wifi_etat() == WIFI_OK ? "Portail web" : "À configurer");
    snprintf(sous[8], 40, "%s", fm::actif() ? "En écoute" : (wr::actif() ? "Webradio" : "FM-DX · Web"));
    // 3 x 3 tiles; FM radio right after KiwiSDR radio
    static const int ORDRE[9] = { 0, 8, 1, 2, 3, 4, 5, 6, 7 };
    const int l = 126, h = 66, g = 5;
    for (int k = 0; k < 9; k++) {
        int i = ORDRE[k];
        int x = 6 + (k % 3) * (l + g), y = 31 + (k / 3) * (h + g);
        bool ap = tc_appui && tc_z.id == B_TUILE + i;
        rect_arrondi(x, y, l, h, 8, ap ? melange(PAN, TXT, 40) : PAN);
        contour_arrondi(x, y, l, h, 8, 1, (i == 5 && mot::enregistre()) || (i == 8 && (fm::actif() || wr::actif())) ? (i == 5 ? ROUGE : VERT) : LIGNE);
        dessin_tuile(i, x + l / 2.0f, y + 20);
        texte(x + l / 2, y + 34, T[i], POLICE_13, TXT, 255, CENTRE);
        texte(x + l / 2, y + 50, tronquer(sous[i], POLICE_11, l - 6), POLICE_11, TXT2, 255, CENTRE);
        zone(x, y, l, h, B_TUILE + i);
    }
}

// ============================ RECEIVERS ====================================
static int region = srv::PROCHES;
static float liste_dec = 0, liste_v = 0;
static const srv::Serveur **vue = nullptr;      // [MAX_PUBLICS + MAX_PERSO] in PSRAM
static int nvue = 0;
static uint32_t t_vue = 0;
static const int Y_LISTE = 54, H_LIGNE = 31;

static bool liste_vhf = false;                  // Receivers: OpenWebRX VHF/UHF list instead of the KiwiSDRs
static const owl::RecepteurVHF **vue_vhf = nullptr;   // [MAX_VHF] in PSRAM
static int nvue_vhf = 0;

static void maj_vue()
{
    nvue = srv::filtrer(region, vue, srv::MAX_PUBLICS + srv::MAX_PERSO);
    if (!vue_vhf) vue_vhf = (const owl::RecepteurVHF **)plat_malloc_ps(sizeof(void *) * owl::MAX_VHF);
    nvue_vhf = vue_vhf ? owl::chercher("", vue_vhf, owl::MAX_VHF) : 0;
    t_vue = t_ms;
}

// HF (KiwiSDR) / VHF-UHF (OpenWebRX) toggle in the header
// ---- "Near me": the receivers closest to the board's position, all types together ----
static bool liste_proches = false;
struct LigneProche { uint8_t type; const void *p; };    // 0 title, 1 KiwiSDR, 2 OpenWebRX VHF/UHF, 3 FM server
static const int MAX_PROCHES = 24, PAR_TYPE = 5;
static LigneProche proches[MAX_PROCHES];
static const char *titre_proche[MAX_PROCHES];
static int nproches = 0;
static uint32_t t_proches = 0;

static void maj_proches()
{
    t_proches = t_ms;
    int n = 0;
    static const srv::Serveur **vk = (const srv::Serveur **)plat_malloc_ps(sizeof(void *) * (srv::MAX_PUBLICS + srv::MAX_PERSO));
    static const owl::RecepteurVHF **vv = (const owl::RecepteurVHF **)plat_malloc_ps(sizeof(void *) * owl::MAX_VHF);
    static const fml::ServeurFM **vf = (const fml::ServeurFM **)plat_malloc_ps(sizeof(void *) * 700);
    if (!vk || !vv || !vf) { nproches = 0; return; }
    auto titre = [&](const char *t) { titre_proche[n] = t; proches[n++] = LigneProche{ 0, nullptr }; };
    // KiwiSDR with a free slot
    int nk = srv::filtrer(srv::PROCHES, vk, srv::MAX_PUBLICS + srv::MAX_PERSO), k = 0;
    titre(nk ? "Ondes courtes (KiwiSDR, place libre)" : (plat_liste_en_cours() ? "Ondes courtes : chargement…" : "Ondes courtes : liste vide"));
    for (int i = 0; i < nk && k < PAR_TYPE; i++)
        if (!vk[i]->perso && vk[i]->users < vk[i]->umax && vk[i]->km < 65000) { proches[n++] = LigneProche{ 1, vk[i] }; k++; }
    int nv = owl::chercher("", vv, owl::MAX_VHF);
    titre(nv ? "VHF / UHF (OpenWebRX)" : (plat_vhf_liste_en_cours() ? "VHF / UHF : chargement…" : "VHF / UHF : liste vide"));
    for (int i = 0; i < nv && i < PAR_TYPE; i++) proches[n++] = LigneProche{ 2, vv[i] };
    int nf = fml::chercher("", vf, 700);
    k = 0;
    titre(nf ? "Radio FM (FM-DX)" : (plat_fm_liste_en_cours() ? "Radio FM : chargement…" : "Radio FM : liste vide"));
    for (int i = 0; i < nf && k < PAR_TYPE; i++)
        if (vf[i]->etat == 1 && vf[i]->km < 65000) { proches[n++] = LigneProche{ 3, vf[i] }; k++; }
    nproches = n;
}

static void ouvrir_proches()
{
    liste_proches = true;
    liste_dec = 0;
    liste_v = 0;
    if (plat_wifi_etat() == WIFI_OK) {                  // the three lists, if they are missing
        if (!srv::nb_publics() && !plat_liste_en_cours()) plat_liste_telecharger();
        if (!owl::nb() && !plat_vhf_liste_en_cours()) plat_vhf_liste_telecharger();
        if (!fml::nb() && !plat_fm_liste_en_cours()) plat_fm_liste_telecharger();
    }
    maj_proches();
}

static void proches_dessin()
{
    static uint32_t v_geo = 0xFFFFFFFF;
    if (t_ms - t_proches > 1500 || v_geo != geo::version()) { v_geo = geo::version(); maj_proches(); }
    // board position
    char e[96];
    geo::etiquette(e, sizeof e);
    texte(8, 27, geo::etat()[0] ? tronquer(geo::etat(), POLICE_11, 302) : "Ma position", POLICE_11, geo::etat()[0] ? AMBRE : TXT2);
    texte(8, 39, tronquer(e, POLICE_13, 302), POLICE_13, TXT);
    bouton(W - 84, 31, 80, 22, geo::en_cours() ? "…" : "Localiser", B_LOCALISER, 0, POLICE_13);
    decoupe(0, Y_LISTE, W, 220);
    int max_dec = nproches * H_LIGNE - (220 - Y_LISTE) + 4;
    if (max_dec < 0) max_dec = 0;
    if (!tc_appui || tc_z.id < B_LISTE || tc_z.id >= B_LISTE + 40) {
        liste_dec += liste_v;
        liste_v *= 0.9f;
        if (fabsf(liste_v) < 0.2f) liste_v = 0;
    }
    if (liste_dec < 0) { liste_dec = 0; liste_v = 0; }
    if (liste_dec > max_dec) { liste_dec = (float)max_dec; liste_v = 0; }
    int premier = (int)(liste_dec / H_LIGNE);
    for (int i = premier; i < nproches && i < premier + 8; i++) {
        int y = Y_LISTE + i * H_LIGNE - (int)liste_dec;
        const LigneProche &l = proches[i];
        if (l.type == 0) {
            texte(8, y + 9, titre_proche[i], POLICE_13, CYAN);
            rect(8, y + H_LIGNE - 5, W - 16, 1, LIGNE);
            zone(4, y, W - 8, H_LIGNE - 3, B_LISTE + (i - premier), Z_GLISSE);
            continue;
        }
        bool ap = tc_appui && !tc_glisse && tc_z.id == B_LISTE + (i - premier);
        rect_arrondi(4, y, W - 8, H_LIGNE - 3, 6, ap ? melange(PAN, TXT, 40) : PAN);
        const char *nom = "";
        char l2[80];
        unsigned km = 0;
        if (l.type == 1) {
            const srv::Serveur *r = (const srv::Serveur *)l.p;
            nom = r->nom; km = r->km;
            snprintf(l2, sizeof l2, "%s · %d/%d auditeurs", r->lieu, r->users, r->umax);
        } else if (l.type == 2) {
            const owl::RecepteurVHF *r = (const owl::RecepteurVHF *)l.p;
            nom = r->nom; km = r->km;
            snprintf(l2, sizeof l2, "%s", r->bandes == 3 ? "VHF · UHF" : (r->bandes & 2 ? "UHF" : "VHF"));
        } else {
            const fml::ServeurFM *r = (const fml::ServeurFM *)l.p;
            nom = r->nom; km = r->km;
            snprintf(l2, sizeof l2, "%s%s%s", r->ville, r->ville[0] && r->pays[0] ? ", " : "", r->pays);
        }
        disque(14, y + 14, 4, l.type == 1 ? VERT : (l.type == 2 ? CYAN : AMBRE));
        texte(24, y + 2, tronquer(nom, POLICE_13, 302), POLICE_13, TXT);
        texte(24, y + 16, tronquer(l2, POLICE_11, 302), POLICE_11, TXT2);
        char d[16];
        snprintf(d, sizeof d, "%u km", km);
        texte(W - 12, y + 8, d, POLICE_13, TXT, 255, DROITE);
        zone(4, y, W - 8, H_LIGNE - 3, B_LISTE + (i - premier), Z_GLISSE);
    }
    sans_decoupe();
    // shortcut: what there is to listen to now
    bool apq = tc_appui && tc_z.id == B_QUOI;
    rect(0, 220, W, 20, PAN);
    if (apq) rect(0, 221, CX, 19, melange(PAN, TXT, 40));
    rect(0, 220, W, 1, LIGNE);
    rect(CX, 223, 1, 14, LIGNE);
    texte(CX / 2, 223, "Quoi écouter  ›", POLICE_11, CYAN, 255, CENTRE);
    zone(0, 216, CX, 24, B_QUOI);
    bool apc = tc_appui && tc_z.id == B_CARTE_OUVRIR;
    if (apc) rect(CX + 1, 221, CX - 1, 19, melange(PAN, TXT, 40));
    texte(CX + CX / 2, 223, "Carte du monde  ›", POLICE_11, CYAN, 255, CENTRE);
    zone(CX, 216, CX, 24, B_CARTE_OUVRIR);
}

static void choix_liste()
{
    static const char *N[3] = { "Proches", "KiwiSDR", "VHF/UHF" };
    static const int ID[3] = { B_LISTE_PROCHES, B_LISTE_HF, B_LISTE_VHF };
    int x = 34;
    for (int i = 0; i < 3; i++) {
        int l = largeur_texte(N[i], POLICE_11) + 14;
        bool on = i == 0 ? liste_proches : (!liste_proches && (i == 2) == liste_vhf);
        rect_arrondi(x, 4, l, 19, 9, on ? BLEU : PAN);
        if (!on) contour_arrondi(x, 4, l, 19, 9, 1, LIGNE);
        texte(x + l / 2, 7, N[i], POLICE_11, on ? SOMBRE : TXT, 255, CENTRE);
        zone(x, 0, l, 26, ID[i]);
        x += l + 3;
    }
    photo_x = x + 3;                    // photo button after the tabs
}

// foot of the receiver lists: one or two shortcuts
static void pied_liste(const char *gauche, int id_g, const char *droite, int id_d)
{
    rect(0, 220, W, 20, PAN);
    rect(0, 220, W, 1, LIGNE);
    if (gauche) {
        if (tc_appui && tc_z.id == id_g) rect(0, 221, CX, 19, melange(PAN, TXT, 40));
        if (tc_appui && tc_z.id == id_d) rect(CX + 1, 221, CX - 1, 19, melange(PAN, TXT, 40));
        rect(CX, 223, 1, 14, LIGNE);
        texte(CX / 2, 223, tronquer(gauche, POLICE_11, CX - 8), POLICE_11, CYAN, 255, CENTRE);
        zone(0, 216, CX, 24, id_g);
        texte(CX + CX / 2, 223, droite, POLICE_11, CYAN, 255, CENTRE);
        zone(CX, 216, CX, 24, id_d);
    } else {
        if (tc_appui && tc_z.id == id_d) rect(0, 221, W, 19, melange(PAN, TXT, 40));
        texte(CX, 223, droite, POLICE_11, CYAN, 255, CENTRE);
        zone(0, 216, W, 24, id_d);
    }
}

static void liste_vhf_dessin(bool charge)
{
    texte(8, 34, "OpenWebRX · receiverbook.de · triés par distance", POLICE_11, TXT2);
    decoupe(0, Y_LISTE, W, 220);
    int max_dec = nvue_vhf * H_LIGNE - (220 - Y_LISTE) + 4;
    if (max_dec < 0) max_dec = 0;
    if (!tc_appui || tc_z.id < B_LISTE || tc_z.id >= B_LISTE + 40) {
        liste_dec += liste_v;
        liste_v *= 0.9f;
        if (fabsf(liste_v) < 0.2f) liste_v = 0;
    }
    if (liste_dec < 0) { liste_dec = 0; liste_v = 0; }
    if (liste_dec > max_dec) { liste_dec = (float)max_dec; liste_v = 0; }
    int premier = (int)(liste_dec / H_LIGNE);
    for (int i = premier; i < nvue_vhf && i < premier + 8; i++) {
        const owl::RecepteurVHF *r = vue_vhf[i];
        int y = Y_LISTE + i * H_LIGNE - (int)liste_dec;
        bool ap = tc_appui && !tc_glisse && tc_z.id == B_LISTE + (i - premier);
        bool courant = cfg::R.proto == cfg::OWRX && strstr(r->url, cfg::R.hote) != nullptr;
        rect_arrondi(4, y, W - 8, H_LIGNE - 3, 6, ap ? melange(PAN, TXT, 40) : PAN);
        if (courant) contour_arrondi(4, y, W - 8, H_LIGNE - 3, 6, 1.2f, BLEU);
        disque(14, y + 14, 4, CYAN);
        texte(24, y + 2, tronquer(r->nom, POLICE_13, 310), POLICE_13, TXT);
        char l2[64];
        const char *b = r->bandes == 3 ? "VHF · UHF" : (r->bandes & 2 ? "UHF" : "VHF");
        if (r->km < 65000) snprintf(l2, sizeof l2, "%s · %u km", b, r->km);
        else snprintf(l2, sizeof l2, "%s", b);
        texte(24, y + 16, l2, POLICE_11, TXT2);
        zone(4, y, W - 8, H_LIGNE - 3, B_LISTE + (i - premier), Z_GLISSE);
    }
    sans_decoupe();
    pied_liste(nullptr, 0, "Carte du monde  ›", B_CARTE_OUVRIR);
    if (nvue_vhf == 0) {
        const char *t1 = charge ? "Chargement de la liste VHF/UHF…" : (plat_wifi_etat() != WIFI_OK ? "Pas de connexion Internet" : "Liste VHF/UHF vide");
        const char *t2 = charge ? "receiverbook.de, quelques secondes" : "Touche la flèche en haut à droite";
        texte(CX, 110, t1, POLICE_16, TXT, 255, CENTRE);
        texte(CX, 134, t2, POLICE_11, TXT2, 255, CENTRE);
    }
}


static void loupe_icone(int cx, int cy, uint16_t c)   // small magnifier
{
    arc(cx - 2, cy - 2, 5, 1.6f, 0, 6.3f, c);
    trait(cx + 2, cy + 2, cx + 6, cy + 6, 2.0f, c);
}

// ---- search in the KiwiSDR receivers + address typed by hand ----
// Minimal keyboard (digits, letters, . - : space); the list is filtered at each key (name, place, address,
// all regions, several words = all present). An address (host or host:port) connects directly
// and is added to the own receivers (star) if there is a free place. Nothing in internal memory: the view is in PSRAM.
enum { B_RECH_OUVRIR = 850, B_RECH_CHAMP, B_RECH_MASQUER, B_RECH_ESPACE, B_RECH_ADRESSE, B_RECH_EFFACER, B_RECH_GAUCHE, B_RECH_DROITE, B_RECH_TOUCHE = 860 };
static const char RECH_CLAV[40 + 1] = "1234567890AZERTYUIOPQSDFGHJKLMWXCVBN.-:\b";
static const srv::Serveur **rech_vue = nullptr;
static int rech_n = 0;
static uint32_t t_rech = 0;
static PS_TAB(char, rech_vu, [64]);
static const int RECH_KB_Y = 118;

static bool rech_adresse()                       // the text looks like an address (dot, no space)
{
    int l = (int)strlen(rech_txt);
    return l >= 4 && strchr(rech_txt, '.') && !strchr(rech_txt, ' ') && rech_txt[0] != '.' && rech_txt[l - 1] != '.';
}

static void rech_maj()
{
    if (!rech_vue) rech_vue = (const srv::Serveur **)plat_malloc_ps(sizeof(void *) * (srv::MAX_PUBLICS + srv::MAX_PERSO));
    if (!rech_vue) { rech_n = 0; return; }
    if (!strcmp(rech_vu, rech_txt) && t_ms - t_rech < 2000) return;
    if (strcmp(rech_vu, rech_txt)) { liste_dec = 0; liste_v = 0; }
    snprintf(rech_vu, sizeof rech_vu, "%s", rech_txt);
    t_rech = t_ms;
    rech_n = rech_txt[0] ? srv::chercher(rech_txt, rech_vue, srv::MAX_PUBLICS + srv::MAX_PERSO) : 0;
}

// small shared text editor (search, favourite name): cursor where you touch, insertion,
// deletion before the cursor, arrows; the text scrolls to keep the cursor visible. UTF-8 respected.
struct Editeur { char *t; int cap; int cur; int debut; int x0; };
static Editeur ed_rech = { nullptr, 0, 0, 0, 0 }, ed_sai = { nullptr, 0, 0, 0, 0 };
static bool ed_suite(char c) { return ((uint8_t)c & 0xC0) == 0x80; }
static void ed_fin(Editeur &e) { e.cur = (int)strlen(e.t); }
static void ed_gauche(Editeur &e) { if (e.cur > 0) { e.cur--; while (e.cur > 0 && ed_suite(e.t[e.cur])) e.cur--; } }
static void ed_droite(Editeur &e) { int l = (int)strlen(e.t); if (e.cur < l) { e.cur++; while (e.cur < l && ed_suite(e.t[e.cur])) e.cur++; } }
static void ed_inserer(Editeur &e, char c)
{
    int l = (int)strlen(e.t);
    if (e.cur > l) e.cur = l;
    if (l >= e.cap - 1) return;
    memmove(e.t + e.cur + 1, e.t + e.cur, l - e.cur + 1);
    e.t[e.cur++] = c;
}
static void ed_effacer(Editeur &e)                    // the character before the cursor
{
    int l = (int)strlen(e.t);
    if (e.cur > l) e.cur = l;
    if (!e.cur) return;
    int a = e.cur;
    ed_gauche(e);
    memmove(e.t + e.cur, e.t + a, l - a + 1);
}
static void ed_vider(Editeur &e) { e.t[0] = 0; e.cur = 0; e.debut = 0; }
static int ed_largeur(const char *t, int a, int b)    // width of t[a..b)
{
    char m[72];
    int n = b - a;
    if (n <= 0) return 0;
    if (n > (int)sizeof m - 1) n = sizeof m - 1;
    memcpy(m, t + a, n); m[n] = 0;
    tr::brut++;
    int l = largeur_texte(m, POLICE_13);
    tr::brut--;
    return l;
}
// draws the text in the field (x, y, width l) with the cursor; actif: blinking cursor
static void ed_dessin(Editeur &e, int x, int y, int l, bool actif, uint16_t c)
{
    int n = (int)strlen(e.t);
    if (e.cur > n) e.cur = n;
    if (e.debut > e.cur) e.debut = e.cur;
    while (e.debut < e.cur && ed_largeur(e.t, e.debut, e.cur) > l - 4) { e.debut++; while (e.debut < n && ed_suite(e.t[e.debut])) e.debut++; }
    if (e.debut > 0 && ed_largeur(e.t, e.debut, n) < l - 30) { e.debut = 0; while (ed_largeur(e.t, e.debut, e.cur) > l - 4) { e.debut++; while (e.debut < n && ed_suite(e.t[e.debut])) e.debut++; } }
    e.x0 = x;
    char m[72];
    int k = 0;
    for (int i = e.debut; i < n && k < (int)sizeof m - 1; i++) m[k++] = e.t[i];
    m[k] = 0;
    while (k > 0 && ed_largeur(m, 0, k) > l) { k--; while (k > 0 && ed_suite(m[k])) k--; m[k] = 0; }
    tr::brut++;
    texte(x, y, m, POLICE_13, c);
    tr::brut--;
    if (actif && (t_ms / 450) % 2 == 0) rect(x + ed_largeur(e.t, e.debut, e.cur), y + 1, 2, 14, CYAN);
}
// touch in the field: the cursor goes between the two characters nearest to the finger
static void ed_toucher(Editeur &e, int x)
{
    int n = (int)strlen(e.t), best = e.debut, d = 9999;
    for (int i = e.debut; i <= n; i++) {
        if (i < n && ed_suite(e.t[i])) continue;
        int dx = abs(e.x0 + ed_largeur(e.t, e.debut, i) - x);
        if (dx < d) { d = dx; best = i; }
        if (e.x0 + ed_largeur(e.t, e.debut, i) > x + 20) break;
    }
    e.cur = best;
}
// ◀ ▶ keys drawn (the arrows are not in the fonts)
static void bouton_fleche(int x, int y, int l, int h, bool droite, int id)
{
    bouton(x, y, l, h, "", id, 0, POLICE_11, Z_APPUI);
    float cx = x + l / 2.0f, cy = y + h / 2.0f;
    if (droite) triangle(cx - 4, cy - 6, cx - 4, cy + 6, cx + 6, cy, TXT);
    else triangle(cx + 4, cy - 6, cx + 4, cy + 6, cx - 6, cy, TXT);
}

static void rech_ouvrir() { ed_rech.t = rech_txt; ed_rech.cap = sizeof rech_txt; ed_fin(ed_rech); rech_on = true; rech_kb = true; liste_dec = 0; liste_v = 0; snprintf(rech_vu, sizeof rech_vu, "\x01"); }

static void rech_touche(int k)
{
    char c = RECH_CLAV[k];
    if (!ed_rech.t) { ed_rech.t = rech_txt; ed_rech.cap = sizeof rech_txt; ed_fin(ed_rech); }
    if (c == '\b') { ed_effacer(ed_rech); return; }
    if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');       // addresses and search in lower case
    ed_inserer(ed_rech, c);
}

static void rech_connecter_adresse()
{
    char hote[64];
    uint16_t port = 8073;
    if (!rech_adresse() || !srv::analyser_adresse(rech_txt, hote, sizeof hote, &port)) { message("Adresse non comprise (ex. : kiwi.exemple.fr:8073)"); return; }
    bool connu = false;
    for (int i = 0; i < srv::nb_perso() && !connu; i++) connu = !strcmp(srv::perso(i)->hote, hote) && srv::perso(i)->port == port;
    if (!connu) {
        if (srv::ajouter_perso(hote, rech_txt, "")) message("Ajouté à tes récepteurs (étoile)");
        else message("Liste perso pleine : connexion sans l'ajouter");
    }
    connecter(hote, port, "", hote);
    rech_on = false;
    aller(E_RADIO);
}

// the 40 keys of the minimal keyboard (receiver search, favourite name)
static void clavier_touches(int y0, int idbase, bool maj)
{
    for (int k = 0; k < 40; k++) {
        int r = k / 10, c = k % 10;
        int x = 2 + c * (W - 4) / 10, l = (W - 4) / 10 - 2, y = y0 + r * 24;
        bool at = tc_appui && tc_z.id == idbase + k;
        rect_arrondi(x, y, l, 22, 4, at ? melange(BTN, TXT, 70) : BTN);
        char ch = RECH_CLAV[k];
        if (ch == '\b') {                                // erase the last character
            triangle(x + 9, y + 11, x + 16, y + 5, x + 16, y + 17, TXT);
            rect(x + 16, y + 7, 12, 9, TXT);
        } else {
            char t[2] = { (!maj && ch >= 'A' && ch <= 'Z') ? (char)(ch - 'A' + 'a') : ch, 0 };
            texte(x + l / 2, y + 3, t, POLICE_13, ch >= '0' && ch <= '9' ? CYAN : TXT, 255, CENTRE);
        }
        zone(x - 1, y - 1, l + 2, 24, idbase + k, Z_APPUI | (ch == '\b' ? Z_LONG : 0));   // on contact; delete, long press = all
    }
}

static void rech_dessin()
{
    rech_maj();
    // header: back (closes the search) + input field
    rect(0, 0, W, 26, PAN);
    rect(0, 26, W, 1, LIGNE);
    bool ap = tc_appui && tc_z.id == B_RETOUR;
    rect_arrondi(5, 3, 26, 20, 4, ap ? melange(BTN, TXT, 60) : BTN);
    chevron_retour(15, 8, TXT);
    zone(0, 0, 40, 26, B_RETOUR);
    int xc = 38, lc = W - 38 - 70;
    rect_arrondi(xc, 3, lc, 20, 5, NOIR);
    contour_arrondi(xc, 3, lc, 20, 5, 1, rech_kb ? CYAN : LIGNE);
    loupe_icone(xc + 10, 13, TXT2);
    if (!ed_rech.t) { ed_rech.t = rech_txt; ed_rech.cap = sizeof rech_txt; ed_fin(ed_rech); }
    if (rech_txt[0]) ed_dessin(ed_rech, xc + 20, 5, lc - 46, rech_kb, TXT);   // cursor where you touch
    else {
        texte(xc + 20, 6, "Nom, lieu ou adresse", POLICE_11, TXT2);
        ed_rech.x0 = xc + 20; ed_rech.cur = 0; ed_rech.debut = 0;
    }
    zone(xc, 0, lc - 22, 26, B_RECH_CHAMP, Z_APPUI);
    if (rech_txt[0]) {                                   // erase all
        bool ae = tc_appui && tc_z.id == B_RECH_EFFACER;
        disque(xc + lc - 11, 13, 7, ae ? TXT : TXT2);
        trait(xc + lc - 14, 10, xc + lc - 8, 16, 1.4f, NOIR);
        trait(xc + lc - 8, 10, xc + lc - 14, 16, 1.4f, NOIR);
        zone(xc + lc - 22, 0, 22, 26, B_RECH_EFFACER);
    }
    photo_x = xc + lc + 6;
    char nb[16];
    if (rech_txt[0]) { snprintf(nb, sizeof nb, "%d", rech_n); texte(W - 6, 7, nb, POLICE_11, TXT2, 255, DROITE); }

    // results
    int bas = rech_kb ? RECH_KB_Y - 2 : 220;
    int y0 = 30;
    bool adr = rech_adresse();
    if (adr) {                                           // an address: connect directly
        bool aa = tc_appui && tc_z.id == B_RECH_ADRESSE;
        rect_arrondi(4, y0, W - 8, 22, 6, aa ? melange(BLEU, TXT, 60) : BLEU);
        char t[96];
        snprintf(t, sizeof t, "Se connecter à %s  ›", rech_txt);
        texte(CX, y0 + 4, tronquer(t, POLICE_13, W - 20), POLICE_13, SOMBRE, 255, CENTRE);
        zone(4, y0, W - 8, 22, B_RECH_ADRESSE);
        y0 += 26;
    }
    decoupe(0, y0, W, bas);
    int max_dec = rech_n * H_LIGNE - (bas - y0) + 4;
    if (max_dec < 0) max_dec = 0;
    if (!tc_appui || tc_z.id < B_LISTE || tc_z.id >= B_LISTE + 40) {
        liste_dec += liste_v;
        liste_v *= 0.9f;
        if (fabsf(liste_v) < 0.2f) liste_v = 0;
    }
    if (liste_dec < 0) { liste_dec = 0; liste_v = 0; }
    if (liste_dec > max_dec) { liste_dec = (float)max_dec; liste_v = 0; }
    int premier = (int)(liste_dec / H_LIGNE);
    for (int i = premier; i < rech_n && i < premier + 8; i++) {
        const srv::Serveur *s = rech_vue[i];
        int y = y0 + i * H_LIGNE - (int)liste_dec;
        bool plein = s->umax && s->users >= s->umax;
        bool ap2 = tc_appui && !tc_glisse && tc_z.id == B_LISTE + (i - premier);
        rect_arrondi(4, y, W - 8, H_LIGNE - 3, 6, ap2 ? melange(PAN, TXT, 40) : PAN);
        uint16_t c = s->perso ? CYAN : (plein ? ROUGE : (s->umax && s->users + 1 >= s->umax ? JAUNE : VERT));
        disque(14, y + 14, 4, c, plein ? 140 : 255);
        texte(24, y + 2, tronquer(s->nom, POLICE_13, 300), POLICE_13, plein ? TXT2 : TXT);
        char l2[80];
        if (s->perso) snprintf(l2, sizeof l2, "%s:%u", s->hote, s->port);
        else if (s->km < 65000) snprintf(l2, sizeof l2, "%s · %u km", s->lieu, s->km);
        else snprintf(l2, sizeof l2, "%s", s->lieu);
        texte(24, y + 16, tronquer(l2, POLICE_11, 300), POLICE_11, TXT2);
        if (!s->perso && s->umax) {
            char u[12];
            snprintf(u, sizeof u, "%u/%u", s->users, s->umax);
            texte(W - 12, y + 7, plein ? "plein" : u, POLICE_13, plein ? ROUGE : TXT, 255, DROITE);
        }
        zone(4, y, W - 8, H_LIGNE - 3, B_LISTE + (i - premier), Z_GLISSE);
    }
    sans_decoupe();
    (void)premier;
    if (!rech_n) {
        const char *t = !rech_txt[0] ? "Tape un nom, une ville, un pays ou une adresse"
                      : (adr ? "Pas dans la liste : touche la ligne bleue pour t'y connecter" : "Aucun récepteur trouvé");
        texte(CX, y0 + (bas - y0) / 2 - 8, t, POLICE_11, TXT2, 255, CENTRE);
    }

    // keyboard
    if (rech_kb) {
        rect(0, RECH_KB_Y - 2, W, 240 - RECH_KB_Y + 2, PAN);
        rect(0, RECH_KB_Y - 2, W, 1, LIGNE);
        clavier_touches(RECH_KB_Y, B_RECH_TOUCHE, true);
        int y = RECH_KB_Y + 96;
        bouton(2, y, 62, 22, "Masquer", B_RECH_MASQUER, 0, POLICE_11);
        bouton_fleche(66, y, 44, 22, false, B_RECH_GAUCHE);
        bouton(112, y, 140, 22, "Espace", B_RECH_ESPACE, 0, POLICE_11, Z_APPUI);
        bouton_fleche(254, y, 44, 22, true, B_RECH_DROITE);
        bouton(302, y, W - 304, 22, "Connecter", B_RECH_ADRESSE, adr ? 1 : 0, POLICE_11);
    } else {
        pied_liste("Clavier  ›", B_RECH_CHAMP, "Fermer la recherche", B_RETOUR);
    }
}

// ---- rename a favourite when adding it: "Rename? Yes / No", then the keyboard ----
enum { B_SAI_FOND = 900, B_SAI_OUI, B_SAI_NON, B_SAI_OK, B_SAI_MAJ, B_SAI_ESPACE, B_SAI_ANNULER, B_SAI_GAUCHE, B_SAI_DROITE, B_SAI_CHAMP, B_SAI_TOUCHE = 910 };
static int sai_etape = 0;                 // 0: closed; 1: question; 2: keyboard
static int sai_fav = -1;                  // favourite to rename
static bool sai_maj = true;
static PS_TAB(char, sai_txt, [48]);
static void sai_ouvrir_fav(int i)
{
    if (i < 0 || i >= nfav) return;
    sai_fav = i;
    snprintf(sai_txt, sizeof sai_txt, "%s", favs[i].nom[0] ? favs[i].nom : favs[i].hote);
    ed_sai.t = sai_txt; ed_sai.cap = sizeof sai_txt; ed_fin(ed_sai); ed_sai.debut = 0;
    sai_etape = 1;
    sai_maj = true;
}
static void sai_valider()
{
    if (sai_fav >= 0 && sai_fav < nfav && sai_txt[0]) {
        snprintf(favs[sai_fav].nom, sizeof favs[sai_fav].nom, "%s", sai_txt);
        fav_sauver();
        message("Favori renommé");
    }
    sai_etape = 0;
    sai_fav = -1;
}
static void sai_touche(int k)
{
    char c = RECH_CLAV[k];
    if (c == '\b') { ed_effacer(ed_sai); return; }
    if (!sai_maj && c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    bool premier = ed_sai.cur == 0;
    ed_inserer(ed_sai, c);
    if (sai_maj && premier) sai_maj = false;          // capital for the 1st letter only
}
static void sai_dessin()
{
    if (!sai_etape) return;
    rect(0, 0, W, 240, NOIR, 170);
    zone(0, 0, W, 240, B_SAI_FOND);
    if (sai_etape == 1) {
        int x = 60, y = 62, l = W - 120, h = 116;
        rect_arrondi(x, y, l, h, 10, PAN);
        contour_arrondi(x, y, l, h, 10, 1, CYAN);
        texte(CX, y + 12, "Renommer ce favori ?", POLICE_16, TXT, 255, CENTRE);
        texte(CX, y + 40, tronquer(sai_txt, POLICE_13, l - 20), POLICE_13, AMBRE, 255, CENTRE);
        bouton(x + 16, y + h - 42, l / 2 - 24, 30, "Oui", B_SAI_OUI, 1);
        bouton(x + l / 2 + 8, y + h - 42, l / 2 - 24, 30, "Non", B_SAI_NON);
        return;
    }
    // keyboard: header with Cancel and the field
    rect(0, 0, W, 26, PAN);
    rect(0, 26, W, 1, LIGNE);
    bool ap = tc_appui && tc_z.id == B_SAI_ANNULER;
    rect_arrondi(5, 3, 26, 20, 4, ap ? melange(BTN, TXT, 60) : BTN);
    chevron_retour(15, 8, TXT);
    zone(0, 0, 40, 26, B_SAI_ANNULER);
    int xc = 38, lc = W - 38 - 70;                  // room left for the photo button
    rect_arrondi(xc, 3, lc, 20, 5, NOIR);
    contour_arrondi(xc, 3, lc, 20, 5, 1, CYAN);
    ed_dessin(ed_sai, xc + 6, 5, lc - 14, true, TXT);     // real editor (cursor where you touch)
    zone(xc, 0, lc, 26, B_SAI_CHAMP, Z_APPUI);
    rect(0, 27, W, RECH_KB_Y - 29, FOND);
    texte(CX, 44, "Nom du favori", POLICE_13, TXT2, 255, CENTRE);
    texte(CX, 66, "Touche le nom pour placer le curseur · flèches pour le déplacer", POLICE_11, TXT2, 255, CENTRE);
    texte(CX, 84, "Appui long sur la touche effacer : tout effacer · OK pour valider", POLICE_11, TXT2, 255, CENTRE);
    rect(0, RECH_KB_Y - 2, W, 240 - RECH_KB_Y + 2, PAN);
    clavier_touches(RECH_KB_Y, B_SAI_TOUCHE, sai_maj);
    int y = RECH_KB_Y + 96;
    bouton(2, y, 62, 22, sai_maj ? "MAJ" : "maj", B_SAI_MAJ, sai_maj ? 3 : 0, POLICE_11, Z_APPUI);
    bouton_fleche(66, y, 44, 22, false, B_SAI_GAUCHE);
    bouton(112, y, 140, 22, "Espace", B_SAI_ESPACE, 0, POLICE_11, Z_APPUI);
    bouton_fleche(254, y, 44, 22, true, B_SAI_DROITE);
    bouton(302, y, W - 304, 22, "OK", B_SAI_OK, sai_txt[0] ? 1 : 0, POLICE_11);
}
static int sai_x = 0;
static bool sai_action(int id)            // true: the touch is for the input window
{
    if (!sai_etape) return false;
    if (id == B_SAI_OUI) { sai_etape = 2; sai_maj = sai_txt[0] == 0; toast_t0 = 0; return true; }
    if (id == B_SAI_NON || id == B_SAI_ANNULER) { sai_etape = 0; sai_fav = -1; return true; }
    if (id == B_SAI_OK) { sai_valider(); return true; }
    if (id == B_SAI_CHAMP) { ed_toucher(ed_sai, sai_x); return true; }
    if (id == B_SAI_MAJ) { sai_maj = !sai_maj; return true; }
    if (id == B_SAI_ESPACE) { if (ed_sai.cur > 0 && sai_txt[ed_sai.cur - 1] != ' ' && sai_txt[ed_sai.cur] != ' ') ed_inserer(ed_sai, ' '); return true; }
    if (id == B_SAI_GAUCHE) { ed_gauche(ed_sai); return true; }
    if (id == B_SAI_DROITE) { ed_droite(ed_sai); return true; }
    if (id >= B_SAI_TOUCHE && id < B_SAI_TOUCHE + 40) { sai_touche(id - B_SAI_TOUCHE); return true; }
    return true;                          // background: nothing
}

static void ecran_recepteurs()
{
    rect(0, 0, W, 240, FOND);
    if (rech_on) { rech_dessin(); return; }
    if (t_ms - t_vue > 700) maj_vue();
    entete("");
    choix_liste();
    bool charge = liste_proches ? (plat_liste_en_cours() || plat_vhf_liste_en_cours() || plat_fm_liste_en_cours())
                : (liste_vhf ? plat_vhf_liste_en_cours() : plat_liste_en_cours());
    // refresh button (circular arrow)
    bool ap = tc_appui && tc_z.id == B_ACTUALISER;
    rect_arrondi(W - 34, 3, 28, 20, 4, ap ? melange(BTN, TXT, 60) : BTN);
    float a0 = charge ? t_ms / 150.0f : 0;
    arc(W - 20, 13, 6, 1.6f, a0 + 0.5f, a0 + 5.6f, charge ? CYAN : TXT);
    triangle(W - 20 + 6 * cosf(a0 + 0.5f) + 3, 13 + 6 * sinf(a0 + 0.5f), W - 20 + 6 * cosf(a0 + 0.5f) - 3,
             13 + 6 * sinf(a0 + 0.5f), W - 20 + 6 * cosf(a0 + 0.5f), 13 + 6 * sinf(a0 + 0.5f) - 4, charge ? CYAN : TXT);
    zone(W - 40, 0, 40, 26, B_ACTUALISER);
    if (!liste_vhf) {                                   // magnifier = search (KiwiSDR) and address by hand
        bool ar = tc_appui && tc_z.id == B_RECH_OUVRIR;
        rect_arrondi(W - 66, 3, 28, 20, 4, ar ? melange(BTN, TXT, 60) : BTN);
        loupe_icone(W - 52, 13, CYAN);
        zone(W - 70, 0, 30, 26, B_RECH_OUVRIR);
    }
    if (liste_proches) { proches_dessin(); return; }
    // the text stops before the photo button (place after the tabs)
    texte(W - 72, 7, tronquer(liste_vhf ? owl::etat_liste() : srv::etat_liste(), POLICE_11, W - 72 - (photo_x + PHOTO_L + 6)), POLICE_11, TXT2, 255, DROITE);
    if (liste_vhf) { liste_vhf_dessin(charge); return; }

    // regions
    int x = 4;
    for (int r = 0; r < srv::NB_REGIONS; r++) {
        const char *n = srv::nom_region(r);
        bool perso = r == srv::PERSO;
        int l = perso ? 24 : largeur_texte(n, POLICE_11) + 10;
        bool on = r == region;
        rect_arrondi(x, 31, l, 18, 9, on ? BLEU : PAN);
        if (!on) contour_arrondi(x, 31, l, 18, 9, 1, LIGNE);
        if (perso) etoile(x + l / 2.0f, 40, 6, on ? SOMBRE : AMBRE, true);
        else texte(x + l / 2, 33, n, POLICE_11, on ? SOMBRE : TXT, 255, CENTRE);
        zone(x, 29, l, 22, B_REGION + r);
        x += l + 3;
    }

    // list
    decoupe(0, Y_LISTE, W, 220);
    int max_dec = nvue * H_LIGNE - (220 - Y_LISTE) + 4;
    if (max_dec < 0) max_dec = 0;
    if (!tc_appui || tc_z.id < B_LISTE || tc_z.id >= B_LISTE + 40) {
        liste_dec += liste_v;
        liste_v *= 0.9f;
        if (fabsf(liste_v) < 0.2f) liste_v = 0;
    }
    if (liste_dec < 0) { liste_dec = 0; liste_v = 0; }
    if (liste_dec > max_dec) { liste_dec = (float)max_dec; liste_v = 0; }
    int premier = (int)(liste_dec / H_LIGNE);
    for (int i = premier; i < nvue && i < premier + 8; i++) {
        const srv::Serveur *s = vue[i];
        int y = Y_LISTE + i * H_LIGNE - (int)liste_dec;
        bool plein = s->umax && s->users >= s->umax;
        bool ap2 = tc_appui && !tc_glisse && tc_z.id == B_LISTE + (i - premier);
        bool courant = !strcmp(s->hote, cfg::R.hote) && s->port == cfg::R.port;
        rect_arrondi(4, y, W - 8, H_LIGNE - 3, 6, ap2 ? melange(PAN, TXT, 40) : PAN);
        if (courant) contour_arrondi(4, y, W - 8, H_LIGNE - 3, 6, 1.2f, BLEU);
        uint16_t c = plein ? ROUGE : (s->umax && s->users + 1 >= s->umax ? JAUNE : VERT);
        if (s->perso) c = CYAN;
        disque(14, y + 14, 4, c, plein ? 140 : 255);
        texte(24, y + 2, tronquer(s->nom, POLICE_13, 300), POLICE_13, plein ? TXT2 : TXT);
        char l2[80];
        if (s->perso) snprintf(l2, sizeof l2, "%s:%u", s->hote, s->port);
        else if (s->km < 65000) snprintf(l2, sizeof l2, "%s · %u km", s->lieu, s->km);
        else snprintf(l2, sizeof l2, "%s", s->lieu);
        texte(24, y + 16, tronquer(l2, POLICE_11, 390), POLICE_11, TXT2);
        if (!s->perso && s->umax) {
            char u[12];
            snprintf(u, sizeof u, "%u/%u", s->users, s->umax);
            texte(W - 12, y + 7, plein ? "plein" : u, POLICE_13, plein ? ROUGE : TXT, 255, DROITE);
        }
        zone(4, y, W - 8, H_LIGNE - 3, B_LISTE + (i - premier), Z_GLISSE | Z_LONG);
    }
    sans_decoupe();
    pied_liste("Meilleur récepteur  ›", B_MEILLEUR, "Carte du monde  ›", B_CARTE_OUVRIR);
    if (nvue == 0) {
        const char *t1, *t2;
        if (region == srv::PERSO) { t1 = "Aucun récepteur perso"; t2 = "Ajoute-les depuis le portail web (menu WiFi)"; }
        else if (charge) { t1 = "Chargement de la liste…"; t2 = "Quelques secondes"; }
        else if (plat_wifi_etat() != WIFI_OK) { t1 = "Pas de connexion Internet"; t2 = "Configure le WiFi d'abord"; }
        else { t1 = "Liste vide"; t2 = "Touche la flèche en haut à droite"; }
        texte(CX, 110, t1, POLICE_16, TXT, 255, CENTRE);
        texte(CX, 134, t2, POLICE_11, TXT2, 255, CENTRE);
        // the reason for a failure (each site tried); a new try is made automatically
        const char *r = srv::etat_liste();
        if (!charge && region != srv::PERSO && r && (strstr(r, " : ") || strstr(r, "Échec"))) {
            char a[200];
            snprintf(a, sizeof a, "%s", r);
            char *p2 = strstr(a, " ; ");
            if (p2) *p2 = 0;
            texte(CX, 156, tronquer(a, POLICE_11, 390), POLICE_11, AMBRE, 255, CENTRE);
            if (p2) texte(CX, 170, tronquer(p2 + 3, POLICE_11, 390), POLICE_11, AMBRE, 255, CENTRE);
            texte(CX, 188, "Nouvel essai automatique dans 30 s (3 fois)", POLICE_11, TXT2, 255, CENTRE);
        }
    }
}

// ============================ FM RADIO (FM-DX network) =========================
static const fml::ServeurFM **vue_fm = nullptr;  // [MAX_FM] in PSRAM
static int nvue_fm = 0;
static uint32_t t_vue_fm = 0;
static float glisse_mhz = 0;

static void maj_vue_fm()
{
    nvue_fm = fml::chercher("", vue_fm, fml::MAX_FM);
    t_vue_fm = t_ms;
}

static void fm_pas(int sens)
{
    fm::Info i;
    fm::info(&i);
    if (!fm::actif() || i.mhz <= 0) return;
    float f = roundf(i.mhz * 10) / 10 + sens * 0.1f;
    if (f < 64) f = 64;
    if (f > 108) f = 108;
    fm::accorder(f);
}

// ============================ FM autoscan (FM-DX server) ====================
// No waterfall: step by 0.1 MHz, wait for the server to confirm the frequency and
// send new measurements, and keep the frequency if the signal clearly exceeds the noise.
// If the next frequency is even stronger, climb up to the top before stopping.
static int fs_vitesse = 1, fs_phase = 0;             // phase: 0 next step, 1 measurement, 2 listening
static float fs_f = 0, fs_sig = -99, fs_bruit = 0;
static float fs_cand = 0, fs_cand_sig = -99;          // best frequency of the station being climbed
static bool fs_sauter = false;                       // starting from a station: skip it first
static uint32_t fs_t = 0, fs_t_conf = 0, fs_maj0 = 0;
static int fs_refus = 0;
struct FmTrouvee { float mhz; float sig; char ps[10]; };
static const int MAX_FMT = 80;
static PS_TAB(FmTrouvee, fmt, [MAX_FMT]);
static int nfmt = 0;
static char fmt_serveur[100] = "";

static float fs_seuil() { static const float S[3] = { 20, 13, 7 }; return S[sc_sensibilite % 3]; }
static uint32_t fs_mesure_ms() { static const uint32_t V[4] = { 350, 220, 120, 60 }; return V[(fs_vitesse - 1) & 3]; }
static uint32_t fs_mesures() { return fs_vitesse <= 2 ? 2 : 1; }   // new status messages to wait for after the change

static void fs_arreter(const char *pourquoi = nullptr)
{
    if (!fs_sens) return;
    fs_sens = 0;
    if (pourquoi) message(pourquoi);
}

static void fs_noter(float mhz, float sig, const char *ps)
{
    for (int i = 0; i < nfmt; i++)
        if (fabsf(fmt[i].mhz - mhz) < 0.05f) {
            if (sig > fmt[i].sig) fmt[i].sig = sig;
            if (ps && ps[0]) snprintf(fmt[i].ps, sizeof fmt[i].ps, "%s", ps);
            return;
        }
    if (nfmt >= MAX_FMT) return;
    FmTrouvee &t = fmt[nfmt++];
    t.mhz = mhz;
    t.sig = sig;
    snprintf(t.ps, sizeof t.ps, "%s", ps ? ps : "");
    for (int i = nfmt - 1; i > 0 && fmt[i].mhz < fmt[i - 1].mhz; i--) { FmTrouvee x = fmt[i]; fmt[i] = fmt[i - 1]; fmt[i - 1] = x; }
}

static void fs_lancer(int sens)
{
    fm::Info i;
    fm::info(&i);
    if (!fm::actif() || i.etat != fm::ACTIF || i.mhz <= 0) { message("Connecte-toi d'abord à un serveur FM"); return; }
    if (strcmp(fmt_serveur, i.url)) { nfmt = 0; snprintf(fmt_serveur, sizeof fmt_serveur, "%s", i.url); }
    fs_sens = sens > 0 ? 1 : -1;
    fs_vitesse = 1;
    fs_phase = 0;
    fs_f = roundf(i.mhz * 10) / 10;
    fs_sauter = true;
    fs_cand = 0;
    fs_cand_sig = -99;                                  // otherwise a station weaker than the previous one would be skipped
    fs_bruit = 0;
    fs_refus = 0;
}

static void fs_appui(int sens)
{
    int d = sens > 0 ? 1 : -1;
    if (fs_sens != d) { fs_lancer(d); return; }
    if (++fs_vitesse > 4) fs_arreter();
}

static void fs_aller(float f)
{
    if (f > 108.05f) f = 87.5f;                          // end of band: start again from the other side
    if (f < 87.45f) f = 108.0f;
    fs_f = roundf(f * 10) / 10;
    fm::accorder(fs_f);
    fm::Info i;
    fm::info(&i);
    fs_maj0 = i.maj;
    fs_t = t_ms;
    fs_t_conf = 0;
    fs_sig = -99;
    fs_phase = 1;
}

static void fs_tic()
{
    if (!fs_sens) return;
    fm::Info i;
    fm::info(&i);
    if (!fm::actif() || i.etat != fm::ACTIF) { fs_arreter(); return; }
    switch (fs_phase) {
    case 0:
        fs_aller(fs_f + fs_sens * 0.1f);
        break;
    case 1: {
        // the server must confirm the frequency, then send at least two measurements
        if (!fs_t_conf) {
            if (fabsf(i.mhz_serveur - fs_f) < 0.03f) { fs_t_conf = t_ms; fs_maj0 = i.maj; fs_refus = 0; }
            else if (t_ms - fs_t > 2500) {
                if (++fs_refus >= 3) { fs_arreter("Ce serveur ne laisse pas changer la fréquence"); return; }
                fs_aller(fs_f);                          // ask again
            }
            break;
        }
        if (i.maj - fs_maj0 >= 1 && i.sig > fs_sig) fs_sig = i.sig;
        if (i.maj - fs_maj0 < fs_mesures() || t_ms - fs_t_conf < fs_mesure_ms()) break;
        // noise level: follows drops quickly, rises slowly
        if (fs_bruit == 0) fs_bruit = fs_sig < 20 ? fs_sig : 20;   // starting near a station: not taken as noise
        else if (fs_sig < fs_bruit) fs_bruit += (fs_sig - fs_bruit) * 0.5f;
        else fs_bruit += (fs_sig - fs_bruit) * 0.03f;
        bool fort = fs_sig >= fs_bruit + fs_seuil();
        if (fs_sauter) { if (!fort) fs_sauter = false; fs_phase = 0; break; }
        if (fort && fs_sig > fs_cand_sig) { fs_cand = fs_f; fs_cand_sig = fs_sig; fs_phase = 0; break; }   // climbing
        if (fs_cand > 0) {                               // the top is passed: back to the best frequency
            fs_f = fs_cand;
            fm::accorder(fs_cand);
            fs_noter(fs_cand, fs_cand_sig, nullptr);
            fs_cand = 0;
            fs_cand_sig = -99;
            fs_phase = 2;
            fs_t = t_ms;
            break;
        }
        fs_phase = 0;
        break;
    }
    case 2:                                              // listening for 5 s, the RDS name is noted
        if (t_ms - fs_t > 1500 && i.ps[0] && fabsf(i.mhz_serveur - fs_f) < 0.03f) fs_noter(fs_f, i.sig, i.ps);
        if (t_ms - fs_t >= SC_ECOUTE_MS) { fs_sauter = true; fs_phase = 0; }
        break;
    }
}

static void fs_dessin()
{
    if (!fs_sens) return;
    char t[64], l2[64];
    bool ec = fs_phase == 2;
    fm::Info i;
    fm::info(&i);
    if (ec) {
        int reste = (int)((SC_ECOUTE_MS - (t_ms - fs_t) + 999) / 1000);
        snprintf(t, sizeof t, "Station trouvée%s%s · reprise dans %d s", i.ps[0] ? " : " : "", i.ps, reste < 1 ? 1 : reste);
        snprintf(l2, sizeof l2, "Touche l'écran pour arrêter");
    } else {
        int pts = (t_ms / 350) % 4;
        snprintf(t, sizeof t, "Recherche %s · vitesse %d/4%.*s", fs_sens > 0 ? "▲" : "▼", fs_vitesse, pts, "...");
        snprintf(l2, sizeof l2, "%s", fs_vitesse < 4 ? "Même bouton : plus vite · ailleurs : arrêt" : "Touche l'écran pour arrêter");
    }
    uint16_t c = ec ? VERT : AMBRE;
    rect_arrondi(8, 106, W - 16, 40, 8, PAN);
    contour_arrondi(8, 108, W - 16, 38, 8, 1, c, 220);
    texte(CX, 111, tronquer(t, POLICE_13, W - 24), POLICE_13, c, 255, CENTRE);
    texte(CX, 129, l2, POLICE_11, TXT2, 255, CENTRE);
}

static void ecran_fm_trouvees()
{
    rect(0, 0, W, 240, FOND);
    char d[32];
    snprintf(d, sizeof d, "%d station%s", nfmt, nfmt > 1 ? "s" : "");
    entete("Stations trouvées", d, TXT2);
    decoupe(0, 30, W, 240);
    int h = 30, max_dec = (nfmt + 1) * h - (240 - 30) + 4;
    if (max_dec < 0) max_dec = 0;
    if (!tc_appui || tc_z.id < B_LISTE || tc_z.id >= B_LISTE + 40) {
        liste_dec += liste_v;
        liste_v *= 0.9f;
        if (fabsf(liste_v) < 0.2f) liste_v = 0;
    }
    if (liste_dec < 0) { liste_dec = 0; liste_v = 0; }
    if (liste_dec > max_dec) { liste_dec = (float)max_dec; liste_v = 0; }
    int premier = (int)(liste_dec / h);
    fm::Info i;
    fm::info(&i);
    for (int k = premier; k < nfmt && k < premier + 8; k++) {
        int y = 32 + k * h - (int)liste_dec;
        bool ap = tc_appui && !tc_glisse && tc_z.id == B_LISTE + (k - premier);
        bool cour = fabsf(i.mhz - fmt[k].mhz) < 0.05f;
        rect_arrondi(4, y, W - 8, h - 3, 6, ap ? melange(PAN, TXT, 40) : PAN);
        if (cour) contour_arrondi(4, y, W - 8, h - 3, 6, 1.2f, BLEU);
        char f[16];
        snprintf(f, sizeof f, "%.1f", fmt[k].mhz);
        for (char *q = f; *q; q++) if (*q == '.') *q = ',';
        texte(12, y + 5, f, POLICE_16, AMBRE);
        texte(90, y + 6, fmt[k].ps[0] ? fmt[k].ps : "(sans RDS)", POLICE_13, fmt[k].ps[0] ? TXT : TXT2);
        char sv[16];
        snprintf(sv, sizeof sv, "%.0f dBf", fmt[k].sig);
        texte(W - 12, y + 8, sv, POLICE_11, TXT2, 255, DROITE);
        zone(4, y, W - 8, h - 3, B_LISTE + (k - premier), Z_GLISSE);
    }
    int yb = 32 + nfmt * h - (int)liste_dec;
    if (nfmt) bouton(90, yb + 2, 140, 24, "Effacer la liste", B_FMT_EFFACER, 2, POLICE_13);
    sans_decoupe();
    if (!nfmt) {
        texte(CX, 100, "Aucune station trouvée", POLICE_16, TXT, 255, CENTRE);
        texte(CX, 124, "Lance un scan avec les boutons de recherche de l'écran Radio FM", POLICE_11, TXT2, 255, CENTRE);
    }
}

// ============================ FM SCREEN ============================
// Front panel in the spirit of the user's mock-up: rail on the left (FM, Web radio, Servers, Presets,
// Settings), large frequency card in the centre (name, signal, live sound, |< SCAN AUTO > >|, volume), and on the right
// Servers & sources then FM stations / Web radios. Everything that does not change (background, frames, icons, titles) is
// drawn ONCE in a background image in PSRAM (768 KB), copied at each frame; only the live parts are redrawn.
static const int FM_RAIL = 56;                       // rail width
static const int FMC_X = 60, FMC_Y = 34, FMC_L = 162, FMC_H = 202;   // frequency card
static const int FMD_X = 228, FMD_L = W - 4 - 228;   // right column
static const int FMS_Y = 48, FMS_H = 56;             // Servers & sources cards
static const int FML_Y = 120, FML_H = 116;           // FM stations / Web radios cards
static const int FMB_Y = 166, FMB_H = 26;   //            // |< SCAN > >| buttons
static const int FMV_Y = 206;                        // volume
static const int FMV_X = FMC_X + 62, FMV_L = FMC_L - 74;
static const int FMB_X[4] = { FMC_X + 7, FMC_X + 33, FMC_X + 107, FMC_X + 133 }, FMB_L[4] = { 22, 70, 22, 22 };
static uint16_t *fm_fond = nullptr;                  // background image (PSRAM), nullptr if no memory
static bool fm_fond_essaye = false;
enum { B_FMR_RAIL = 830, B_FMR_WEBFAV = 836, B_FMR_AJOUT = 842, B_FMR_PAGE, B_FMR_SOURCE, B_FMR_JOUER };

static void ic_radio(float cx, float cy, uint16_t c, bool web)
{
    contour_arrondi((int)cx - 9, (int)cy - 5, 18, 12, 3, 1.2f, c);
    anneau(cx - 4, cy + 1, 3, 1.2f, c);
    for (int k = 0; k < 3; k++) rect((int)cx + 1, (int)cy - 2 + 2 * k, 5, 1, c);
    if (web) { trait(cx - 5, cy - 6, cx + 3, cy - 11, 1.2f, c); disque(cx + 3, cy - 11, 1.3f, c); }
    else trait(cx - 6, cy - 6, cx + 4, cy - 10, 1.2f, c);
}
static void ic_serveurs(float cx, float cy, uint16_t c)
{
    for (int k = 0; k < 2; k++) {
        contour_arrondi((int)cx - 9, (int)cy - 8 + 9 * k, 18, 7, 2, 1.2f, c);
        disque(cx - 5, cy - 4.5f + 9 * k, 1.1f, c);
        rect((int)cx - 1, (int)cy - 5 + 9 * k, 7, 1, c);
    }
}
static void ic_reglages(float cx, float cy, uint16_t c)
{
    for (int k = 0; k < 8; k++) {
        float a = k * 0.7854f;
        disque(cx + 7.2f * cosf(a), cy + 7.2f * sinf(a), 1.9f, c);
    }
    anneau(cx, cy, 6, 1.6f, c);
    anneau(cx, cy, 2.4f, 1.2f, c);
}

// everything that does not move (drawn in gfx::fb: the background image or, without memory, the current image)
static void fm_chrome()
{
    degrade_v(0, 0, W, 240, rgb(14, 22, 38), rgb(7, 12, 22));
    // header
    degrade_v(0, 0, W, 29, rgb(20, 30, 50), rgb(14, 22, 38));
    rect(0, 29, W, 1, LIGNE);
    // rail
    rect(0, 30, FM_RAIL, 210, rgb(12, 19, 33));
    rect(FM_RAIL, 30, 1, 210, LIGNE);
    static const char *const NOMS[5] = { "FM", "WEB", "SERVEURS", "PRESETS", "RÉGLAGES" };
    for (int k = 0; k < 5; k++) {
        int y = 32 + k * 41;
        uint16_t c = k == 0 ? CYAN : TXT2;
        if (k == 0) {
            rect_arrondi(2, y + 1, FM_RAIL - 5, 38, 5, rgb(22, 40, 64));
            rect(0, y + 3, 2, 34, CYAN);
        }
        float cx = FM_RAIL / 2.0f, cy = y + 14;
        if (k == 0 || k == 1) ic_radio(cx, cy, c, k == 1);
        else if (k == 2) ic_serveurs(cx, cy, c);
        else if (k == 3) etoile(cx, cy, 8, c, false);
        else ic_reglages(cx, cy, c);
        texte(FM_RAIL / 2, y + 26, NOMS[k], POLICE_11, c, 255, CENTRE);
    }
    // frequency card: gradient, light edge
    rect_arrondi_degrade(FMC_X, FMC_Y, FMC_L, FMC_H, 9, rgb(24, 34, 54), rgb(15, 23, 39));
    contour_arrondi(FMC_X, FMC_Y, FMC_L, FMC_H, 9, 1, rgb(46, 62, 92));
    // |<  SCAN AUTO  > >| buttons (frames)
    for (int k = 0; k < 4; k++) {
        int l = FMB_L[k];
        const int *bx = FMB_X;
        rect_arrondi_degrade(bx[k], FMB_Y, l, FMB_H, 6, rgb(36, 48, 72), rgb(26, 36, 56));
        contour_arrondi(bx[k], FMB_Y, l, FMB_H, 6, 1, rgb(52, 68, 98));
    }
    rect(FMC_X + 8, FMV_Y - 8, FMC_L - 16, 1, LIGNE);
    // right column: titles and frames
    texte(FMD_X, 33, "SERVEURS & SOURCES", POLICE_13, TXT);
    texte(FMD_X, FML_Y - 15, "STATIONS & WEB RADIO", POLICE_13, TXT);
    const int lc = (FMD_L - 6) / 2;
    for (int k = 0; k < 2; k++) {
        int x = FMD_X + k * (lc + 6);
        rect_arrondi_degrade(x, FMS_Y, lc, FMS_H, 7, rgb(24, 34, 54), rgb(17, 26, 43));
        contour_arrondi(x, FMS_Y, lc, FMS_H, 7, 1, rgb(46, 62, 92));
        rect_arrondi_degrade(x, FML_Y, lc, FML_H, 7, rgb(24, 34, 54), rgb(17, 26, 43));
        contour_arrondi(x, FML_Y, lc, FML_H, 7, 1, rgb(46, 62, 92));
    }
    texte(FMD_X + 6, FMS_Y + 4, "PAGE WEB", POLICE_11, TXT);
    texte(FMD_X + lc + 12, FMS_Y + 4, "SERVEUR FM", POLICE_11, TXT);
    texte(FMD_X + 6, FML_Y + 4, "STATIONS FM", POLICE_11, TXT2);
    texte(FMD_X + lc + 12, FML_Y + 4, "WEB RADIOS", POLICE_11, TXT2);
}

static void fm_fond_pret()
{
    static int langue = -1;                         // background redrawn after a language change
    if (fm_fond && langue == (int)tr::en()) return;
    if (!fm_fond) {
        if (fm_fond_essaye) return;
        fm_fond_essaye = true;
        fm_fond = (uint16_t *)plat_malloc_ps((size_t)gfx::PL * gfx::PH * sizeof(uint16_t));
        if (!fm_fond) return;
    }
    langue = (int)tr::en();
    uint16_t *courant = gfx::fb;
    int a, b, c, d;
    decoupe_lire(&a, &b, &c, &d);
    gfx::fb = fm_fond;
    sans_decoupe();
    fm_chrome();
    gfx::fb = courant;
    decoupe(a, b, c, d);
}

// live sound: peak of the sound received, 44 scrolling bars
static const int FM_NB_BARRES = 44;
static uint8_t fm_barres[FM_NB_BARRES];
static void fm_son_tic()
{
    static uint32_t curseur = 0, t = 0;
    static PS_TAB(int16_t, tmp, [1024]);
    static bool init = false;
    if (!init) { curseur = aud::curseur_brut(); init = true; }
    if (t_ms - t < 60) return;
    t = t_ms;
    int crete = 0, n;
    while ((n = aud::lire_brut(curseur, tmp, 1024)) > 0)
        for (int i = 0; i < n; i++) { int v = tmp[i] < 0 ? -tmp[i] : tmp[i]; if (v > crete) crete = v; }
    memmove(fm_barres, fm_barres + 1, FM_NB_BARRES - 1);
    float db = crete > 30 ? 20.0f * log10f(crete / 32768.0f) : -60;      // -60..0 dB
    int h = (int)((db + 54) * 255 / 54);
    fm_barres[FM_NB_BARRES - 1] = (uint8_t)(h < 0 ? 0 : (h > 255 ? 255 : h));
}

static void ecran_fm()
{
    fm_fond_pret();
    if (fm_fond) gfx::copier(fm_fond); else fm_chrome();
    fm::Info i;
    fm::info(&i);
    bool on = fm::actif();
    uint16_t ce = !on ? TXT2 : i.etat == fm::ACTIF ? VERT : (i.etat == fm::PERDU ? ROUGE : AMBRE);
    fm_son_tic();
    // ---- header: main menu | title | status (IP, mode, UTC time) | controls menu
    icone_menu_g(3, 3);
    texte(34, 6, "Radio FM", POLICE_16, TXT);
    photo_x = 34 + largeur_texte("Radio FM", POLICE_16) + 8;
    {
        char e[64], h[8] = "";
        uint32_t ep = plat_epoch();
        if (ep) snprintf(h, sizeof h, "%02u:%02u", (unsigned)(ep / 3600 % 24), (unsigned)(ep / 60 % 60));
        const char *ip = plat_wifi_ip();
        snprintf(e, sizeof e, "%s%s%s", on && i.etat == fm::ACTIF ? (i.stereo ? "Stéréo" : "Mono") : "", h[0] && on ? "  ·  UTC " : (h[0] ? "UTC " : ""), h);
        int xe = W - 34;
        int le = largeur_texte(e, POLICE_11);
        texte(xe, 9, e, POLICE_11, TXT2, 255, DROITE);
        if (ip && ip[0]) {
            int li = largeur_texte(ip, POLICE_11);
            int xi = xe - le - 12 - li;
            if (xi > photo_x + PHOTO_L + 20) { texte(xi, 9, ip, POLICE_11, TXT, 255, GAUCHE); icone_wifi(xi - 16, 7, CYAN); }
        }
    }
    icone_menu_c(W - 29, 3);
    // ---- rail
    for (int k = 0; k < 5; k++) {
        int y = 32 + k * 41;
        if (tc_appui && tc_z.id == B_FMR_RAIL + k) rect_arrondi(2, y + 1, FM_RAIL - 5, 38, 5, TXT, 40);
        zone(0, y, FM_RAIL, 41, B_FMR_RAIL + k);
    }
    // ---- frequency card
    const int cx = FMC_X + FMC_L / 2;
    if (on && i.stereo) {
        rect_arrondi(FMC_X + FMC_L - 46, FMC_Y + 6, 40, 15, 7, rgb(40, 52, 76));
        texte(FMC_X + FMC_L - 26, FMC_Y + 7, "stéréo", POLICE_11, TXT2, 255, CENTRE);
    }
    char f[16];
    if (on && i.mhz > 0) {
        snprintf(f, sizeof f, "%.2f", i.mhz);
        int l = (int)strlen(f);
        if (l > 1 && f[l - 1] == '0') f[l - 1] = 0;
        char *pt = strchr(f, '.');
        if (pt) *pt = ',';
    } else snprintf(f, sizeof f, "--,-");
    {
        int lf = largeur_texte(f, POLICE_40), lm = largeur_texte("MHz", POLICE_16);
        int x0 = cx - (lf + 4 + lm) / 2;
        texte(x0, FMC_Y + 22, f, POLICE_40, on ? TXT : TXT2);
        texte(x0 + lf + 4, FMC_Y + 42, "MHz", POLICE_16, TXT);
        zone(FMC_X, FMC_Y + 18, FMC_L, 46, B_FM_FREQ, Z_GLISSE);
    }
    {
        char nom[64];
        if (!on) snprintf(nom, sizeof nom, "Aucun serveur FM");
        else if (i.ps[0]) snprintf(nom, sizeof nom, "%s", i.ps);
        else snprintf(nom, sizeof nom, "%s", i.rds ? "…" : i.message);
        texte(cx, FMC_Y + 70, tronquer(nom, POLICE_13, FMC_L - 12), POLICE_13, on ? TXT : TXT2, 255, CENTRE);
        if (on && i.rt[0]) texte_defile(DEF_FM_RT, FMC_X + 8, FMC_Y + 86, FMC_L - 16, i.rt, POLICE_11, TXT2, rgb(21, 30, 49));
    }
    // signal: bars + gauge + dBf
    {
        int y = FMC_Y + 104;
        float sg = on ? i.sig / 80.0f : 0;
        sg = sg < 0 ? 0 : (sg > 1 ? 1 : sg);
        uint16_t cs = i.sig > 45 ? VERT : (i.sig > 25 ? JAUNE : ROUGE);
        for (int k = 0; k < 4; k++) rect(FMC_X + 12 + 3 * k, y + 7 - 2 * k, 2, 2 + 2 * k, sg * 4 > k ? cs : LIGNE);
        rect_arrondi(FMC_X + 28, y + 2, 78, 6, 3, LIGNE);
        if (on) rect_arrondi(FMC_X + 28, y + 2, (int)(78 * sg) + 3, 6, 3, cs);
        char sv[16];
        if (on) snprintf(sv, sizeof sv, "%.0f dBf", i.sig); else snprintf(sv, sizeof sv, "– dBf");
        texte(FMC_X + FMC_L - 10, y - 1, sv, POLICE_11, TXT2, 255, DROITE);
    }
    // live sound
    {
        int y0 = FMC_Y + 112, h = 18, ym = y0 + h / 2;
        float pas = (FMC_L - 20) / (float)FM_NB_BARRES;
        for (int k = 0; k < FM_NB_BARRES; k++) {
            float a = fm_barres[k] / 255.0f;
            int hh = 1 + (int)(a * (h / 2 - 1));
            int x = FMC_X + 10 + (int)(k * pas);
            uint8_t al = (uint8_t)(110 + 145 * k / FM_NB_BARRES);
            rect(x, ym - hh, 1, 2 * hh, a > 0.05f ? CYAN : LIGNE, al);
        }
    }
    // |<  SCAN AUTO  > or square  >| buttons
    {
        const int y = FMB_Y, h = FMB_H, ym = y + h / 2;
        const int ids[4] = { B_MOINS, B_FMSCAN_HAUT, B_FMR_JOUER, B_PLUS };
        bool scan = fs_sens != 0;
        for (int k = 0; k < 4; k++) {
            bool ap = tc_appui && tc_z.id == ids[k];
            if (k == 1 && scan) rect_arrondi(FMB_X[k], y, FMB_L[k], h, 6, BLEU);
            else if (ap) rect_arrondi(FMB_X[k], y, FMB_L[k], h, 6, TXT, 50);
            zone(FMB_X[k], y, FMB_L[k], h, ids[k], k == 2 ? 0 : Z_APPUI);
        }
        float c0 = FMB_X[0] + FMB_L[0] / 2.0f, c2 = FMB_X[2] + FMB_L[2] / 2.0f, c3 = FMB_X[3] + FMB_L[3] / 2.0f;
        rect((int)c0 - 5, ym - 5, 2, 10, TXT);
        triangle(c0 + 5, ym - 5, c0 + 5, ym + 5, c0 - 2, ym, TXT);
        texte(FMB_X[1] + FMB_L[1] / 2, y + 1, "SCAN AUTO", POLICE_11, scan ? SOMBRE : TXT, 255, CENTRE);
        texte(FMB_X[1] + FMB_L[1] / 2, y + 13, "87,5-108", POLICE_11, scan ? SOMBRE : TXT2, 255, CENTRE);
        if (fm::actif()) rect((int)c2 - 4, ym - 4, 8, 8, ROUGE);
        else triangle(c2 - 3, ym - 6, c2 - 3, ym + 6, c2 + 6, ym, TXT);
        triangle(c3 - 5, ym - 5, c3 - 5, ym + 5, c3 + 2, ym, TXT);
        rect((int)c3 + 3, ym - 5, 2, 10, TXT);
    }
    // volume
    {
        int y = FMV_Y + 6;
        icone_hp(FMC_X + 10, y - 6, TXT, cfg::R.volume == 0);
        char v[16];
        snprintf(v, sizeof v, "%d %%", cfg::R.volume);
        texte(FMC_X + 27, y - 7, v, POLICE_11, TXT2);
        float t = cfg::R.volume / 100.0f;
        rect_arrondi(FMV_X, y - 2, FMV_L, 5, 2, LIGNE);
        rect_arrondi(FMV_X, y - 2, (int)(FMV_L * t) + 3, 5, 2, CYAN);
        disque(FMV_X + FMV_L * t, y + 0.5f, 6, TXT);
        zone(FMV_X - 8, FMV_Y - 6, FMV_L + 16, 24, B_FM_VOL, Z_GLISSE | Z_APPUI);
        reg_curseur(B_FM_VOL, FMV_X, FMV_L, t, 50);
    }
    // ---- servers & sources
    const int lc = (FMD_L - 6) / 2, xs = FMD_X + lc + 6;
    {
        const char *ip = plat_wifi_ip();
        bool ok = ip && ip[0];
        disque(FMD_X + 9, FMS_Y + 22, 2.5f, ok ? VERT : ROUGE);
        texte(FMD_X + 15, FMS_Y + 16, ok ? "ACTIVE" : "SANS WI-FI", POLICE_11, ok ? VERT : ROUGE);
        texte(FMD_X + 6, FMS_Y + 28, ok ? tronquer(ip, POLICE_11, lc - 10) : "–", POLICE_11, TXT2);
        bouton(FMD_X + 5, FMS_Y + 40, lc - 10, 13, "", B_FMR_PAGE, 0, POLICE_11);
        texte(FMD_X + lc / 2, FMS_Y + 40, "Wi-Fi  ›", POLICE_11, TXT, 255, CENTRE);
    }
    {
        const char *src = on ? i.serveur : "aucun";
        texte(xs + 6, FMS_Y + 16, tronquer(src, POLICE_11, lc - 10), POLICE_11, TXT2);
        const char *et = !on ? "ARRÊTÉ" : (i.etat == fm::ACTIF ? "CONNECTÉ" : (i.etat == fm::PERDU ? "PERDU" : "CONNEXION"));
        disque(xs + 9, FMS_Y + 34, 2.5f, ce);
        texte(xs + 15, FMS_Y + 28, et, POLICE_11, ce);
        bouton(xs + 5, FMS_Y + 40, lc - 10, 13, "", B_FMR_SOURCE, 0, POLICE_11);
        texte(xs + lc / 2, FMS_Y + 40, "Changer  ›", POLICE_11, TXT, 255, CENTRE);
    }
    // ---- FM stations (presets: touch = listen, long press = save here)
    fmpre_charger();
    {
        const int y0 = FML_Y + 17, hl = 16;
        for (int k = 0; k < NB_FMPRE; k++) {
            int y = y0 + k * hl;
            bool ici = on && fmpre[k].mhz > 0 && fabsf(i.mhz - fmpre[k].mhz) < 0.05f && !strcmp(i.url, fmpre[k].url);
            bool ap = tc_appui && tc_z.id == B_FM_PRE + k;
            rect_arrondi(FMD_X + 4, y, lc - 8, hl - 2, 4, ap ? melange(BTN, TXT, 60) : (ici ? rgb(18, 52, 78) : rgb(30, 41, 62)));
            if (ici) contour_arrondi(FMD_X + 4, y, lc - 8, hl - 2, 4, 1, CYAN);
            char t[16];
            if (fmpre[k].mhz > 0) {
                snprintf(t, sizeof t, "%.1f", fmpre[k].mhz);
                int lt = texte(FMD_X + 8, y + 1, t, POLICE_11, ici ? CYAN : AMBRE);
                texte(FMD_X + 12 + lt, y + 1, tronquer(fmpre[k].ps[0] ? fmpre[k].ps : fmpre[k].nom, POLICE_11, lc - 20 - lt), POLICE_11, TXT);
            } else {
                snprintf(t, sizeof t, "P%d · vide", k + 1);
                texte(FMD_X + 8, y + 1, t, POLICE_11, TXT2);
            }
            zone(FMD_X + 4, y, lc - 8, hl - 2, B_FM_PRE + k, Z_LONG);
        }
    }
    // ---- favourite web radios (5 at most) + search
    {
        const int y0 = FML_Y + 17, hl = 16;
        int n = wr::nb_favoris();
        if (n > 5) n = 5;
        for (int k = 0; k < n; k++) {
            int y = y0 + k * hl;
            const wr::Station &st = wr::favori(k);
            bool ici = wr::actif() && !strcmp(wr::en_cours().url, st.url);
            bool ap = tc_appui && tc_z.id == B_FMR_WEBFAV + k;
            rect_arrondi(xs + 4, y, lc - 8, hl - 2, 4, ap ? melange(BTN, TXT, 60) : (ici ? rgb(60, 24, 52) : rgb(30, 41, 62)));
            if (ici) contour_arrondi(xs + 4, y, lc - 8, hl - 2, 4, 1, C_WEB);
            disque(xs + 10, y + 9, 1.6f, C_WEB);
            rect(xs + 11, y + 3, 1, 6, C_WEB);
            texte(xs + 16, y + 1, tronquer(st.nom, POLICE_11, lc - 24), POLICE_11, TXT);
            zone(xs + 4, y, lc - 8, hl - 2, B_FMR_WEBFAV + k);
        }
        int y = y0 + n * hl;
        if (n == 0) { texte(xs + 8, y + 1, "aucune", POLICE_11, TXT2); y += hl; }
        bool ap = tc_appui && tc_z.id == B_FMR_AJOUT;
        rect_arrondi(xs + 4, y, lc - 8, hl - 2, 4, ap ? melange(BTN, TXT, 60) : rgb(30, 41, 62));
        texte(xs + 8, y + 1, "+  Chercher", POLICE_11, TXT);
        zone(xs + 4, y, lc - 8, hl - 2, B_FMR_AJOUT);
    }
    vol_bord(FML_Y, FML_H);                             // volume by finger (right edge, as on the Radio screen)
    if (on) fs_dessin();
    fb_dessin();
}

// "FM servers | Web radios" tabs at the top of the two lists (you can switch from one to the other even while listening)
static void onglets_fm_web(bool web)
{
    static const char *N[2] = { "Serveurs FM", "Webradios" };
    int x = 38;
    for (int i = 0; i < 2; i++) {
        int l = largeur_texte(N[i], POLICE_13) + 16;
        bool on = (i == 1) == web;
        rect_arrondi(x, 3, l, 21, 10, on ? BLEU : PAN);
        if (!on) contour_arrondi(x, 3, l, 21, 10, 1, LIGNE);
        texte(x + l / 2, 6, N[i], POLICE_13, on ? SOMBRE : TXT, 255, CENTRE);
        if (i == 1 && !web && wr::actif()) disque(x + l - 6, 7, 3, VERT);        // a web radio is playing
        if (i == 0 && web && fm::actif()) disque(x + l - 6, 7, 3, VERT);
        zone(x, 0, l, 26, i ? B_FM_WEB : B_WR_FM);
        x += l + 4;
    }
    photo_x = x + 2;                    // photo button after the tabs
}

static void ecran_fm_liste()
{
    rect(0, 0, W, 240, FOND);
    if (t_ms - t_vue_fm > 700) maj_vue_fm();
    entete("");
    onglets_fm_web(false);
    bool charge = plat_fm_liste_en_cours();
    bool ap = tc_appui && tc_z.id == B_ACTUALISER;
    rect_arrondi(W - 34, 3, 28, 20, 4, ap ? melange(BTN, TXT, 60) : BTN);
    float a0 = charge ? t_ms / 150.0f : 0;
    arc(W - 20, 13, 6, 1.6f, a0 + 0.5f, a0 + 5.6f, charge ? CYAN : TXT);
    zone(W - 40, 0, 40, 26, B_ACTUALISER);
    char et[32];
    if (charge) snprintf(et, sizeof et, "Chargement…");
    else if (fml::nb()) snprintf(et, sizeof et, "%d", fml::nb());
    else snprintf(et, sizeof et, "Liste vide");
    texte(W - 42, 7, et, POLICE_11, TXT2, 255, DROITE);

    const int Y0 = 30;
    decoupe(0, Y0, W, 240);
    int max_dec = nvue_fm * H_LIGNE - (240 - Y0) + 4;
    if (max_dec < 0) max_dec = 0;
    if (!tc_appui || tc_z.id < B_LISTE || tc_z.id >= B_LISTE + 40) {
        liste_dec += liste_v;
        liste_v *= 0.9f;
        if (fabsf(liste_v) < 0.2f) liste_v = 0;
    }
    if (liste_dec < 0) { liste_dec = 0; liste_v = 0; }
    if (liste_dec > max_dec) { liste_dec = (float)max_dec; liste_v = 0; }
    int premier = (int)(liste_dec / H_LIGNE);
    fm::Info inf;
    fm::info(&inf);
    for (int k = premier; k < nvue_fm && k < premier + 9; k++) {
        const fml::ServeurFM *s = vue_fm[k];
        int y = Y0 + k * H_LIGNE - (int)liste_dec;
        bool ap2 = tc_appui && !tc_glisse && tc_z.id == B_LISTE + (k - premier);
        rect_arrondi(4, y, W - 8, H_LIGNE - 3, 6, ap2 ? melange(PAN, TXT, 40) : PAN);
        if (fm::actif() && !strcmp(s->url, inf.url)) contour_arrondi(4, y, W - 8, H_LIGNE - 3, 6, 1.2f, BLEU);
        uint16_t c = s->etat == 1 ? VERT : (s->etat == 2 ? AMBRE : TXT2);
        disque(14, y + 14, 4, c, s->etat ? 255 : 120);
        texte(24, y + 2, tronquer(s->nom, POLICE_13, 310), POLICE_13, s->etat ? TXT : TXT2);
        char l2[96];
        if (s->km < 65000) snprintf(l2, sizeof l2, "%s%s%s · %u km", s->ville, s->ville[0] ? ", " : "", s->pays, s->km);
        else snprintf(l2, sizeof l2, "%s%s%s", s->ville, s->ville[0] ? ", " : "", s->pays);
        texte(24, y + 16, tronquer(l2, POLICE_11, 390), POLICE_11, TXT2);
        char d[16];
        if (s->etat == 2) snprintf(d, sizeof d, "écoute");
        else if (s->etat == 0) snprintf(d, sizeof d, "hors ligne");
        else snprintf(d, sizeof d, "%u k", s->kbps);
        texte(W - 12, y + 7, d, POLICE_11, s->etat == 1 ? TXT : TXT2, 255, DROITE);
        zone(4, y, W - 8, H_LIGNE - 3, B_LISTE + (k - premier), Z_GLISSE);
    }
    sans_decoupe();
    if (nvue_fm == 0) {
        const char *t1 = charge ? "Chargement de la liste FM…" : (plat_wifi_etat() != WIFI_OK ? "Pas de connexion Internet" : "Liste FM vide");
        const char *t2 = charge ? "servers.fmdx.org, quelques secondes" : "Touche la flèche en haut à droite";
        texte(CX, 110, t1, POLICE_16, TXT, 255, CENTRE);
        texte(CX, 134, t2, POLICE_11, TXT2, 255, CENTRE);
        // the reason for a failure (connection, memory, site reply); a new try is made automatically
        const char *r = fml::etat_liste();
        const char *p = r ? strchr(r, '(') : nullptr;
        if (!charge && p) {
            char t[96];
            snprintf(t, sizeof t, "%s", p + 1);
            char *f = strrchr(t, ')');
            if (f) *f = 0;
            texte(CX, 160, "Dernier essai : échec", POLICE_11, AMBRE, 255, CENTRE);
            texte(CX, 175, tronquer(t, POLICE_11, 390), POLICE_11, AMBRE, 255, CENTRE);
            texte(CX, 194, "Nouvel essai automatique dans 20 s (3 fois)", POLICE_11, TXT2, 255, CENTRE);
        }
    }
}

// ============================ FREQUENCY ======================================
static char saisie[12] = "";
struct Raccourci { const char *nom; double f; int mode; };
static const Raccourci RACC[12] = {
    { "160 m", 1850, cfg::LSB }, { "80 m", 3700, cfg::LSB }, { "40 m", 7150, cfg::LSB }, { "30 m", 10120, cfg::CW },
    { "20 m", 14230, cfg::USB }, { "17 m", 18130, cfg::USB }, { "15 m", 21300, cfg::USB }, { "10 m", 28500, cfg::USB },
    { "GO", 162, cfg::AM }, { "PO", 1008, cfg::AM }, { "49 m", 6070, cfg::AM }, { "31 m", 9650, cfg::AM } };

static int page_profils = 0;
static kw::Profil *profs = nullptr;             // [MAX_PROFILS] in PSRAM
static int nprofs = 0;
static uint32_t v_profs = 0xFFFFFFFF;

static void lire_profils()
{
    if (!profs) profs = (kw::Profil *)plat_malloc_ps(sizeof(kw::Profil) * kw::MAX_PROFILS);
    if (profs && kw::version_profils() != v_profs) {
        v_profs = kw::version_profils();
        nprofs = kw::profils(profs, kw::MAX_PROFILS);
    }
}

// OpenWebRX: receiver bands instead of the shortcuts (12 per page)
static void bandes_owrx()
{
    lire_profils();
    texte(8, 82, nprofs ? "Bandes de ce récepteur" : "Bandes : attente du récepteur…", POLICE_11, TXT2);
    int cour = kw::profil_courant();
    int n0 = page_profils * 9;
    bool pages = nprofs > 10;
    if (n0 >= nprofs) { page_profils = 0; n0 = 0; }
    for (int k = 0; k < 10; k++) {
        int i = n0 + k;
        bool suite = pages && k == 9;
        if (!suite && i >= nprofs) break;
        int x = 6 + (k % 2) * 96, y = 97 + (k / 2) * 23;
        bool ap = tc_appui && tc_z.id == B_BANDE_RAC + k;
        bool on = !suite && i == cour;
        rect_arrondi(x, y, 93, 21, 5, on ? BLEU : (ap ? melange(BTN, TXT, 60) : BTN));
        if (!on) contour_arrondi(x, y, 93, 21, 5, 1, LIGNE);
        const char *t = suite ? "Suite…" : profs[i].nom;
        texte(x + 47, y + 4, tronquer(t, POLICE_11, 88), POLICE_11, on ? SOMBRE : TXT, 255, CENTRE);
        zone(x, y, 93, 21, B_BANDE_RAC + k);
    }
    bouton(6, 213, 189, 22, "Canaux VHF ›", B_CANAUX, 1, POLICE_13);
}

static void ecran_freq()
{
    rect(0, 0, W, 240, FOND);
    bool owrx = cfg::R.proto == cfg::OWRX;
    char plage[40];
    if (owrx && kw::etat() == kw::ACTIF)
        snprintf(plage, sizeof plage, "%.3f – %.3f MHz", kw::bande_min_khz() / 1000.0, kw::bande_max_khz() / 1000.0);
    else snprintf(plage, sizeof plage, "%s", owrx ? "en MHz" : "0 – 30 MHz");
    for (char *q = plage; *q; q++) if (*q == '.') *q = ',';
    entete("Fréquence", plage, TXT2);
    // display
    rect_arrondi(6, 32, 190, 44, 7, PAN);
    contour_arrondi(6, 32, 190, 44, 7, 1, LIGNE);
    char s[24];
    if (saisie[0]) {
        // groups the thousands of the integer part
        char ent[12], dec[8] = "";
        const char *v = strchr(saisie, ',');
        int le = v ? (int)(v - saisie) : (int)strlen(saisie);
        snprintf(ent, sizeof ent, "%.*s", le, saisie);
        if (v) snprintf(dec, sizeof dec, "%s", v);
        if (le > 3) snprintf(s, sizeof s, "%.*s %s%s", le - 3, ent, ent + le - 3, dec);
        else snprintf(s, sizeof s, "%s%s", ent, dec);
    } else if (owrx) {
        fmt_freq_aff(s, sizeof s, cfg::R.freq_khz);
    } else {
        fmt_freq(s, sizeof s, cfg::R.freq_khz);
    }
    int l = largeur_texte(s, POLICE_22);
    if (l > 150) l = 150;
    texte(156 - l, 42, s, POLICE_22, saisie[0] ? AMBRE : TXT2);
    if (saisie[0] && (t_ms / 450) % 2) rect(158, 43, 2, 22, AMBRE);
    texte(190, 50, owrx ? "MHz" : "kHz", POLICE_11, TXT2, 255, DROITE);
    if (owrx) bandes_owrx();
    else texte(8, 82, "Raccourcis bandes", POLICE_11, TXT2);
    for (int i = 0; i < 12 && !owrx; i++) {
        int x = 6 + (i % 3) * 64, y = 98 + (i / 3) * 35;
        bool ap = tc_appui && tc_z.id == B_BANDE_RAC + i;
        rect_arrondi(x, y, 61, 32, 6, ap ? melange(BTN, TXT, 60) : BTN);
        contour_arrondi(x, y, 61, 32, 6, 1, LIGNE);
        texte(x + 30, y + 2, RACC[i].nom, POLICE_13, TXT, 255, CENTRE);
        char f[16];
        fmt_freq(f, sizeof f, mem_rappel(RACC[i].f, 0, 1e9, nullptr), 0);   // the last frequency listened to in this band
        texte(x + 30, y + 17, f, POLICE_11, TXT2, 255, CENTRE);
        zone(x, y, 61, 32, B_BANDE_RAC + i);
    }
    // keypad
    static const char *TOUCHES[15] = { "1", "2", "3", "4", "5", "6", "7", "8", "9", ",", "0", "⌫", "OK", "", "" };
    for (int i = 0; i < 12; i++) {
        int x = 203 + (i % 3) * 65, y = 32 + (i / 3) * 41;
        const char *t = TOUCHES[i];
        if (i == 11) {
            bool ap = tc_appui && tc_z.id == B_TOUCHE + i;
            rect_arrondi(x, y, 62, 38, 7, ap ? melange(PAN, TXT, 60) : PAN);
            contour_arrondi(x, y, 62, 38, 7, 1, LIGNE);
            // erase key drawn (the font does not have the symbol)
            float cx = x + 31, cy = y + 19;
            trait(cx - 9, cy, cx - 3, cy - 6, 1.6f, TXT); trait(cx - 9, cy, cx - 3, cy + 6, 1.6f, TXT);
            trait(cx - 3, cy - 6, cx + 10, cy - 6, 1.6f, TXT); trait(cx - 3, cy + 6, cx + 10, cy + 6, 1.6f, TXT);
            trait(cx + 10, cy - 6, cx + 10, cy + 6, 1.6f, TXT);
            trait(cx + 1, cy - 3, cx + 6, cy + 3, 1.4f, TXT); trait(cx + 6, cy - 3, cx + 1, cy + 3, 1.4f, TXT);
            zone(x, y, 62, 38, B_TOUCHE + i, Z_LONG);
        } else {
            bool ap = tc_appui && tc_z.id == B_TOUCHE + i;
            rect_arrondi(x, y, 62, 38, 7, ap ? melange(PAN, TXT, 60) : PAN);
            contour_arrondi(x, y, 62, 38, 7, 1, LIGNE);
            texte(x + 31, y + 7, t, POLICE_22, TXT, 255, CENTRE);
            zone(x, y, 62, 38, B_TOUCHE + i);
        }
    }
    bouton(203, 198, 192, 36, "OK", B_TOUCHE + 12, 1, POLICE_16);
}

// ============================ VHF CHANNELS ======================================
// band of the OpenWebRX receiver that covers a frequency: range already seen, otherwise from the band name
// Range of each band of the receiver, in kHz: exact (band already visited, or the receiver's status.json),
// otherwise estimated from its name ("118-137 MHz", "2m", "Airband", "Marine"...). Redone when the bands change.
static PS_TAB(double, prof_a, [kw::MAX_PROFILS]); static PS_TAB(double, prof_b, [kw::MAX_PROFILS]);   // PSRAM
static uint8_t prof_sur[kw::MAX_PROFILS];           // 2 exact, 1 estimated, 0 unknown
static uint32_t v_plages = 0xFFFFFFFF;

static void plages_profils()
{
    lire_profils();
    if (kw::version_plages() == v_plages) return;
    v_plages = kw::version_plages();
    struct Motif { const char *m; double a, b; };
    static const Motif MOTS[] = {
        { "air", 108, 137 }, { "avia", 108, 137 }, { "aero", 108, 137 }, { "flug", 108, 137 }, { "luft", 108, 137 },
        { "atc", 108, 137 }, { "marin", 156, 163 }, { "marit", 156, 163 }, { "seefunk", 156, 163 }, { "ship", 156, 163 },
        { "boat", 156, 163 }, { "bateau", 156, 163 }, { "pmr", 446, 446.2 }, { "broadcast", 87.5, 108 }, { "rundfunk", 87.5, 108 },
        { "wfm", 87.5, 108 } };
    for (int i = 0; i < nprofs && i < kw::MAX_PROFILS; i++) {
        prof_sur[i] = 0;
        if (kw::plage_profil(profs[i].id, &prof_a[i], &prof_b[i])) { prof_sur[i] = 2; continue; }
        char t[48];
        snprintf(t, sizeof t, "%s", profs[i].nom);
        double n[4];
        int nn = 0;
        for (char *p = t; *p && nn < 4; ) {
            if (*p >= '0' && *p <= '9') {
                char *fin;
                for (char *q = p; *q && (isdigit((unsigned char)*q) || *q == ',' || *q == '.'); q++) if (*q == ',') *q = '.';
                double v = strtod(p, &fin);
                bool cm = (fin[0] == 'c' && fin[1] == 'm') || (fin[0] == ' ' && fin[1] == 'c' && fin[2] == 'm');
                bool m = !cm && (fin[0] == 'm' || fin[0] == 'M') && !(fin[1] == 'H' || fin[1] == 'h');
                if (cm) v = v == 70 ? 435 : (v == 23 ? 1296 : (v == 13 ? 2320 : 0));   // wavelength -> MHz
                else if (m) v = v == 2 ? 145 : (v == 4 ? 70.25 : (v == 6 ? 51 : (v == 10 ? 29 : 0)));
                if (v > 25) n[nn++] = v;
                p = fin;
            } else p++;
        }
        for (int k = 0; k + 1 < nn && !prof_sur[i]; k++)
            if (n[k] < n[k + 1]) { prof_a[i] = n[k] * 1000; prof_b[i] = n[k + 1] * 1000; prof_sur[i] = 1; }
        if (!prof_sur[i] && nn == 1) { prof_a[i] = (n[0] - 1.5) * 1000; prof_b[i] = (n[0] + 1.5) * 1000; prof_sur[i] = 1; }
        if (prof_sur[i]) continue;
        srv::plier(profs[i].nom, t, sizeof t);
        for (const Motif &m : MOTS)
            if (strstr(t, m.m)) { prof_a[i] = m.a * 1000; prof_b[i] = m.b * 1000; prof_sur[i] = 1; break; }
    }
}

// band of the OpenWebRX receiver that covers a frequency (exact ranges first); -1 if none
static int trouver_profil(double khz, bool maj = true)
{
    if (maj) plages_profils();
    for (int sur = 2; sur >= 1; sur--)
        for (int i = 0; i < nprofs && i < kw::MAX_PROFILS; i++)
            if (prof_sur[i] == sur && khz >= prof_a[i] && khz <= prof_b[i]) return i;
    return -1;
}

// 2: in the current band; 1: in another band of this receiver; 0: this receiver does not cover it
static int canal_ecoutable(double khz, bool maj = true)   // maj = false: from the web portal (other task), table already built
{
    if (cfg::R.proto != cfg::OWRX || kw::etat() != kw::ACTIF) return 0;
    if (khz >= kw::bande_min_khz() && khz <= kw::bande_max_khz()) return 2;
    return trouver_profil(khz, maj) >= 0 ? 1 : 0;
}

static double pend_khz = 0;             // frequency to set once the band has changed
static int pend_mode = 0;
static uint32_t pend_t = 0;

static void regler_canal(double khz, int mode)
{
    char f[32];
    fmt_freq_u(f, sizeof f, khz);
    if (cfg::R.proto != cfg::OWRX) { message("Canaux VHF : connecte-toi à un récepteur VHF/UHF (Récepteurs)"); return; }
    if (sc_sens) scan_arreter();
    cfg::R.pas = (uint8_t)cfg::pas_par_defaut(mode, khz);
    if (kw::etat() == kw::ACTIF && khz >= kw::bande_min_khz() && khz <= kw::bande_max_khz()) {
        cfg::R.mode = (uint8_t)mode;
        accorder(khz);
        aller(E_RADIO);
        return;
    }
    int p = trouver_profil(khz);
    if (p < 0) {
        double mhz = khz / 1000.0;
        const char *quoi = mhz >= 108 && mhz <= 137 ? "l'aviation" : (mhz >= 156 && mhz <= 163 ? "la marine" : (mhz >= 446 && mhz < 446.3 ? "le PMR446" : nullptr));
        char m[96];
        if (quoi) snprintf(m, sizeof m, "Ce récepteur ne capte pas %s : essaie un autre récepteur", quoi);
        else snprintf(m, sizeof m, "Ce récepteur ne capte pas %s", f);
        message(m);
        return;
    }
    kw::choisir_profil(profs[p].id);
    pend_khz = khz;
    pend_mode = mode;
    pend_t = t_ms;
    char m[96];
    snprintf(m, sizeof m, "Bande %s pour %s", profs[p].nom, f);
    message(m);
    aller(E_RADIO);
}

// called at each frame: end of the band change, reference position of the list
static void canaux_tic()
{
    if (pend_khz > 0) {
        if (kw::etat() == kw::ACTIF && pend_khz >= kw::bande_min_khz() && pend_khz <= kw::bande_max_khz()) {
            cfg::R.mode = (uint8_t)pend_mode;
            cfg::R.pas = (uint8_t)cfg::pas_par_defaut(pend_mode, pend_khz);
            accorder(pend_khz);
            pend_khz = 0;
        } else if (t_ms - pend_t > 10000) {
            message("La bande choisie ne couvre pas cette fréquence");
            pend_khz = 0;
        }
    }
    static uint32_t t_ref = 0;
    if (t_ms - t_ref < 2000) return;
    t_ref = t_ms;
    if (cfg::R.proto == cfg::OWRX) plages_profils();   // band table up to date (screen and web portal)
    float la = cfg::R.lat, lo = cfg::R.lon;
    if (!kw::position_recepteur(&la, &lo) && cfg::R.proto == cfg::OWRX) {
        static const owl::RecepteurVHF **v = (const owl::RecepteurVHF **)plat_malloc_ps(sizeof(void *) * owl::MAX_VHF);   // position given by the ReceiverBook list
        if (!v) return;
        int n = owl::chercher("", v, owl::MAX_VHF);
        for (int i = 0; i < n; i++)
            if (strstr(v[i]->url, cfg::R.hote) && (v[i]->lat != 0 || v[i]->lon != 0)) { la = v[i]->lat; lo = v[i]->lon; break; }
    }
    if (vhf::reference_changee(la, lo)) vhf::reference(la, lo);
}

static int can_cat = 0;                 // 0 all, 1 aircraft, 2 marine, 3 amateur radio, 4 PMR
static const vhf::Canal **vue_can = nullptr;
static int nvue_can = 0;
static uint32_t t_vue_can = 0;
static int cats_de(int c) { static const int C[5] = { vhf::TOUS, vhf::AVIA, vhf::MARINE, vhf::RADIOAM, vhf::PMR }; return C[c % 5]; }

static bool can_ici = true;             // only show the channels this receiver can cover
static uint8_t *etat_can = nullptr;     // per line: 2 current band, 1 other band, 0 not covered
static uint32_t v_can = 0xFFFFFFFF, v_can_pl = 0xFFFFFFFF;
static int n_can_total = 0;

static void maj_vue_can()
{
    if (!vue_can) vue_can = (const vhf::Canal **)plat_malloc_ps(sizeof(void *) * 2000);
    if (!etat_can) etat_can = (uint8_t *)plat_malloc_ps(2000);
    v_can = vhf::version();
    v_can_pl = kw::version_plages();
    t_vue_can = t_ms;
    nvue_can = 0;
    if (!vue_can || !etat_can) return;
    int n = vhf::chercher(cats_de(can_cat), "", vue_can, 2000);
    n_can_total = n;
    bool filtre = can_ici && cfg::R.proto == cfg::OWRX && kw::etat() == kw::ACTIF;
    int k = 0;
    for (int i = 0; i < n; i++) {
        int e = canal_ecoutable(vue_can[i]->khz);
        if (filtre && !e) continue;
        vue_can[k] = vue_can[i];
        etat_can[k++] = (uint8_t)e;
    }
    nvue_can = k;
}

static void ecran_canaux()
{
    rect(0, 0, W, 240, FOND);
    if (t_ms - t_vue_can > 1500 || v_can != vhf::version() || v_can_pl != kw::version_plages()) maj_vue_can();   // never an out-of-date list
    entete("Canaux VHF");
    bool owrx = cfg::R.proto == cfg::OWRX && kw::etat() == kw::ACTIF;
    bouton(W - 88, 3, 82, 20, sc_liste ? "Arrêter" : "Scanner", B_CAN_SCAN, sc_liste ? 2 : 1, POLICE_13);
    static const char *N[5] = { "Tous", "Avions", "Marine", "Radioam.", "PMR" };
    int x = 4;
    for (int i = 0; i < 5; i++) {
        int l = largeur_texte(N[i], POLICE_11) + 14;
        bool on = i == can_cat;
        rect_arrondi(x, 31, l, 18, 9, on ? BLEU : PAN);
        if (!on) contour_arrondi(x, 31, l, 18, 9, 1, LIGNE);
        texte(x + l / 2, 33, N[i], POLICE_11, on ? SOMBRE : TXT, 255, CENTRE);
        zone(x, 29, l, 22, B_CAN_CAT + i);
        x += l + 4;
    }
    if (owrx) {                                         // filter: only what this receiver covers
        const char *t = "Ici";
        int l = largeur_texte(t, POLICE_11) + 26;
        rect_arrondi(W - 4 - l, 31, l, 18, 9, can_ici ? VERT : PAN);
        if (!can_ici) contour_arrondi(W - 4 - l, 31, l, 18, 9, 1, LIGNE);
        if (can_ici) { trait(W - 4 - l + 7, 40, W - 4 - l + 10, 43, 1.6f, SOMBRE); trait(W - 4 - l + 10, 43, W - 4 - l + 15, 36, 1.6f, SOMBRE); }
        else anneau(W - 4 - l + 11, 40, 4, 1.2f, TXT2);
        texte(W - 4 - l + 19, 33, t, POLICE_11, can_ici ? SOMBRE : TXT);
        zone(W - 4 - l - 2, 29, l + 4, 22, B_CAN_ICI);
    }
    decoupe(0, Y_LISTE, W, 240);
    int max_dec = nvue_can * H_LIGNE - (240 - Y_LISTE) + 4;
    if (max_dec < 0) max_dec = 0;
    if (!tc_appui || tc_z.id < B_LISTE || tc_z.id >= B_LISTE + 40) {
        liste_dec += liste_v;
        liste_v *= 0.9f;
        if (fabsf(liste_v) < 0.2f) liste_v = 0;
    }
    if (liste_dec < 0) { liste_dec = 0; liste_v = 0; }
    if (liste_dec > max_dec) { liste_dec = (float)max_dec; liste_v = 0; }
    int premier = (int)(liste_dec / H_LIGNE);
    float a = kw::bande_min_khz(), b = kw::bande_max_khz();
    for (int i = premier; i < nvue_can && i < premier + 8; i++) {
        const vhf::Canal *c = vue_can[i];
        int y = Y_LISTE + i * H_LIGNE - (int)liste_dec;
        bool ap = tc_appui && !tc_glisse && tc_z.id == B_LISTE + (i - premier);
        bool courant = owrx && fabs(c->khz - cfg::R.freq_khz) < 0.5;
        rect_arrondi(4, y, W - 8, H_LIGNE - 3, 6, ap ? melange(PAN, TXT, 40) : PAN);
        if (courant) contour_arrondi(4, y, W - 8, H_LIGNE - 3, 6, 1.2f, BLEU);
        int ec = etat_can[i];
        disque(12, y + 14, 3.5f, ec == 2 ? VERT : (ec == 1 ? CYAN : TXT2), ec ? 255 : 120);
        char f[16];
        snprintf(f, sizeof f, "%.3f", c->khz / 1000.0);
        for (char *q = f; *q; q++) if (*q == '.') *q = ',';
        texte(20, y + 7, f, POLICE_13, AMBRE);
        texte(84, y + 2, tronquer(c->nom, POLICE_13, 308), POLICE_13, TXT);
        char l2[64];
        if (c->lat != 999) snprintf(l2, sizeof l2, "%s · %u km", c->type, c->km);
        else snprintf(l2, sizeof l2, "%s · %s", vhf::nom_categorie(c->cat), c->type);
        texte(84, y + 16, tronquer(l2, POLICE_11, 308), POLICE_11, TXT2);
        zone(4, y, W - 8, H_LIGNE - 3, B_LISTE + (i - premier), Z_GLISSE);
    }
    sans_decoupe();
    if (nvue_can == 0) {
        bool filtre = can_ici && owrx && n_can_total > 0;
        texte(CX, 100, filtre ? "Ce récepteur ne capte aucun de ces canaux" : "Aucun canal", filtre ? POLICE_13 : POLICE_16, TXT, 255, CENTRE);
        texte(CX, 122, filtre ? "Choisis un autre récepteur VHF/UHF," : "Aucun aérodrome à moins de 200 km du récepteur", POLICE_11, TXT2, 255, CENTRE);
        if (filtre) texte(CX, 137, "ou touche \"Ici\" pour voir toute la liste", POLICE_11, TXT2, 255, CENTRE);
    } else if (!owrx) {
        rect(0, 222, W, 18, PAN, 235);
        texte(CX, 224, "Pour écouter : Récepteurs > VHF/UHF", POLICE_11, AMBRE, 255, CENTRE);
    }
}

// ============================ WHAT TO HEAR ====================================
// Suggestions by time, season and position of the receiver (quoi.cpp), then, on request, measurement
// of the real activity: the KiwiSDR waterfall visits each band (the sound is not touched); on an
// OpenWebRX receiver, it is the spectrum of the current band (changing band would disturb the other listeners).
struct QLigne { quoi::Sugg s; uint8_t dispo; uint8_t mesure; int16_t sig; float db; double f_fort; };
static QLigne *ql = nullptr;                    // [quoi::MAX_SUGG] in PSRAM
static int nq = 0, q_cat = quoi::OC, q_dispo = 0;
static uint32_t t_q = 0, v_q_vhf = 0xFFFFFFFF, v_q_pl = 0xFFFFFFFF;
static bool q_rx = false;                       // position: the receiver's (otherwise the board's)
// measurement results, kept 15 minutes for the same receiver
struct QMes { double a, b; int16_t sig; float db; double f_fort; };
static PS_TAB(QMes, q_mes, [quoi::MAX_SUGG]);
static int nq_mes = 0;
static uint32_t q_mes_t = 0, q_mes_gen = 0;
static const uint32_t Q_MES_VALIDE_MS = 15u * 60u * 1000u;
// measurement in progress (KiwiSDR)
static bool qm_web = false;                     // measurement requested by the web page: goes on whatever the screen
static int qm_phase = 0, qm_i = -1, qm_fait = 0, qm_total = 0;   // phase: 0 stopped, 1 waiting for the view, 2 waterfall lines
static uint32_t qm_t = 0, qm_n0 = 0;
static const float Q_SEUIL_DB = 12;
static const int Y_QUOI = 68;

static bool q_mes_valide() { return nq_mes > 0 && q_mes_gen == kw::generation() && t_ms - q_mes_t < Q_MES_VALIDE_MS; }

// position of the receiver listened to: announced by it (OpenWebRX) or read in the lists; otherwise the board's
static void q_contexte()
{
    static uint32_t gen = 0xFFFFFFFF, t = 0;
    static float la = 0, lo = 0;
    static bool rx = false;
    q_ctx.epoch = plat_epoch();
    if (gen != kw::generation() || t_ms - t > 60000 || (!rx && t_ms - t > 5000)) {    // the search in the lists is not redone all the time
        gen = kw::generation();
        t = t_ms;
        la = cfg::R.lat; lo = cfg::R.lon; rx = false;
        if (kw::etat() != kw::ARRET && cfg::R.hote[0]) {
            if (cfg::R.proto == cfg::OWRX) {
                if (kw::position_recepteur(&la, &lo)) rx = true;
                else {
                    static const owl::RecepteurVHF **v = (const owl::RecepteurVHF **)plat_malloc_ps(sizeof(void *) * owl::MAX_VHF);
                    int n = v ? owl::chercher("", v, owl::MAX_VHF) : 0;
                    for (int i = 0; i < n; i++)
                        if (strstr(v[i]->url, cfg::R.hote) && (v[i]->lat != 0 || v[i]->lon != 0)) { la = v[i]->lat; lo = v[i]->lon; rx = true; break; }
                }
            } else {
                const srv::Serveur *v[8];
                int n = srv::chercher(cfg::R.hote, v, 8);
                for (int i = 0; i < n; i++)
                    if (!strcmp(v[i]->hote, cfg::R.hote) && (v[i]->lat != 0 || v[i]->lon != 0)) { la = v[i]->lat; lo = v[i]->lon; rx = true; break; }
            }
        }
    }
    q_ctx.lat = la; q_ctx.lon = lo;
    q_rx = rx;
}

// 2: can be heard at once; 1: in another band of this receiver (OpenWebRX); 0: not covered
static int q_ecoutable(quoi::Sugg &s, bool maj = true)
{
    if (kw::etat() != kw::ACTIF) return 0;
    float bmin = kw::bande_min_khz(), bmax = kw::bande_max_khz();
    if (cfg::R.proto != cfg::OWRX) {
        if (s.mode == cfg::WFM) return 0;
        return s.f >= bmin && s.f <= bmax ? 2 : 0;
    }
    int e = canal_ecoutable(s.f, maj);
    if (e) return e;
    if (s.a < s.b) {                                    // the usual frequency is not covered: another one in the range?
        static const float T[3] = { 0.5f, 0.25f, 0.75f };
        for (float t : T) {
            double f = s.a + (s.b - s.a) * t;
            int e2 = canal_ecoutable(f, maj);
            if (e2) { s.f = f; return e2; }
        }
    }
    return 0;
}

static int q_niveau(const QLigne &l)
{
    if (!l.mesure) return l.s.niveau;
    if (l.s.a == l.s.b) return l.sig > 0 ? (l.db >= 25 ? 5 : 4) : 0;
    return quoi::niveau_mesure(l.sig);
}

static void q_trier()
{
    std::stable_sort(ql, ql + nq, [](const QLigne &x, const QLigne &y) {
        if ((x.dispo > 0) != (y.dispo > 0)) return x.dispo > 0;
        return q_niveau(x) > q_niveau(y);
    });
}

static void q_maj()
{
    if (!ql) ql = (QLigne *)plat_malloc_ps(sizeof(QLigne) * quoi::MAX_SUGG);
    if (!ql) return;
    if (qm_phase) return;                               // no new list during the measurement
    t_q = t_ms;
    v_q_vhf = vhf::version();
    v_q_pl = kw::version_plages();
    q_contexte();
    static quoi::Sugg *tmp = (quoi::Sugg *)plat_malloc_ps(sizeof(quoi::Sugg) * quoi::MAX_SUGG);
    if (!tmp) return;
    int n = quoi::proposer(q_ctx, q_cat, tmp, quoi::MAX_SUGG);
    bool mes = q_mes_valide();
    if (!mes) nq_mes = 0;
    q_dispo = 0;
    for (int i = 0; i < n; i++) {
        QLigne &l = ql[i];
        l.s = tmp[i];
        l.dispo = (uint8_t)q_ecoutable(l.s);
        if (l.dispo) q_dispo++;
        l.mesure = 0; l.sig = 0; l.db = 0; l.f_fort = 0;
        for (int k = 0; mes && k < nq_mes; k++)
            if (q_mes[k].a == l.s.a && q_mes[k].b == l.s.b) { l.mesure = 1; l.sig = q_mes[k].sig; l.db = q_mes[k].db; l.f_fort = q_mes[k].f_fort; break; }
    }
    nq = n;
    q_trier();
}

static void q_noter(QLigne &l, int sig, float db, double f_fort)
{
    l.mesure = 1; l.sig = (int16_t)sig; l.db = db; l.f_fort = f_fort;
    for (int k = 0; k < nq_mes; k++)
        if (q_mes[k].a == l.s.a && q_mes[k].b == l.s.b) { q_mes[k].sig = (int16_t)sig; q_mes[k].db = db; q_mes[k].f_fort = f_fort; return; }
    if (nq_mes < quoi::MAX_SUGG) { q_mes[nq_mes].a = l.s.a; q_mes[nq_mes].b = l.s.b; q_mes[nq_mes].sig = (int16_t)sig; q_mes[nq_mes].db = db; q_mes[nq_mes].f_fort = f_fort; nq_mes++; }
}

// KiwiSDR zoom that shows the whole range (a single frequency: about thirty kHz around it)
static int q_zoom(const quoi::Sugg &s)
{
    float bw = kw::bande_max_khz() - kw::bande_min_khz();
    float besoin = s.a < s.b ? (float)(s.b - s.a) * 1.1f : 20.0f;
    int z = 0;
    while (z < 14 && bw / (float)(1 << (z + 1)) >= besoin) z++;
    return z;
}

static void q_mesure_fin(const char *pourquoi)
{
    if (!qm_phase) return;
    qm_phase = 0;
    qm_i = -1;
    kw::cascade_liberer();
    wf::effacer();
    span_aff = -1;                                      // the Radio screen starts again from a clean waterfall
    if (qm_fait > 0) { q_mes_t = t_ms; q_mes_gen = kw::generation(); }
    q_trier();
    liste_dec = 0; liste_v = 0;
    if (pourquoi) message(pourquoi);
}

static bool q_suivant()
{
    for (int i = qm_i + 1; i < nq; i++)
        if (ql[i].dispo == 2 && !ql[i].mesure) {
            qm_i = i;
            const quoi::Sugg &s = ql[i].s;
            kw::cascade_forcer((float)((s.a + s.b) / 2), q_zoom(s));
            qm_phase = 1;
            qm_t = t_ms;
            return true;
        }
    return false;
}

static void q_mesurer(bool web = false)
{
    if (qm_phase) { q_mesure_fin("Mesure arrêtée"); return; }
    qm_web = web;
    if (kw::etat() != kw::ACTIF) { message("Connecte-toi d'abord à un récepteur"); return; }
    q_maj();
    if (!ql) return;
    if (sc_sens) scan_arreter();
    if (cfg::R.proto != cfg::OWRX || !q_mes_valide()) {   // OpenWebRX: the measurements of the other bands remain
        nq_mes = 0;
        for (int i = 0; i < nq; i++) ql[i].mesure = 0;
    }
    if (cfg::R.proto == cfg::OWRX) {                    // at once: the spectrum of the current band
        const float *db = nullptr;
        uint32_t cpt = 0;
        int n = kw::spectre_bande(&db, &cpt);
        if (n <= 0 || !db) { message("Spectre pas encore reçu : réessaie"); return; }
        float bmin = kw::bande_min_khz(), bmax = kw::bande_max_khz();
        int faits = 0, ailleurs = 0;
        for (int i = 0; i < nq; i++) {
            if (ql[i].dispo == 1) ailleurs++;
            if (ql[i].dispo != 2) continue;
            double ff = 0; float au = 0;
            int sig = quoi::compter(db, n, bmin, (bmax - bmin) / n, ql[i].s.a, ql[i].s.b, Q_SEUIL_DB, ql[i].s.larg, &ff, &au);
            if (sig < 0) continue;
            q_noter(ql[i], sig, au, ff);
            faits++;
        }
        if (!faits) { message("Rien à mesurer dans la bande en cours"); return; }
        q_mes_t = t_ms; q_mes_gen = kw::generation();
        q_trier();
        liste_dec = 0; liste_v = 0;
        message(ailleurs ? "Mesuré : bande en cours seulement" : "Mesure faite");
        return;
    }
    if (kw::sans_cascade()) { message("Pas de waterfall : mesure impossible"); return; }
    qm_total = 0;
    for (int i = 0; i < nq; i++) if (ql[i].dispo == 2) qm_total++;
    if (!qm_total) { message("Rien à mesurer ici"); return; }
    qm_fait = 0;
    qm_i = -1;
    kw::pause_etiquettes(true);
    if (web && ecran != E_QUOI) message("Mesure des bandes…");
    q_suivant();
}

// at each frame: advances the measurement (KiwiSDR)
static void quoi_tic()
{
    static uint32_t t_ctx = 0;
    if (t_ms - t_ctx > 2000 || !t_ctx) { t_ctx = t_ms ? t_ms : 1; if (!qm_phase) q_contexte(); }   // also for the web page
    if (!qm_phase) return;
    if (kw::etat() != kw::ACTIF || !ql) { q_mesure_fin("Mesure arrêtée : déconnecté"); return; }
    if (ecran != E_QUOI && !qm_web) { q_mesure_fin(nullptr); return; }     // the screen was left
    uint32_t age = t_ms - qm_t;
    if (qm_phase == 1) {
        if (age < 500) return;                          // the time for the new view to arrive
        wf::effacer();
        qm_n0 = wf::compteur();
        qm_phase = 2;
        qm_t = t_ms;
        return;
    }
    bool pret = wf::compteur() - qm_n0 >= 4;
    if (!pret && age < 4000) return;
    if (pret && qm_i >= 0 && qm_i < nq) {
        QLigne &l = ql[qm_i];
        float kpp = khz_par_px();
        double f0 = kw::cascade_centre_khz() - kw::cascade_largeur_khz() / 2;
        double ff = 0; float au = 0;
        int sig = quoi::compter(wf::spectre(), wf::L, f0, kpp, l.s.a, l.s.b, Q_SEUIL_DB, l.s.larg, &ff, &au);
        if (sig >= 0) { q_noter(l, sig, au, ff); qm_fait++; }
    }
    if (!q_suivant()) {
        q_mesure_fin(qm_fait ? "Mesure faite" : "Pas de waterfall : mesure impossible");
    }
}

// ---- redirection: this receiver does not cover the suggestion -> the nearest suitable receiver, then the frequency ----
struct QrEtat {
    bool actif;
    quoi::Sugg s;
    double f;
    int essais;
    uint32_t t, t_actif, gen;
    char quitte[64];                // receiver being left (it does not cover the band)
    char vus[5][64];                // receivers already tried (host or address)
    int nvus;
};
static PS_OBJ(QrEtat, qr);                      // PSRAM

static bool qr_deja(const char *h) { for (int i = 0; i < qr.nvus; i++) if (!strcmp(qr.vus[i], h)) return true; return false; }
static void qr_noter(const char *h) { if (qr.nvus < 5) snprintf(qr.vus[qr.nvus++], 64, "%.63s", h); }

static void q_regler_kiwi(const quoi::Sugg &s, double f)
{
    if (sc_sens) scan_arreter();
    cfg::R.mode = s.mode;
    cfg::R.pas = (uint8_t)cfg::pas_par_defaut(s.mode, f);
    if (s.a < s.b) { int z = q_zoom(s); cfg::R.zoom = (uint8_t)(z > 0 ? z : 0); }   // the whole band on screen
    accorder(f);
    kw::regler_cascade();
}

// connection to the next suitable receiver, from nearest to farthest; false if there are none left
static bool qr_suivant()
{
    float la = q_ctx.lat, lo = q_ctx.lon;
    if (la == 0 && lo == 0) { la = cfg::R.lat; lo = cfg::R.lon; }
    char m[96];
    if (qr.s.cat == quoi::OC) {
        static const srv::Serveur **v = (const srv::Serveur **)plat_malloc_ps(sizeof(void *) * (srv::MAX_PUBLICS + srv::MAX_PERSO));
        if (!v) return false;
        const srv::Serveur *choix = nullptr;
        uint16_t km_choix = 65535;
        for (int r = 0; r < srv::NB_REGIONS; r++) {
            if (r == srv::PROCHES) continue;                // the other regions cover the whole list
            int n = srv::filtrer(r, v, srv::MAX_PUBLICS + srv::MAX_PERSO);
            for (int i = 0; i < n; i++) {
                if (!v[i]->perso && v[i]->umax && v[i]->users >= v[i]->umax) continue;      // full
                if (v[i]->lat == 0 && v[i]->lon == 0) continue;
                if (qr_deja(v[i]->hote)) continue;
                uint16_t km = srv::distance_km(la, lo, v[i]->lat, v[i]->lon);
                if (km < km_choix) { km_choix = km; choix = v[i]; }
            }
        }
        if (!choix) return false;
        qr_noter(choix->hote);
        snprintf(m, sizeof m, "Connexion à %s", choix->nom);
        message(m);
        connecter(choix->hote, choix->port, choix->mdp, choix->nom);
    } else {
        static const owl::RecepteurVHF **v = (const owl::RecepteurVHF **)plat_malloc_ps(sizeof(void *) * owl::MAX_VHF);
        if (!v) return false;
        int n = owl::chercher("", v, owl::MAX_VHF);
        uint8_t bit = qr.s.cat == quoi::UHF ? 2 : 1;
        const owl::RecepteurVHF *choix = nullptr;
        uint16_t km_choix = 65535;
        for (int i = 0; i < n; i++) {
            if (!(v[i]->bandes & bit) || qr_deja(v[i]->url)) continue;
            if (qr.quitte[0] && strstr(v[i]->url, qr.quitte)) continue;
            if (v[i]->lat == 0 && v[i]->lon == 0) continue;
            uint16_t km = srv::distance_km(la, lo, v[i]->lat, v[i]->lon);
            if (km < km_choix) { km_choix = km; choix = v[i]; }
        }
        if (!choix) return false;
        qr_noter(choix->url);
        snprintf(m, sizeof m, "Connexion à %s", choix->nom);
        message(m);
        if (!connecter_url(choix->url, choix->nom)) return qr_suivant();
    }
    qr.essais++;
    qr.t = t_ms;
    qr.t_actif = 0;
    qr.gen = kw::generation();
    return true;
}

static void q_rediriger(const quoi::Sugg &s, double f)
{
    memset(&qr, 0, sizeof qr);
    qr.s = s;
    qr.f = f;
    if (s.cat == quoi::OC ? srv::nb_publics() + srv::nb_perso() == 0 : owl::nb() == 0) {
        message(s.cat == quoi::OC ? "Liste des KiwiSDR vide : ouvre Récepteurs" : "Liste VHF/UHF vide : ouvre Récepteurs");
        return;
    }
    if (kw::etat() != kw::ARRET && cfg::R.hote[0]) { snprintf(qr.quitte, sizeof qr.quitte, "%s", cfg::R.hote); qr_noter(cfg::R.hote); }   // not the one being left
    qr.actif = true;
    if (!qr_suivant()) { qr.actif = false; message("Aucun récepteur adapté dans la liste"); return; }
    aller(E_RADIO);
}

// at each frame: next step of the redirection (receiver connected? does it cover the band? otherwise the next one)
static void qr_tic()
{
    if (!qr.actif) return;
    kw::Etat e = kw::etat();
    bool echec = e == kw::PERDU || e == kw::OCCUPE || e == kw::REFUS || e == kw::PANNE || (e != kw::ACTIF && t_ms - qr.t > 25000);
    if (e == kw::ARRET) { qr.actif = false; return; }               // the user stopped
    if (e == kw::ACTIF) {
        if (!qr.t_actif) qr.t_actif = t_ms ? t_ms : 1;
        if (cfg::R.proto != cfg::OWRX) {                            // KiwiSDR: all of shortwave
            q_regler_kiwi(qr.s, qr.f);
            qr.actif = false;
            return;
        }
        quoi::Sugg s = qr.s;
        s.f = qr.f;
        if (q_ecoutable(s)) { qr.actif = false; regler_canal(s.f, s.mode); return; }
        if (t_ms - qr.t_actif < 8000) return;                       // its bands are arriving (status.json)
        echec = true;                                               // this receiver does not cover this band
    }
    if (!echec) return;
    rp_ecoutait = false;                                            // no resume on a failed try
    if (qr.essais >= 4 || !qr_suivant()) {
        qr.actif = false;
        message(qr.s.cat == quoi::OC ? "Aucun KiwiSDR libre trouvé" : "Aucun récepteur proche ne capte cette bande");
    }
}

// ============================ WORLD MAP ==================================
// The receivers on a map, with the night zone at the current time.
//  - zoom: the KY-040 rotary knob (one step = one level) or the + and - buttons on screen; 7 levels, from the whole
//    world (360 degrees wide) to x64 (5.6 degrees, a region);
//  - moving: drag the map with the finger;
//  - choosing: a short touch takes the receiver nearest to the finger; if there is none, the view zooms in there;
//  - listening: Listen button, or press on the rotary knob.
static int carte_niv = 0;                               // 0: world; n: zoom 2^n
static bool carte_vhf = false;
static bool carte_ft8 = false;                        // map opened from FT8: the stations heard on it
static char carte_ft8_ind[14] = "";                   // FT8 station touched (its callsign: the list moves on every 15 s)
static int carte_ft8_sel_i()
{
    if (!carte_ft8_ind[0]) return -1;
    for (int i = 0; i < f8::nb(); i++) if (f8::message(i).loc[0] && !strcmp(f8::message(i).indicatif, carte_ft8_ind)) return i;
    return -1;
}
static float carte_clon = 5, carte_clat = 30;           // centre of the view
static bool carte_placee = false;                       // the view has already been centred on my position
static const srv::Serveur *carte_k = nullptr;           // chosen receiver
static const owl::RecepteurVHF *carte_v = nullptr;
static const int Y_CARTE = 28, H_CARTE = 240 - 28, CARTE_NIV_MAX = 6;   // the map takes the whole screen under the header
// the receivers of the displayed list (read again once a second, not at each frame)
struct CartePt { float lat, lon; uint16_t c; uint8_t plein; const void *p; };
static CartePt *carte_pts = nullptr;
static int carte_npts = 0;
static uint32_t carte_t_pts = 0;
static bool carte_pts_vhf = false;

static void carte_vue(float *lon0, float *lat_haut, float *span)
{
    float sp = 360.0f / (float)(1 << carte_niv);
    const float vs = sp * H_CARTE / W;                // height of the view in degrees (map wider than tall)
    float lo = carte_clon - sp / 2, la = carte_clat + vs / 2;
    if (lo < -180) lo = -180;
    if (lo > 180 - sp) lo = 180 - sp;
    if (la > 90) la = 90;
    if (la < -90 + vs) la = -90 + vs;
    if (carte_niv) {                                    // the centre stays in the map (in World view, the aimed place is kept for the next zoom)
        carte_clon = lo + sp / 2;
        carte_clat = la - vs / 2;
    } else carte_clat = la - vs / 2;                  // World view: only the vertical drag is still useful
    *lon0 = lo; *lat_haut = la; *span = sp;
}

static void carte_points()
{
    const int MAXP = srv::MAX_PUBLICS + srv::MAX_PERSO;
    if (!carte_pts) carte_pts = (CartePt *)plat_malloc_ps(sizeof(CartePt) * MAXP);
    if (!carte_pts) return;
    if (carte_t_pts && t_ms - carte_t_pts < 1000 && carte_pts_vhf == carte_vhf) return;
    carte_t_pts = t_ms ? t_ms : 1;
    carte_pts_vhf = carte_vhf;
    carte_npts = 0;
    if (!carte_vhf) {
        static const srv::Serveur **v = (const srv::Serveur **)plat_malloc_ps(sizeof(void *) * MAXP);
        for (int reg = 0; reg < srv::NB_REGIONS && v; reg++) {
            if (reg == srv::PROCHES) continue;
            int n = srv::filtrer(reg, v, MAXP);
            for (int i = 0; i < n && carte_npts < MAXP; i++) {
                if (v[i]->lat == 0 && v[i]->lon == 0) continue;
                bool plein = !v[i]->perso && v[i]->umax && v[i]->users >= v[i]->umax;
                carte_pts[carte_npts++] = CartePt{ v[i]->lat, v[i]->lon, plein ? rgb(120, 126, 140) : VERT, (uint8_t)plein, v[i] };
            }
        }
    } else {
        static const owl::RecepteurVHF **v = (const owl::RecepteurVHF **)plat_malloc_ps(sizeof(void *) * owl::MAX_VHF);
        int n = v ? owl::chercher("", v, owl::MAX_VHF) : 0;
        for (int i = 0; i < n && carte_npts < MAXP; i++) {
            if (v[i]->lat == 0 && v[i]->lon == 0) continue;
            carte_pts[carte_npts++] = CartePt{ v[i]->lat, v[i]->lon, CYAN, 0, v[i] };
        }
    }
}

// sun position: declination (rad) and longitude of the point where it is noon (deg)
static bool carte_soleil(float *decl, float *lon_midi)
{
    uint32_t ep = plat_epoch();
    if (!ep) return false;
    uint32_t j = (ep / 86400u) % 1461u;                 // 4-year cycle: the day of the year to within one day
    float jour = fmodf((float)j, 365.25f);
    *decl = -23.44f * cosf(6.2831853f * (jour + 10) / 365.25f) * 3.14159265f / 180;
    float h = (ep % 86400u) / 3600.0f;
    *lon_midi = (12.0f - h) * 15.0f;
    return true;
}

// > 0: day; < 0: night (sine of the sun's elevation)
static float carte_lumiere(float lat, float lon, float decl, float lon_midi)
{
    float la = lat * 3.14159265f / 180, an = (lon - lon_midi) * 3.14159265f / 180;
    return sinf(la) * sinf(decl) + cosf(la) * cosf(decl) * cosf(an);
}

// zoom by one level; around the chosen receiver if there is one, otherwise around the centre of the screen
static void carte_zoomer(int d)
{
    int n = carte_niv + d;
    if (n < 0) n = 0;
    if (n > CARTE_NIV_MAX) n = CARTE_NIV_MAX;
    if (n == carte_niv) return;
    if (d > 0 && (carte_k || carte_v)) {
        carte_clon = carte_k ? carte_k->lon : carte_v->lon;
        carte_clat = carte_k ? carte_k->lat : carte_v->lat;
    }
    carte_niv = n;
}

static void carte_ecouter()
{
    if (carte_k) connecter(carte_k->hote, carte_k->port, carte_k->mdp, carte_k->nom);
    else if (carte_v) connecter_url(carte_v->url, carte_v->nom);
    else { message("Touche d'abord un récepteur sur la carte"); return; }
    aller(E_RADIO);
}

static void ecran_carte()
{
    rect(0, 0, W, 240, FOND);
    entete("Carte");
    {   // displayed lists, zoom level
        static const char *N[2] = { "KiwiSDR", "VHF/UHF" };
        int x = 96;
        for (int i = 0; i < 2; i++) {
            int l = largeur_texte(N[i], POLICE_11) + 14;
            bool on = (i == 1) == carte_vhf;
            rect_arrondi(x, 4, l, 19, 9, on ? BLEU : PAN);
            if (!on) contour_arrondi(x, 4, l, 19, 9, 1, LIGNE);
            texte(x + l / 2, 7, N[i], POLICE_11, on ? SOMBRE : TXT, 255, CENTRE);
            zone(x, 0, l, 26, B_CARTE_KIWI + i);
            x += l + 3;
        }
        photo_x = x + 3;                // photo button after the tabs
        // the zoom and "World" always stay visible at the top right
        char z[12];
        snprintf(z, sizeof z, "×%d", 1 << carte_niv);
        texte(W - 70, 8, z, POLICE_11, carte_niv ? AMBRE : TXT2, 255, DROITE);
        bouton(W - 64, 3, 60, 20, "Monde", B_CARTE_MONDE, 0, POLICE_11);
    }
    float lon0, lat_haut, span;
    carte_vue(&lon0, &lat_haut, &span);
    float dpp = span / (float)W;                          // degrees per pixel
    float decl = 0, lon_midi = 0;
    bool heure = carte_soleil(&decl, &lon_midi);
    // background: land / sea, day / twilight / night, drawn in segments of the same colour
    static const uint16_t MER[3] = { rgb(4, 10, 24), rgb(10, 26, 52), rgb(16, 44, 84) };
    static const uint16_t TERRE[3] = { rgb(38, 52, 50), rgb(46, 72, 54), rgb(62, 100, 66) };
    static PS_TAB(float, ccol, [W]);
    static PS_TAB(int16_t, mcol, [W]);                           // map column for each screen column
    const float ppd = CARTE_L / 360.0f;                 // map points per degree
    for (int x = 0; x < W; x++) {
        ccol[x] = cosf((lon0 + (x + 0.5f) * dpp - lon_midi) * 3.14159265f / 180);
        int mx = (int)((lon0 + (x + 0.5f) * dpp + 180) * ppd);
        mcol[x] = (int16_t)(mx < 0 ? 0 : (mx >= CARTE_L ? CARTE_L - 1 : mx));
    }
    for (int y = 0; y < H_CARTE; y++) {
        float lat = lat_haut - (y + 0.5f) * dpp;
        int my = (int)((90 - lat) * ppd);
        if (my < 0) my = 0;
        if (my >= CARTE_H) my = CARTE_H - 1;
        const uint8_t *ligne = CARTE_TERRE + my * (CARTE_L / 8);
        float la = lat * 3.14159265f / 180, a = sinf(la) * sinf(decl), b = cosf(la) * cosf(decl);
        int debut = 0;
        uint16_t c_prec = 0;
        for (int x = 0; x <= W; x++) {
            uint16_t c = 0;
            if (x < W) {
                int mx = mcol[x];
                bool terre = (ligne[mx >> 3] >> (7 - (mx & 7))) & 1;
                float s = heure ? a + b * ccol[x] : 1;
                int niv = s > 0.03f ? 2 : (s > -0.12f ? 1 : 0);
                c = terre ? TERRE[niv] : MER[niv];
            }
            if (x == 0) c_prec = c;
            if (x == W || c != c_prec) { rect(debut, Y_CARTE + y, x - debut, 1, c_prec); debut = x; c_prec = c; }
        }
    }
    decoupe(0, Y_CARTE, W, Y_CARTE + H_CARTE);
    auto vers_ecran = [&](float lat, float lon, float *x, float *y) {
        *x = (lon - lon0) / dpp;
        *y = Y_CARTE + (lat_haut - lat) / dpp;
        return *x >= -6 && *x < W + 6 && *y >= Y_CARTE - 6 && *y < Y_CARTE + H_CARTE + 6;
    };
    float px, py;
    if (heure && vers_ecran(decl * 180 / 3.14159265f, lon_midi < -180 ? lon_midi + 360 : lon_midi, &px, &py)) {   // the sun
        halo(px, py, 9, JAUNE, 70);
        disque(px, py, 3.5f, JAUNE);
    }
    // the receivers: bigger when zooming in
    carte_points();
    static const float RAYON[CARTE_NIV_MAX + 1] = { 0, 1.8f, 2.4f, 3.0f, 3.8f, 4.6f, 5.2f };
    int visibles = 0;
    for (int i = 0; i < carte_npts && carte_pts && !carte_ft8; i++) {
        const CartePt &q = carte_pts[i];
        if (!vers_ecran(q.lat, q.lon, &px, &py)) continue;
        visibles++;
        if (carte_niv == 0) rect((int)px - 1, (int)py - 1, 2, 2, q.c);       // World view: a small square, faster
        else {
            float r = RAYON[carte_niv];
            if (nav_exp && !carte_vhf) {                    // Exploration: size = listeners
                const srv::Serveur *sv = (const srv::Serveur *)q.p;
                int u = sv->users > 8 ? 8 : sv->users;
                r *= 0.8f + 0.15f * u;
            }
            if (carte_niv >= 3) disque(px, py, r + 1.2f, rgb(0, 0, 0), 150);     // outline: the dots stand out
            disque(px, py, r, q.c);
        }
    }
    // Exploration: the 5 most active receivers (with free slots) pulse
    if (nav_exp && !carte_vhf && !carte_ft8 && carte_pts) {
        int top[5], nt = 0;
        for (int i = 0; i < carte_npts; i++) {          // the 5 largest listener counts, sorted
            const CartePt &q = carte_pts[i];
            int u = ((const srv::Serveur *)q.p)->users;
            if (q.plein || !u || !vers_ecran(q.lat, q.lon, &px, &py)) continue;
            int k = nt;
            while (k > 0 && ((const srv::Serveur *)carte_pts[top[k - 1]].p)->users < u) { if (k < 5) top[k] = top[k - 1]; k--; }
            if (k < 5) { top[k] = i; if (nt < 5) nt++; }
        }
        float ph = (float)((t_ms / 125) % 8) / 8.0f;
        for (int k = 0; k < nt; k++) {
            const CartePt &q = carte_pts[top[k]];
            vers_ecran(q.lat, q.lon, &px, &py);
            anneau(px, py, 5 + ph * 9, 1.5f, VERT, (uint8_t)(220 * (1 - ph)));
        }
        const char *lg = "taille = auditeurs · anneau = actif et places libres";
        int l = largeur_texte(tr::t(lg), POLICE_11);
        rect_arrondi(4, Y_CARTE + 4, l + 10, 15, 5, rgb(0, 0, 0), 150);
        texte(9, Y_CARTE + 5, lg, POLICE_11, TXT);
    }
    // few receivers on screen: their names (without overlapping)
    if (carte_niv >= 2 && visibles > 0 && visibles <= 14 && !carte_ft8) {
        int ey[14], ex0[14], ex1[14], ne = 0;
        for (int i = 0; i < carte_npts && carte_pts; i++) {
            const CartePt &q = carte_pts[i];
            if (!vers_ecran(q.lat, q.lon, &px, &py)) continue;
            const char *nom = carte_vhf ? ((const owl::RecepteurVHF *)q.p)->nom : ((const srv::Serveur *)q.p)->nom;
            const char *t = tronquer(nom, POLICE_11, 96);
            int l = largeur_texte(t, POLICE_11), x = (int)px + 8, y = (int)py - 7;
            int droite = y < Y_CARTE + 80 ? W - 42 : W - 4;  // top right: the zoom buttons
            if (x + l > droite) x = (int)px - 8 - l;    // near the right edge: to the left of the dot
            if (x < 2 || y < Y_CARTE + 1 || y > Y_CARTE + H_CARTE - 13) continue;
            bool gene = false;
            for (int k = 0; k < ne && !gene; k++) gene = abs(ey[k] - y) < 12 && x < ex1[k] + 4 && x + l > ex0[k] - 4;
            if (gene || ne >= 14) continue;
            ey[ne] = y; ex0[ne] = x; ex1[ne] = x + l; ne++;
            rect_arrondi(x - 3, y - 1, l + 6, 14, 4, rgb(0, 0, 0), 150);
            texte(x, y, t, POLICE_11, q.plein ? TXT2 : TXT);
        }
    }
    if (carte_niv == 0 && vers_ecran(carte_clat, carte_clon, &px, &py)) {      // frame: what the next zoom step will show
        float l = 160, h = 80;
        float cx = px < l / 2 ? l / 2 : (px > W - l / 2 ? W - l / 2 : px);
        float cy = py < Y_CARTE + h / 2 ? Y_CARTE + h / 2 : (py > Y_CARTE + H_CARTE - h / 2 ? Y_CARTE + H_CARTE - h / 2 : py);
        contour_arrondi((int)(cx - l / 2), (int)(cy - h / 2), (int)l, (int)h, 4, 1, TXT, 90);
    }
    // FT8: the stations heard (last 30 minutes), in yellow; general calls (CQ) in green
    if (carte_ft8) {
        uint32_t maintenant = plat_epoch();
        int noms = 0;
        for (int i = 0; i < f8::nb(); i++) {
            const f8::Message &m = f8::message(i);
            if (!m.loc[0] || (maintenant && maintenant - m.periode > 1800)) continue;
            bool deja = false;                          // only once per station (the most recent)
            for (int k = 0; k < i && !deja; k++) deja = !strcmp(f8::message(k).indicatif, m.indicatif) && f8::message(k).loc[0];
            if (deja || !vers_ecran(m.lat, m.lon, &px, &py)) continue;
            uint16_t c = m.cq ? VERT : JAUNE;
            rect((int)px - 3, (int)py - 3, 7, 7, rgb(0, 0, 0), 160);
            rect((int)px - 2, (int)py - 2, 5, 5, c);
            if (carte_niv >= 1 && noms < 25) {
                int l = largeur_texte(m.indicatif, POLICE_11);
                if (px + 6 + l < W - 42 && py > Y_CARTE + 6) { texte((int)px + 6, (int)py - 7, m.indicatif, POLICE_11, c, 230); noms++; }
            }
        }
        if (carte_ft8_sel_i() >= 0) {
            const f8::Message &m = f8::message(carte_ft8_sel_i());
            if (vers_ecran(m.lat, m.lon, &px, &py)) anneau(px, py, 7, 2, TXT);
        }
        if (kw::etat() == kw::ACTIF && q_rx && vers_ecran(q_ctx.lat, q_ctx.lon, &px, &py)) {   // the receiver: where we hear from
            disque(px, py, 4, AMBRE);
        }
    }
    // my position, the receiver listened to, the chosen receiver
    if (vers_ecran(cfg::R.lat, cfg::R.lon, &px, &py)) { rect((int)px - 5, (int)py, 11, 1, TXT); rect((int)px, (int)py - 5, 1, 11, TXT); }
    if (kw::etat() != kw::ARRET && q_rx && vers_ecran(q_ctx.lat, q_ctx.lon, &px, &py)) anneau(px, py, carte_niv ? 9 : 5, 1.6f, AMBRE);
    float sla = 0, slo = 0;
    bool choisi = carte_k || carte_v;
    if (carte_k) { sla = carte_k->lat; slo = carte_k->lon; }
    if (carte_v) { sla = carte_v->lat; slo = carte_v->lon; }
    if (choisi && vers_ecran(sla, slo, &px, &py)) {
        float rr = RAYON[carte_niv] + 5;
        anneau(px, py, rr, 2, TXT);
        anneau(px, py, rr + 3 + 2 * sinf(t_ms / 300.0f), 1, TXT, 120);       // the ring breathes: it is spotted at once
    }
    sans_decoupe();
    zone(0, Y_CARTE, W, H_CARTE, B_CARTE, Z_GLISSE);
    // zoom buttons, for those without the rotary knob
    for (int k = 0; k < 2; k++) {
        int by = Y_CARTE + 6 + k * 36, id = k ? B_CARTE_MOINS : B_CARTE_PLUS;
        bool possible = k ? carte_niv > 0 : carte_niv < CARTE_NIV_MAX;
        bool ap = tc_appui && tc_z.id == id;
        rect_arrondi(W - 36, by, 30, 30, 7, ap ? melange(BTN, TXT, 80) : rgb(10, 16, 30), 215);
        contour_arrondi(W - 36, by, 30, 30, 7, 1, LIGNE, 230);
        texte(W - 21, by + 2, k ? "−" : "+", POLICE_22, possible ? TXT : TXT2, possible ? 255 : 110, CENTRE);
        zone(W - 40, by - 3, 40, 36, id, Z_APPUI);
    }
    // bottom: the chosen receiver, or the instructions
    // translucent banner over the bottom of the map (instead of a panel that made it shorter)
    const int HB = 46, yb0 = 240 - HB - 4;
    rect_arrondi(4, yb0, W - 8 - 42, HB, 8, rgb(6, 12, 24), 200);
    contour_arrondi(4, yb0, W - 8 - 42, HB, 8, 1, LIGNE, 200);
    int yb = yb0 + 2;
    if (carte_ft8 && carte_ft8_sel_i() >= 0) {
        const f8::Message &m = f8::message(carte_ft8_sel_i());
        char t[96];
        snprintf(t, sizeof t, "%s · %s", m.indicatif, m.pays[0] ? m.pays : m.loc);
        texte(8, yb + 2, tronquer(t, POLICE_13, W - 70), POLICE_13, m.cq ? VERT : JAUNE);
        uint32_t age = plat_epoch() > m.periode ? plat_epoch() - m.periode : 0;
        snprintf(t, sizeof t, "%s · %+d dB · %u km du récepteur · il y a %u min", m.loc, m.snr, m.km, (unsigned)(age / 60));
        texte(8, yb + 22, tronquer(t, POLICE_11, W - 70), POLICE_11, TXT2);
    } else if (carte_ft8 && !choisi) {
        int n = 0;
        for (int i = 0; i < f8::nb(); i++) n += f8::message(i).loc[0] != 0;
        char t[64];
        snprintf(t, sizeof t, "FT8 : %d message%s avec locator", n, n > 1 ? "s" : "");
        texte((W - 42) / 2, yb + 4, t, POLICE_13, TXT, 255, CENTRE);
        texte((W - 42) / 2, yb + 24, "Vert : appel général (CQ) · touche une station", POLICE_11, TXT2, 255, CENTRE);
    } else if (choisi) {
        const char *nom = carte_k ? carte_k->nom : carte_v->nom;
        texte(8, yb + 2, tronquer(nom, POLICE_13, 302), POLICE_13, TXT);
        char t[96], d[24] = "";
        uint16_t km = srv::distance_km(cfg::R.lat, cfg::R.lon, sla, slo);
        if (km >= 1000) snprintf(d, sizeof d, "%u %03u km", km / 1000, km % 1000); else snprintf(d, sizeof d, "%u km", km);
        float lu = carte_lumiere(sla, slo, decl, lon_midi);
        const char *jn = !heure ? "" : (lu > 0.03f ? " · jour" : (lu > -0.12f ? " · crépuscule" : " · nuit"));
        if (carte_k && carte_k->umax) snprintf(t, sizeof t, "%s · %u/%u auditeurs%s", d, carte_k->users, carte_k->umax, jn);
        else snprintf(t, sizeof t, "%s%s", d, jn);
        texte(8, yb + 22, tronquer(t, POLICE_11, 302), POLICE_11, TXT2);
        bouton(W - 42 - 86, yb + 3, 76, 38, "Écouter", B_CARTE_ECOUTER, 1, POLICE_13);
    } else {
        texte((W - 42) / 2, yb + 4, "Touche un récepteur pour le choisir", POLICE_13, TXT, 255, CENTRE);
        const char *l2 = mol_reglage && mol_existe ? "Bouton rotatif : zoom · doigt qui glisse : déplacer la carte"
                                     : "+ et − : zoom · doigt qui glisse : déplacer la carte";
        texte((W - 42) / 2, yb + 24, tronquer(l2, POLICE_11, W - 60), POLICE_11, TXT2, 255, CENTRE);
    }
}

// the finger slides on the map: it follows
static void carte_glisser(int dx, int dy)
{
    float lon0, lat_haut, span;
    carte_vue(&lon0, &lat_haut, &span);
    float dpp = span / (float)W;
    if (carte_niv) carte_clon -= dx * dpp;              // World view: the whole width is already on screen
    carte_clat += dy * dpp;
}

// short touch: the receiver nearest to the finger; otherwise, zoom in there
static void carte_toucher(int x, int y)
{
    float lon0, lat_haut, span;
    carte_vue(&lon0, &lat_haut, &span);
    float dpp = span / (float)W;
    float lon = lon0 + x * dpp, lat = lat_haut - (y - Y_CARTE) * dpp;
    if (carte_ft8) {                                    // FT8 stations first
        float mieux = 16.0f * 16.0f;
        int sel = -1;
        for (int i = 0; i < f8::nb(); i++) {
            const f8::Message &m = f8::message(i);
            if (!m.loc[0]) continue;
            float dx = (m.lon - lon) / dpp, dy = (m.lat - lat) / dpp, d = dx * dx + dy * dy;
            if (d < mieux) { mieux = d; sel = i; }
        }
        if (sel >= 0) { snprintf(carte_ft8_ind, sizeof carte_ft8_ind, "%s", f8::message(sel).indicatif); carte_k = nullptr; carte_v = nullptr; return; }
        carte_ft8_ind[0] = 0;
        carte_clon = lon; carte_clat = lat;             // nothing under the finger: zoom closer
        if (carte_niv < CARTE_NIV_MAX) carte_niv++;
        return;
    }
    carte_points();
    float mieux = 20.0f * 20.0f;                        // 20 pixels around the finger
    const CartePt *q = nullptr;
    for (int i = 0; i < carte_npts && carte_pts; i++) {
        float dx = (carte_pts[i].lon - lon) / dpp, dy = (carte_pts[i].lat - lat) / dpp, d = dx * dx + dy * dy;
        if (carte_pts[i].plein) d += 40;                // at equal distance, a free receiver
        if (d < mieux) { mieux = d; q = &carte_pts[i]; }
    }
    if (q) {
        carte_k = carte_vhf ? nullptr : (const srv::Serveur *)q->p;
        carte_v = carte_vhf ? (const owl::RecepteurVHF *)q->p : nullptr;
        return;
    }
    carte_k = nullptr; carte_v = nullptr;               // nothing under the finger: zoom closer to that place
    carte_clon = lon; carte_clat = lat;
    if (carte_niv < CARTE_NIV_MAX) carte_niv++;
}

static int premier_liste = 0;                     // first visible line of the screen list

// ============================ WEB RADIOS =====================================
// At the top the station playing; below, quick choices (favourites, France, genres) and the list.
// The search by name is done in the web page (keyboard).
static int wr_rapide = 0;                  // 0 favourites, 1 France, 2 news...
static bool wr_vue_fav() { return wr_rapide == 0; }   // -1: results of a search made in the web page
static int wr_nb() { return wr_vue_fav() ? wr::nb_favoris() : wr::nb_resultats(); }
static const wr::Station &wr_st(int i) { return wr_vue_fav() ? wr::favori(i) : wr::resultat(i); }
static void wr_choisir_rapide(int k)
{
    wr_rapide = k;
    liste_dec = 0; liste_v = 0;
    static const char *const PAYS[wr::NB_RAPIDES] = { "", "FR", "", "", "", "" };
    static const char *const GENRE[wr::NB_RAPIDES] = { "", "", "news", "pop", "jazz", "classical" };
    if (k > 0) wr::chercher("", PAYS[k], GENRE[k]);
}
static void wr_jouer(const wr::Station &s)
{
    rp_ecoutait = false;
    if (kw::etat() != kw::ARRET) kw::deconnecter();
    if (fm::actif()) fm::deconnecter();
    aud::reserve_visee(1500);                        // a web radio is in no hurry: large buffer, no dropout
    wr::jouer(s);
}
static void wr_arreter()
{
    wr::arreter();
    aud::reserve_visee(cfg::R.tampon_ms);
}
// another source starts (KiwiSDR, OpenWebRX, FM): the web radio stops
static void wr_tic()
{
    if (wr::actif() && (kw::etat() != kw::ARRET || fm::actif())) wr_arreter();
}

static void ecran_webradio()
{
    rect(0, 0, W, 240, FOND);
    entete("");
    onglets_fm_web(true);
    // the station playing
    const int YC = 30, HC = 58;
    rect_arrondi(4, YC, W - 8, HC, 8, PAN);
    if (wr::actif()) {
        const wr::Station &s = wr::en_cours();
        wr::Etat e = wr::etat();
        uint16_t c = e == wr::LECTURE ? VERT : (e == wr::ERREUR ? ROUGE : AMBRE);
        disque(14, YC + 12, 4, c);
        texte(24, YC + 3, tronquer(s.nom, POLICE_16, 280), POLICE_16, TXT);
        const char *t = wr::titre();
        if (e != wr::LECTURE && wr::message()[0]) texte(24, YC + 24, tronquer(wr::message(), POLICE_13, 300), POLICE_13, c);
        else if (t[0]) texte_defile(DEF_FM_RT, 24, YC + 24, 300, t, POLICE_13, CYAN, PAN);
        char l[80];
        snprintf(l, sizeof l, "%s%s%s · réserve %.1f s", wr::format()[0] ? wr::format() : s.codec, s.pays[0] ? " · " : "", s.pays, aud::reserve_ms() / 1000.0f);
        texte(24, YC + 42, tronquer(l, POLICE_11, 300), POLICE_11, TXT2);
        bool fav = wr::est_favori(s.url);
        bouton(W - 70, YC + 4, 30, 26, "", B_WR_FAV, 0, POLICE_13);
        etoile(W - 55, YC + 17, 8, fav ? JAUNE : TXT2, fav);
        bouton(W - 36, YC + 4, 30, 26, "", B_WR_STOP, 2, POLICE_13);
        rect(W - 26, YC + 12, 10, 10, TXT);                // square: stop
        // volume
        float v = cfg::R.volume / 100.0f;
        rect_arrondi(W - 70, YC + 41, 62, 6, 3, LIGNE);
        rect_arrondi(W - 70, YC + 41, (int)(62 * v) + 3, 6, 3, CYAN);
        zone(W - 76, YC + 32, 74, 24, B_WR_VOL, Z_GLISSE | Z_APPUI);
        reg_curseur(B_WR_VOL, W - 70, 62, v, 50);
    } else {
        texte(CX, YC + 10, "Aucune webradio", POLICE_16, TXT, 255, CENTRE);
        texte(CX, YC + 32, "Choisis une station · recherche par nom : page web", POLICE_11, TXT2, 255, CENTRE);
    }
    // quick choices
    const int YR = YC + HC + 4;
    int w = (W - 8 - 5 * 3) / wr::NB_RAPIDES;
    for (int k = 0; k < wr::NB_RAPIDES; k++)
        bouton(4 + k * (w + 3), YR, w, 20, wr::RAPIDES_NOM[k], B_WR_RAPIDE + k, wr_rapide == k ? 3 : 0, POLICE_11);
    // list
    const int Y0 = YR + 24, HL = 27;
    int n = wr_nb();
    decoupe(0, Y0, W, 240);
    int max_dec = n * HL - (240 - Y0) + 4;
    if (max_dec < 0) max_dec = 0;
    if (!tc_appui || tc_z.id < B_LISTE || tc_z.id >= B_LISTE + 40) {
        liste_dec += liste_v;
        liste_v *= 0.9f;
        if (fabsf(liste_v) < 0.2f) liste_v = 0;
    }
    if (liste_dec < 0) { liste_dec = 0; liste_v = 0; }
    if (liste_dec > max_dec) { liste_dec = (float)max_dec; liste_v = 0; }
    int premier = (int)(liste_dec / HL);
    premier_liste = premier;
    for (int k = premier; k < n && k < premier + 8; k++) {
        const wr::Station &s = wr_st(k);
        int y = Y0 + k * HL - (int)liste_dec;
        bool ap = tc_appui && !tc_glisse && tc_z.id == B_LISTE + (k - premier);
        rect_arrondi(4, y, W - 8, HL - 3, 6, ap ? melange(PAN, TXT, 40) : PAN);
        bool joue = wr::actif() && !strcmp(s.url, wr::en_cours().url);
        if (joue) contour_arrondi(4, y, W - 8, HL - 3, 6, 1.2f, BLEU);
        texte(12, y + 4, tronquer(s.nom, POLICE_13, 252), POLICE_13, TXT);
        char d[32];
        if (s.kbps) snprintf(d, sizeof d, "%s %u k%s%s", s.codec, s.kbps, s.pays[0] ? " · " : "", s.pays);
        else snprintf(d, sizeof d, "%s%s%s", s.codec, s.pays[0] ? " · " : "", s.pays);
        texte(W - 42, y + 6, tronquer(d, POLICE_11, 94), POLICE_11, TXT2, 255, DROITE);
        zone(4, y, W - 40, HL - 3, B_LISTE + (k - premier), Z_GLISSE);
        bool fav = wr::est_favori(s.url);
        etoile(W - 21, y + 12, 7, fav ? JAUNE : TXT2, fav);
        zone(W - 36, y, 32, HL - 3, B_WR_ETOILE + (k - premier));
    }
    sans_decoupe();
    if (n == 0) {
        const char *m = wr_vue_fav() ? "Pas encore de favori : touche l'étoile d'une station"
                       : (wr::recherche_en_cours() ? "Recherche dans l'annuaire…" : (plat_wifi_etat() != WIFI_OK ? "Pas de WiFi" : "Aucune station trouvée"));
        texte(CX, Y0 + 30, m, POLICE_13, TXT2, 255, CENTRE);
        if (!wr_vue_fav()) texte(CX, Y0 + 52, "Annuaire libre radio-browser.info", POLICE_11, TXT2, 255, CENTRE);
    }
}

// ============================ BEST RECEIVER ==============================
// For the current frequency (shortwave): the board tries the receiver listened to and a few free KiwiSDRs
// at different places, measures on each how far the signal rises above the noise (waterfall, where
// the filter is), then stays on the best one.
// Also in VHF/UHF, between OpenWebRX receivers that cover the frequency (each is set to the right band)
struct MrCand { char nom[48]; char hote[64]; char mdp[24]; char chemin[48]; uint16_t port; uint16_t km; float snr; uint8_t etat, proto, tls, bande;
               float mes[5]; uint8_t nmes, trous; uint32_t coup0, t_mes; };   // 5 measurements (median) + sound gaps   // state: 0 to do, 1 in progress, 2 measured, 3 failed, 4 does not cover
static const int MR_MAX = 5;
struct MrEtat {
    int phase;                  // 0 stopped, 1 connecting, 2 settling, 3 measuring, 4 back to the best
    MrCand c[MR_MAX];
    int n, i, meilleur;
    uint32_t t;
    char depart[64];            // receiver listened to at the start
    bool vhf;                   // comparison of OpenWebRX receivers
    double f;                   // frequency and mode to compare
    int mode;
};
static PS_OBJ(MrEtat, mr);                      // PSRAM

static bool mr_sur(const MrCand &c) { return kw::etat() == kw::ACTIF && cfg::R.proto == c.proto && !strcmp(cfg::R.hote, c.hote); }
static void mr_relier(const MrCand &c)
{
    rp_interne = true;
    connecter(c.hote, c.port, c.mdp, c.nom, c.proto, c.tls != 0, c.chemin[0] ? c.chemin : "/");
    rp_interne = false;
}
// OpenWebRX: is the frequency ready to measure? (sets the right band and the frequency if needed)
// 1 ready, 0 wait, -1 this receiver does not cover it
static int mr_vhf_prete(MrCand &c, uint32_t age)
{
    if (kw::bande_max_khz() > 0 && mr.f >= kw::bande_min_khz() && mr.f <= kw::bande_max_khz()) {
        if (fabs(cfg::R.freq_khz - mr.f) > 0.01 || cfg::R.mode != mr.mode) {
            cfg::R.mode = (uint8_t)mr.mode;
            cfg::R.pas = (uint8_t)cfg::pas_par_defaut(mr.mode, mr.f);
            accorder(mr.f);
            mr.t = t_ms;                                    // the sound and the waterfall settle again
            return 0;
        }
        return 1;
    }
    if (!c.bande) { int p = trouver_profil(mr.f); if (p >= 0) { c.bande = 1; mr.t = t_ms; kw::choisir_profil(profs[p].id); return 0; } }
    if (c.bande && age < 12000) return 0;                   // the band changes
    return age > 8000 ? -1 : 0;                             // its bands are arriving (status.json)
}

static void mr_fin(const char *msg)
{
    mr.phase = 0;
    if (msg) message(msg);
}

static void mr_connecter(int i)
{
    mr.i = i;
    mr.c[i].etat = 1;
    mr.c[i].bande = 0;
    mr.t = t_ms;
    if (mr_sur(mr.c[i])) { mr.phase = 2; return; }
    mr_relier(mr.c[i]);
    mr.phase = 1;
}

static void mr_lancer_vhf()
{
    if (owl::nb() == 0) { message("Liste VHF/UHF vide : ouvre Récepteurs"); return; }
    if (sc_sens) scan_arreter();
    memset(&mr, 0, sizeof mr);
    mr.vhf = true;
    mr.f = cfg::R.freq_khz;
    mr.mode = cfg::R.mode;
    uint8_t bit = mr.f < 300000 ? 1 : 2;
    if (kw::etat() == kw::ACTIF && cfg::R.proto == cfg::OWRX) {           // 1st: the one listened to
        MrCand &c = mr.c[mr.n++];
        snprintf(c.nom, sizeof c.nom, "%s", kw::nom());
        snprintf(c.hote, sizeof c.hote, "%s", cfg::R.hote);
        snprintf(c.chemin, sizeof c.chemin, "%s", cfg::R.chemin);
        c.port = cfg::R.port; c.proto = cfg::OWRX; c.tls = cfg::R.chiffre;
        snprintf(mr.depart, sizeof mr.depart, "%s", cfg::R.hote);
    }
    // then the closest to my position that announce this band (in VHF, the range is short)
    static const owl::RecepteurVHF **v = (const owl::RecepteurVHF **)plat_malloc_ps(sizeof(void *) * owl::MAX_VHF);
    int n = v ? owl::chercher("", v, owl::MAX_VHF) : 0;      // sorted by distance
    for (int i = 0; i < n && mr.n < MR_MAX; i++) {
        if (!(v[i]->bandes & bit) || v[i]->km >= 65000) continue;
        MrCand c;
        memset(&c, 0, sizeof c);
        char u[128];
        if (!strstr(v[i]->url, "://")) snprintf(u, sizeof u, "http://%s", v[i]->url); else snprintf(u, sizeof u, "%s", v[i]->url);
        bool tls = false;
        if (!fml::analyser_url(u, c.hote, sizeof c.hote, &c.port, &tls, c.chemin, sizeof c.chemin)) continue;
        bool pris = false;
        for (int k = 0; k < mr.n && !pris; k++) pris = !strcmp(mr.c[k].hote, c.hote) && mr.c[k].port == c.port;
        if (pris) continue;
        snprintf(c.nom, sizeof c.nom, "%s", v[i]->nom);
        c.km = v[i]->km; c.proto = cfg::OWRX; c.tls = tls;
        mr.c[mr.n++] = c;
    }
    if (mr.n < 2) { mr.phase = 0; message("Pas d'autre récepteur VHF/UHF à comparer"); return; }
    mr.meilleur = -1;
    qr.actif = false;
    mr_connecter(0);
}

static float mr_ref_la = 999, mr_ref_lo = 0;      // transmitter position imposed (reliable AM stations)
static bool mr_hf = false;                          // compare KiwiSDRs even when listening to an OpenWebRX
static void mr_lancer()
{
    bool hf = mr_hf;
    float rla = mr_ref_la, rlo = mr_ref_lo;
    mr_hf = false; mr_ref_la = 999;
    if (mr.phase) { mr_fin("Recherche arrêtée"); return; }
    if (kw::cascade_forcee()) { message("Mesure des bandes en cours"); return; }
    if (!hf && (cfg::R.freq_khz > 30000 || (kw::etat() == kw::ACTIF && cfg::R.proto == cfg::OWRX))) { mr_lancer_vhf(); return; }
    if (srv::nb_publics() + srv::nb_perso() == 0) { message("Liste des KiwiSDR vide : ouvre Récepteurs"); return; }
    if (kw::cascade_forcee()) { message("Mesure des bandes en cours"); return; }
    if (sc_sens) scan_arreter();
    memset(&mr, 0, sizeof mr);
    mr.f = cfg::R.freq_khz;
    mr.mode = cfg::R.mode;
    // reference point: the transmitter if it is in the directory, otherwise the receiver listened to, otherwise the board
    float la = cfg::R.lat, lo = cfg::R.lon;
    if (q_rx) { la = q_ctx.lat; lo = q_ctx.lon; }
    for (int i = 0; i < sta::nb(); i++) {
        const sta::Station *st = sta::station(i);
        if (st && fabs(st->khz - cfg::R.freq_khz) < 0.6 && st->lat != 999) { la = st->lat; lo = st->lon; break; }
    }
    if (rla != 999) { la = rla; lo = rlo; }
    // 1st candidate: the receiver listened to
    if (kw::etat() == kw::ACTIF && cfg::R.proto == cfg::KIWI) {
        MrCand &c = mr.c[mr.n++];
        snprintf(c.nom, sizeof c.nom, "%s", kw::nom());
        snprintf(c.hote, sizeof c.hote, "%s", cfg::R.hote);
        snprintf(c.mdp, sizeof c.mdp, "%s", cfg::R.mdp);
        c.port = cfg::R.port;
        c.proto = cfg::KIWI;
        c.km = q_rx ? srv::distance_km(la, lo, q_ctx.lat, q_ctx.lon) : 0;
        snprintf(mr.depart, sizeof mr.depart, "%s", cfg::R.hote);
    }
    // then free receivers, from nearest to farthest, at least 250 km from each other
    static const srv::Serveur **v = (const srv::Serveur **)plat_malloc_ps(sizeof(void *) * (srv::MAX_PUBLICS + srv::MAX_PERSO));
    float pla[MR_MAX], plo[MR_MAX];
    int np = 0;
    if (mr.n && q_rx) { pla[np] = q_ctx.lat; plo[np] = q_ctx.lon; np++; }
    while (v && mr.n < MR_MAX - 1 + (mr.depart[0] ? 1 : 0) && mr.n < MR_MAX) {
        const srv::Serveur *choix = nullptr;
        uint16_t km_choix = 65535;
        for (int reg = 0; reg < srv::NB_REGIONS; reg++) {
            if (reg == srv::PROCHES) continue;
            int n = srv::filtrer(reg, v, srv::MAX_PUBLICS + srv::MAX_PERSO);
            for (int i = 0; i < n; i++) {
                if (!v[i]->perso && v[i]->umax && v[i]->users >= v[i]->umax) continue;
                if (v[i]->lat == 0 && v[i]->lon == 0) continue;
                bool pris = false;
                for (int k = 0; k < mr.n && !pris; k++) pris = !strcmp(mr.c[k].hote, v[i]->hote);
                for (int k = 0; k < np && !pris; k++) pris = srv::distance_km(pla[k], plo[k], v[i]->lat, v[i]->lon) < 250;
                if (pris) continue;
                uint16_t km = srv::distance_km(la, lo, v[i]->lat, v[i]->lon);
                if (km < km_choix) { km_choix = km; choix = v[i]; }
            }
        }
        if (!choix) break;
        MrCand &c = mr.c[mr.n++];
        snprintf(c.nom, sizeof c.nom, "%s", choix->nom);
        snprintf(c.hote, sizeof c.hote, "%s", choix->hote);
        snprintf(c.mdp, sizeof c.mdp, "%s", choix->mdp);
        c.port = choix->port;
        c.proto = cfg::KIWI;
        c.km = km_choix;
        if (np < MR_MAX) { pla[np] = choix->lat; plo[np] = choix->lon; np++; }
    }
    if (mr.n < 2) { mr.phase = 0; message("Pas d'autre récepteur libre à comparer"); return; }
    mr.meilleur = -1;
    qr.actif = false;
    mr_connecter(0);
}

static void mr_suivant()
{
    for (int i = mr.i + 1; i < mr.n; i++) if (mr.c[i].etat == 0) { mr_connecter(i); return; }
    // everything is measured: the best
    int b = -1;
    for (int i = 0; i < mr.n; i++) if (mr.c[i].etat == 2 && (b < 0 || mr.c[i].snr > mr.c[b].snr)) b = i;
    mr.meilleur = b;
    if (b < 0) {                                        // nobody answered: back to the starting receiver
        if (mr.depart[0] && !mr_sur(mr.c[0])) mr_relier(mr.c[0]);
        mr_fin(mr.vhf ? "Aucun récepteur ne capte cette fréquence" : "Aucun récepteur n'a pu être mesuré");
        return;
    }
    if (!mr_sur(mr.c[b])) mr_relier(mr.c[b]);
    mr.c[b].bande = 0;
    mr.phase = 4;
    mr.t = t_ms;
}

// at each frame
static void mr_tic()
{
    if (!mr.phase) return;
    rp_ecoutait = false;                                // no automatic resume during the tries
    kw::Etat e = kw::etat();
    uint32_t age = t_ms - mr.t;
    MrCand &c = mr.c[mr.i];
    bool connecte = mr_sur(c);
    switch (mr.phase) {
    case 1:
        if (connecte) { mr.phase = 2; mr.t = t_ms; break; }
        if (e == kw::PERDU || e == kw::OCCUPE || e == kw::REFUS || e == kw::PANNE || e == kw::ARRET || age > 15000) { c.etat = 3; mr_suivant(); }
        break;
    case 2:                                             // the sound and the waterfall settle in
        if (!connecte) { c.etat = 3; mr_suivant(); break; }
        if (mr.vhf) {
            int p = mr_vhf_prete(c, age);
            if (p < 0) { c.etat = 4; mr_suivant(); break; }
            if (p == 0) break;
            age = t_ms - mr.t;
        }
        if (age < 1800) break;
        if (kw::sans_cascade()) { c.etat = 3; mr_suivant(); break; }
        c.snr = 0;
        c.nmes = 0;
        c.trous = 0;
        c.coup0 = aud::coupures();
        c.t_mes = 0;
        mr.phase = 3;
        mr.t = t_ms;
        break;
    case 3: {
        if (!connecte) { c.etat = 3; mr_suivant(); break; }
        float kpp = khz_par_px();
        int bas, haut;
        cfg::bande_passante_ecran(cfg::R.mode, cfg::R.bp[cfg::R.mode], &bas, &haut);
        double f0 = kw::cascade_centre_khz() - kw::cascade_largeur_khz() / 2;
        double a = cfg::R.freq_khz + bas / 1000.0, b = cfg::R.freq_khz + haut / 1000.0;
        if (b - a < 3 * kpp) { double m = (a + b) / 2; a = m - 1.5 * kpp; b = m + 1.5 * kpp; }
        // 5 measurements 0.7 s apart, the median is kept (a flash of fading no longer decides);
        // each sound gap during the measurement removes 3 dB (network too slow = choppy listening)
        if (c.nmes < 5 && (c.nmes == 0 ? age >= 200 : t_ms - c.t_mes >= 700)) {
            float au = 0;
            if (kpp > 0) quoi::compter(wf::spectre(), wf::L, f0, kpp, a, b, 1, 0, nullptr, &au);
            c.mes[c.nmes++] = au;
            c.t_mes = t_ms;
            float t[5];
            for (int k = 0; k < c.nmes; k++) t[k] = c.mes[k];
            for (int k = 1; k < c.nmes; k++) { float v = t[k]; int j = k - 1; while (j >= 0 && t[j] > v) { t[j + 1] = t[j]; j--; } t[j + 1] = v; }
            c.snr = t[c.nmes / 2];
        }
        {
            uint32_t tr = aud::coupures() - c.coup0;
            c.trous = (uint8_t)(tr > 20 ? 20 : tr);
        }
        if (c.nmes < 5 && age < 6000) break;
        c.snr -= 3.0f * c.trous;
        if (c.snr < 0) c.snr = 0;
        c.etat = 2;
        mr_suivant();
        break;
    }
    case 4:
        if (mr_sur(mr.c[mr.meilleur])) {
            if (mr.vhf && mr_vhf_prete(mr.c[mr.meilleur], age) == 0 && age < 20000) break;
            if (!mr.vhf && fabs(cfg::R.freq_khz - mr.f) > 0.01) accorder(mr.f);
            char m[96];
            snprintf(m, sizeof m, "Meilleur : %.40s (+%.0f dB)", mr.c[mr.meilleur].nom, mr.c[mr.meilleur].snr);
            mr_fin(m);
        } else if (e == kw::PERDU || e == kw::OCCUPE || e == kw::REFUS || e == kw::PANNE || age > 15000) mr_fin("Le meilleur récepteur ne répond plus");
        break;
    }
}

// panel on the Radio screen during the search
static void mr_dessin()
{
    if (!mr.phase || ecran != E_RADIO) return;
    const int x0 = 6, y0 = Y_SPEC + 2, l = W - 12, h = 26 + mr.n * 17 + 4;
    rect_arrondi(x0, y0, l, h, 8, PAN, 248);
    contour_arrondi(x0, y0, l, h, 8, 1, CYAN, 220);
    zone(x0, y0, l, h, B_MEILLEUR);
    char t[64], f[24];
    fmt_freq_u(f, sizeof f, cfg::R.freq_khz);
    snprintf(t, sizeof t, "Meilleur pour %s", f);
    texte(14, y0 + 5, t, POLICE_13, CYAN);
    texte(x0 + l - 8, y0 + 7, "toucher : arrêter", POLICE_11, TXT2, 255, DROITE);
    for (int i = 0; i < mr.n; i++) {
        const MrCand &c = mr.c[i];
        int y = y0 + 26 + i * 17;
        bool cours = c.etat == 1;
        char km[16];
        if (c.km >= 1000) snprintf(km, sizeof km, "%u %03u km", c.km / 1000, c.km % 1000); else snprintf(km, sizeof km, "%u km", c.km);
        texte(14, y, tronquer(c.nom, POLICE_11, 200), POLICE_11, cours ? AMBRE : (c.etat == 3 ? TXT2 : TXT));
        char col[24];                                   // progress of the 5 measurements, sound gaps
        if (cours && mr.phase == 3) snprintf(col, sizeof col, "mesure %u/5", c.nmes);
        else if (c.etat == 2 && c.trous) snprintf(col, sizeof col, "%u trou%s du son", c.trous, c.trous > 1 ? "s" : "");
        else snprintf(col, sizeof col, "%s", i == 0 && mr.depart[0] ? "actuel" : km);
        texte(W - 98, y, col, POLICE_11, c.etat == 2 && c.trous ? AMBRE : TXT2, 255, DROITE);
        if (c.etat == 2 || (cours && mr.phase == 3)) {
            int niv = (int)(c.snr / 6);
            if (niv > 8) niv = 8;
            for (int k = 0; k < 8; k++) rect(W - 90 + k * 5, y + 3, 4, 8, k < niv ? (c.snr >= 20 ? VERT : AMBRE) : LIGNE);
            snprintf(t, sizeof t, "+%.0f dB", c.snr);
            texte(x0 + l - 8, y, t, POLICE_11, c.etat == 2 ? TXT : AMBRE, 255, DROITE);
        } else texte(x0 + l - 8, y, cours ? (c.bande ? "bande…" : ((t_ms / 400) % 2 ? "connexion…" : "connexion")) : (c.etat == 3 ? "pas de réponse" : (c.etat == 4 ? "ne capte pas" : "à faire")), POLICE_11, cours ? AMBRE : TXT2, 255, DROITE);
    }
}

// ============================ BEST FM SERVER ==============================
// For the station listened to: the board tries a few nearby FM-DX servers that are free (nobody else
// listening: we never change the frequency of a tuner someone else is using), measures the signal (dBf) and the
// RDS PI code, and stays on the best one. A server that receives another transmitter (different PI) is
// ranked after those that receive the same one.
struct FbCand { char nom[48]; char url[100]; uint16_t km; float sig; int nsig; char pi[6]; uint8_t etat; };   // 0 to do, 1 in progress, 2 measured, 3 no reply, 4 busy, 5 out of band
static const int FB_MAX = 5;
struct MfmEtat { int phase; FbCand c[FB_MAX]; int n, i, meilleur; uint32_t t; float mhz; char pi[6]; uint32_t maj0; };
static PS_OBJ(MfmEtat, mfm);                    // PSRAM   // phase 0 stopped, 1 connecting, 2 tuning, 3 measuring, 4 back

static int mfm_phase() { return mfm.phase; }
static void fb_fin(const char *m) { mfm.phase = 0; if (m) message(m); }
static bool fb_plage(const char *p, float mhz)              // "87.5 - 108 MHz"; empty = we try
{
    if (!p || !p[0]) return true;
    float a = 0, b = 0;
    if (sscanf(p, "%f - %f", &a, &b) == 2 && a > 0 && b > a) return mhz >= a - 0.05f && mhz <= b + 0.05f;
    return true;
}
static void fb_connecter(int i)
{
    mfm.i = i;
    mfm.c[i].etat = 1;
    mfm.t = t_ms;
    fm::Info in; fm::info(&in);
    if (in.etat == fm::ACTIF && !strcmp(in.url, mfm.c[i].url)) { mfm.phase = 2; return; }
    fm::connecter(mfm.c[i].url, mfm.c[i].nom);
    mfm.phase = 1;
}
static void fb_suivant()
{
    for (int i = mfm.i + 1; i < mfm.n; i++) if (mfm.c[i].etat == 0) { fb_connecter(i); return; }
    // the best: first the same transmitter (PI), then the signal
    int b = -1;
    for (int i = 0; i < mfm.n; i++) {
        if (mfm.c[i].etat != 2) continue;
        float s = mfm.c[i].sig - (mfm.pi[0] && mfm.c[i].pi[0] && strcmp(mfm.pi, mfm.c[i].pi) ? 200 : 0);
        float sb = b < 0 ? -1e9f : mfm.c[b].sig - (mfm.pi[0] && mfm.c[b].pi[0] && strcmp(mfm.pi, mfm.c[b].pi) ? 200 : 0);
        if (s > sb) b = i;
    }
    mfm.meilleur = b;
    if (b < 0) { fm::connecter(mfm.c[0].url, mfm.c[0].nom); mfm.phase = 4; mfm.meilleur = 0; mfm.t = t_ms; return; }
    fm::Info in; fm::info(&in);
    if (strcmp(in.url, mfm.c[b].url)) fm::connecter(mfm.c[b].url, mfm.c[b].nom);
    mfm.phase = 4;
    mfm.t = t_ms;
}
static void fb_lancer()
{
    if (mfm.phase) { fb_fin("Recherche arrêtée"); return; }
    fm::Info in; fm::info(&in);
    if (!fm::actif() || in.etat != fm::ACTIF || in.mhz < 60) { message("Meilleur serveur : écoute d'abord une station FM"); return; }
    if (fml::nb() == 0) { message("Liste FM vide : ouvre Serveurs"); return; }
    fs_arreter();
    memset(&mfm, 0, sizeof mfm);
    mfm.mhz = in.mhz;
    snprintf(mfm.pi, sizeof mfm.pi, "%s", in.pi);
    FbCand &c0 = mfm.c[mfm.n++];
    snprintf(c0.nom, sizeof c0.nom, "%s", in.serveur);
    snprintf(c0.url, sizeof c0.url, "%s", in.url);
    static const fml::ServeurFM **v = (const fml::ServeurFM **)plat_malloc_ps(sizeof(void *) * fml::MAX_FM);
    int n = v ? fml::chercher("", v, fml::MAX_FM) : 0;      // available ones by distance
    for (int i = 0; i < n && mfm.n < FB_MAX; i++) {
        if (v[i]->etat != 1 || v[i]->km >= 65000 || !strcmp(v[i]->url, in.url) || !fb_plage(v[i]->plage, mfm.mhz)) continue;
        FbCand &c = mfm.c[mfm.n++];
        memset(&c, 0, sizeof c);
        snprintf(c.nom, sizeof c.nom, "%s", v[i]->nom);
        snprintf(c.url, sizeof c.url, "%s", v[i]->url);
        c.km = v[i]->km;
    }
    if (mfm.n < 2) { mfm.phase = 0; message("Pas d'autre serveur FM libre à comparer"); return; }
    mfm.meilleur = -1;
    fb_connecter(0);
}
static void fb_tic()
{
    if (!mfm.phase) return;
    fm::Info in; fm::info(&in);
    uint32_t age = t_ms - mfm.t;
    FbCand &c = mfm.c[mfm.i];
    bool sur = in.etat == fm::ACTIF && !strcmp(in.url, mfm.phase == 4 ? mfm.c[mfm.meilleur].url : c.url);
    if (!fm::actif()) { fb_fin(nullptr); return; }          // the user stopped the FM
    switch (mfm.phase) {
    case 1:
        if (sur) { mfm.phase = 2; mfm.t = t_ms; break; }
        if (in.etat == fm::PERDU || age > 15000) { c.etat = 3; fb_suivant(); }
        break;
    case 2:                                             // who is listening? then the frequency
        if (!sur) { c.etat = 3; fb_suivant(); break; }
        if (age < 1500 || in.mhz_serveur <= 0) { if (age > 8000) { c.etat = 3; fb_suivant(); } break; }
        if (fabsf(in.mhz - mfm.mhz) > 0.04f) {
            if (in.auditeurs > 1) { c.etat = 4; fb_suivant(); break; }   // someone else is listening: their tuner is not touched
            fm::accorder(mfm.mhz);
            mfm.t = t_ms;
            mfm.phase = 3;
            mfm.maj0 = in.maj;
            c.sig = 0; c.nsig = 0;
            break;
        }
        mfm.phase = 3; mfm.t = t_ms; mfm.maj0 = in.maj; c.sig = 0; c.nsig = 0;
        break;
    case 3:                                             // 3 s of measurement once the frequency is taken
        if (!sur) { c.etat = 3; fb_suivant(); break; }
        if (fabsf(in.mhz - mfm.mhz) > 0.04f) { if (age > 5000) { c.etat = 5; fb_suivant(); } break; }
        if (in.maj != mfm.maj0) { mfm.maj0 = in.maj; if (age > 1200) { c.sig += in.sig; c.nsig++; } }
        if (in.pi[0]) snprintf(c.pi, sizeof c.pi, "%s", in.pi);
        if (age < 4500) break;
        if (c.nsig) { c.sig /= c.nsig; c.etat = 2; } else c.etat = 3;
        fb_suivant();
        break;
    case 4:
        if (sur) {
            if (fabsf(in.mhz - mfm.mhz) > 0.04f && in.mhz_serveur > 0 && in.auditeurs <= 1) fm::accorder(mfm.mhz);
            char m[96];
            if (mfm.c[mfm.meilleur].etat == 2) snprintf(m, sizeof m, "Meilleur : %.40s (%.0f dBf)", mfm.c[mfm.meilleur].nom, mfm.c[mfm.meilleur].sig);
            else snprintf(m, sizeof m, "Aucun autre serveur n'a pu être mesuré");
            fb_fin(m);
        } else if (in.etat == fm::PERDU || age > 15000) fb_fin("Le meilleur serveur ne répond plus");
        break;
    }
}
static void fb_dessin()
{
    if (!mfm.phase || ecran != E_FM) return;
    const int x0 = 6, y0 = 76, l = W - 12, h = 26 + mfm.n * 15 + 4;
    rect_arrondi(x0, y0, l, h, 8, PAN, 248);
    contour_arrondi(x0, y0, l, h, 8, 1, CYAN, 220);
    zone(x0, y0, l, h, B_FM_MEILLEUR);
    char t[64];
    snprintf(t, sizeof t, "Meilleur serveur pour %.1f MHz%s%s", mfm.mhz, mfm.pi[0] ? " · PI " : "", mfm.pi);
    texte(14, y0 + 5, t, POLICE_13, CYAN);
    for (int i = 0; i < mfm.n; i++) {
        const FbCand &c = mfm.c[i];
        int y = y0 + 25 + i * 15;
        bool cours = c.etat == 1;
        char km[16];
        if (i == 0) snprintf(km, sizeof km, "actuel"); else snprintf(km, sizeof km, "%u km", c.km);
        texte(14, y, tronquer(c.nom, POLICE_11, 200), POLICE_11, cours ? AMBRE : (c.etat >= 3 ? TXT2 : TXT));
        texte(W - 98, y, km, POLICE_11, TXT2, 255, DROITE);
        if (c.etat == 2) {
            bool autre = mfm.pi[0] && c.pi[0] && strcmp(mfm.pi, c.pi);
            snprintf(t, sizeof t, "%.0f dBf%s", c.sig, autre ? " (autre PI)" : "");
            texte(x0 + l - 8, y, t, POLICE_11, autre ? AMBRE : TXT, 255, DROITE);
        } else {
            static const char *E[6] = { "à faire", "", "", "pas de réponse", "occupé", "hors bande" };
            texte(x0 + l - 8, y, cours ? (mfm.phase == 3 ? "mesure…" : "connexion…") : E[c.etat], POLICE_11, cours ? AMBRE : TXT2, 255, DROITE);
        }
    }
}

// sets the radio to a suggestion
static void q_ecouter(int i)
{
    if (i < 0 || i >= nq || !ql) return;
    if (qm_phase) q_mesure_fin(nullptr);
    QLigne &l = ql[i];
    const quoi::Sugg &s = l.s;
    if (s.genre == quoi::RADIO_FM && !l.dispo) {        // no FM band here: FM radio over the Internet
        message("Radio FM : par les serveurs FM-DX");
        aller(E_FM);
        return;
    }
    if (kw::etat() != kw::ACTIF || !l.dispo) { q_rediriger(s, s.f); return; }   // the nearest suitable receiver
    qr.actif = false;
    double f = s.f;
    if (l.mesure && l.sig > 0 && l.f_fort > 0) {        // measured: on the strongest signal
        uint8_t m0 = cfg::R.mode;
        cfg::R.mode = s.mode;
        f = s.a < s.b ? scan_caler(l.f_fort) : s.f;
        cfg::R.mode = m0;
        if (f < s.a || f > s.b) f = s.f;
    }
    if (cfg::R.proto == cfg::OWRX) { regler_canal(f, s.mode); return; }
    if (s.a < s.b && f == s.f) {                         // a band, without measurement: where it was left
        uint8_t md = s.mode;
        double fm_ = mem_rappel(s.f, s.a, s.b, &md);
        if (fm_ != s.f) { quoi::Sugg s2 = s; s2.mode = md; q_regler_kiwi(s2, fm_); aller(E_RADIO); return; }
    }
    q_regler_kiwi(s, f);
    aller(E_RADIO);
}

static uint16_t q_couleur(int genre)
{
    switch (genre) {
    case quoi::RADIOAM: case quoi::TALKIE: return VERT;
    case quoi::RADIODIF: case quoi::RADIO_FM: return AMBRE;
    default: return CYAN;
    }
}

// right-hand text of a line (estimated state or measurement result)
static void q_etat(const QLigne &l, char *s, size_t n)
{
    if (!l.dispo && kw::etat() == kw::ACTIF) { snprintf(s, n, "%s", l.s.genre == quoi::RADIO_FM ? "par Internet" : "autre récepteur"); return; }
    if (!l.mesure) { snprintf(s, n, "%s", l.s.etat); return; }
    if (l.s.a == l.s.b) snprintf(s, n, "%s", l.sig > 0 ? "signal reçu" : "rien reçu");
    else if (l.sig <= 0) snprintf(s, n, "vide");
    else snprintf(s, n, "%d signa%s", l.sig, l.sig > 1 ? "ux" : "l");
}

static void q_ligne_contexte(char *s, size_t n, bool mes)
{
    const char *m = quoi::moment(q_ctx);
    char ou[64];
    if (kw::etat() != kw::ARRET && cfg::R.hote[0]) snprintf(ou, sizeof ou, "%s", kw::nom());
    else snprintf(ou, sizeof ou, "ma position (pas de récepteur)");
    if (mes && !qm_phase) {
        unsigned mn = (unsigned)((t_ms - q_mes_t) / 60000);
        if (mn == 0) snprintf(s, n, "Mesuré à l'instant · %s", ou);
        else snprintf(s, n, "Mesuré il y a %u min · %s", mn, ou);
    } else if (!m[0]) snprintf(s, n, "Heure inconnue · %s", ou);
    else snprintf(s, n, "%s · %s", m, ou);
    float flux, kp;
    if (quoi::solaire(&flux, &kp) && q_cat != quoi::VHF && q_cat != quoi::UHF) {       // today's propagation, at the top
        char p[48], t[120];
        if (flux >= 0 && kp >= 0) snprintf(p, sizeof p, "Flux %.0f · Kp %.0f", flux, kp);
        else if (flux >= 0) snprintf(p, sizeof p, "Flux %.0f", flux);
        else snprintf(p, sizeof p, "Kp %.0f", kp);
        snprintf(t, sizeof t, "%s · %s", p, s);
        snprintf(s, n, "%s", t);
    }
}

static void ecran_quoi()
{
    rect(0, 0, W, 240, FOND);
    if (!qm_phase && (t_ms - t_q > 3000 || v_q_vhf != vhf::version() || v_q_pl != kw::version_plages())) q_maj();
    entete("Quoi écouter");
    {   // frequency entry on the keypad
        bool ap = tc_appui && tc_z.id == B_FREQ;
        rect_arrondi(W - 94, 3, 88, 20, 5, ap ? melange(BTN, TXT, 60) : BTN);
        contour_arrondi(W - 94, 3, 88, 20, 5, 1, ap ? CYAN : LIGNE);
        for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) rect_arrondi(W - 87 + a * 5, 7 + b * 5, 3, 3, 1, CYAN);
        texte(W - 40, 6, "Fréquence", POLICE_11, TXT, 255, CENTRE);
        zone(W - 98, 0, 98, 26, B_FREQ);
    }
    static const char *N[4] = { "Ondes courtes", "VHF", "UHF", "Tout" };
    int x = 4;
    for (int i = 0; i < 4; i++) {
        int l = largeur_texte(N[i], POLICE_11) + 14;
        bool on = i == q_cat;
        rect_arrondi(x, 31, l, 18, 9, on ? BLEU : PAN);
        if (!on) contour_arrondi(x, 31, l, 18, 9, 1, LIGNE);
        texte(x + l / 2, 33, N[i], POLICE_11, on ? SOMBRE : TXT, 255, CENTRE);
        zone(x, 29, l, 22, B_Q_CAT + i);
        x += l + 4;
    }
    bouton(W - 72, 29, 68, 22, qm_phase ? "Arrêter" : "Mesurer", B_Q_MESURER, qm_phase ? 2 : 1, POLICE_13);
    char ctx[112];
    bool mesure = false;
    for (int i = 0; i < nq && ql; i++) if (ql[i].mesure) { mesure = true; break; }
    q_ligne_contexte(ctx, sizeof ctx, mesure);
    texte(8, 54, tronquer(ctx, POLICE_11, W - 16), POLICE_11, TXT2);

    bool aucun = nq > 0 && q_dispo == 0 && !qm_phase;   // nothing to hear here: banner at the bottom
    int bas = aucun ? 220 : 240;
    decoupe(0, Y_QUOI, W, bas);
    int max_dec = nq * H_LIGNE - (bas - Y_QUOI) + 4;
    if (max_dec < 0) max_dec = 0;
    if (!tc_appui || tc_z.id < B_LISTE || tc_z.id >= B_LISTE + 40) {
        liste_dec += liste_v;
        liste_v *= 0.9f;
        if (fabsf(liste_v) < 0.2f) liste_v = 0;
    }
    if (liste_dec < 0) { liste_dec = 0; liste_v = 0; }
    if (liste_dec > max_dec) { liste_dec = (float)max_dec; liste_v = 0; }
    int premier = (int)(liste_dec / H_LIGNE);
    for (int i = premier; i < nq && i < premier + 8 && ql; i++) {
        const QLigne &l = ql[i];
        int y = Y_QUOI + i * H_LIGNE - (int)liste_dec;
        bool ap = tc_appui && !tc_glisse && tc_z.id == B_LISTE + (i - premier);
        bool en_cours = qm_phase && i == qm_i;
        rect_arrondi(4, y, W - 8, H_LIGNE - 3, 6, ap ? melange(PAN, TXT, 40) : PAN);
        if (en_cours) contour_arrondi(4, y, W - 8, H_LIGNE - 3, 6, 1.2f, AMBRE);
        bool net = l.dispo || kw::etat() != kw::ACTIF;   // without receiver: the estimate, without greying anything out
        uint8_t al = net ? 255 : 120;
        disque(13, y + 14, 4, net ? q_couleur(l.s.genre) : TXT2, al);
        int niv = q_niveau(l);
        char e[24];
        q_etat(l, e, sizeof e);
        int le = largeur_texte(e, POLICE_11);
        if (net) {
            uint16_t c = niv >= 4 ? VERT : (niv >= 2 ? AMBRE : TXT2);
            for (int k = 0; k < 5; k++) rect_arrondi(W - 57 + k * 9, y + 5, 6, 8, 2, k < niv ? c : LIGNE);
        }
        texte(24, y + 2, tronquer(l.s.nom, POLICE_13, net ? W - 88 : W - 36), POLICE_13, TXT, al);
        texte(24, y + 16, tronquer(l.s.detail, POLICE_11, W - 12 - 24 - le - 8), POLICE_11, TXT2, al);
        texte(W - 12, y + 16, e, POLICE_11, net && niv >= 4 ? VERT : TXT2, al, DROITE);
        zone(4, y, W - 8, H_LIGNE - 3, B_LISTE + (i - premier), Z_GLISSE);
    }
    sans_decoupe();
    vol_bord(Y_QUOI, bas - Y_QUOI);                     // volume by finger
    if (aucun) {
        bool ap = tc_appui && tc_z.id == B_Q_RECEPTEURS;
        rect(0, 220, W, 20, ap ? melange(PAN, TXT, 40) : PAN);
        rect(0, 220, W, 1, LIGNE);
        const char *t = "Toucher une ligne change de récepteur · Liste  ›";
        texte(CX, 223, t, POLICE_11, AMBRE, 255, CENTRE);
        zone(0, 216, W, 24, B_Q_RECEPTEURS);
    }
    if (qm_phase) {                                     // measurement progress
        rect_arrondi(4, 182, W - 8, 54, 8, PAN, 245);
        contour_arrondi(4, 182, W - 8, 54, 8, 1, AMBRE);
        char t[80];
        const char *nom = qm_i >= 0 && qm_i < nq ? ql[qm_i].s.nom : "";
        char court[28];
        snprintf(court, sizeof court, "%s", nom);
        if (char *p = strstr(court, " ·")) *p = 0;      // "40 m · radioamateurs" -> "40 m"
        snprintf(t, sizeof t, "Mesure : %s… %d sur %d", court, qm_fait + 1 > qm_total ? qm_total : qm_fait + 1, qm_total);
        texte(CX, 187, tronquer(t, POLICE_13, W - 24), POLICE_13, AMBRE, 255, CENTRE);
        rect_arrondi(20, 210, W - 40, 8, 4, LIGNE);
        int l = qm_total ? (W - 40) * qm_fait / qm_total : 0;
        if (l > 6) rect_arrondi(20, 210, l, 8, 4, AMBRE);
        texte(CX, 220, "le son continue · Arrêter garde ce qui est mesuré", POLICE_11, TXT2, 255, CENTRE);
    }
}

static void touche_pave(int i)
{
    int n = strlen(saisie);
    if (i == 11) { if (n) saisie[n - 1] = 0; return; }
    if (i == 12) {
        if (!saisie[0]) { aller(E_RADIO); return; }
        char t[12];
        snprintf(t, sizeof t, "%s", saisie);
        for (char *p = t; *p; p++) if (*p == ',') *p = '.';
        double f = atof(t);
        if (cfg::R.proto == cfg::OWRX) {                // entry in MHz
            f *= 1000.0;
            if (kw::etat() == kw::ACTIF && (f < kw::bande_min_khz() || f > kw::bande_max_khz())) {
                message("Hors de la bande : choisis d'abord une autre bande à gauche");
                return;
            }
        } else if (f < 0 || f > 32000) { message("Fréquence hors bande (0 à 30 000 kHz)"); return; }
        saisie[0] = 0;
        accorder(f);
        aller(E_RADIO);
        return;
    }
    const char *v = strchr(saisie, ',');
    if (i == 9) { if (!v && n < 9) { if (!n) strcpy(saisie, "0"); strcat(saisie, ","); } return; }
    char c = i == 10 ? '0' : (char)('1' + i);
    bool mhz = cfg::R.proto == cfg::OWRX;
    if (v && strlen(v) >= (mhz ? 5u : 3u)) return;  // to 10 Hz (kHz) or to 100 Hz (MHz)
    if (!v && n >= (mhz ? 4 : 5)) return;
    if (n < 10) { saisie[n] = c; saisie[n + 1] = 0; }
}

// ============================ DECODERS =====================================
static void choisir_decodeur(int m)
{
    dec::choisir(m);
    // reception mode recommended for each decoder
    if (m == dec::CW && cfg::R.mode != cfg::CW) changer_mode(cfg::CW);
    if (m == dec::RTTY && cfg::R.mode != cfg::USB && cfg::R.mode != cfg::LSB) changer_mode(cfg::USB);
    if (m == dec::FAX && cfg::R.mode != cfg::USB) changer_mode(cfg::USB);
    if (m == dec::FT8 && cfg::R.mode != cfg::USB) changer_mode(cfg::USB);
}

// ---------------------------------------------------------------- FT8
static int ft8_defil = 0;                            // scrolling lines (0: the most recent at the top)
static float ft8_defil_px = 0;
static int ft8_bande_proche()                        // FT8 band of the frequency listened to (-1: none)
{
    for (int i = 0; i < f8::NB_BANDES; i++) if (fabs(cfg::R.freq_khz - f8::BANDES_KHZ[i]) < 4) return i;
    return -1;
}
static void ft8_bande(int i)
{
    if (i < 0 || i >= f8::NB_BANDES) return;
    if (cfg::R.mode != cfg::USB) changer_mode(cfg::USB);
    if (cfg::R.bp[cfg::USB] < 2700) { cfg::R.bp[cfg::USB] = 2700; cfg::marquer(); }   // filter 300..3000 Hz: the whole FT8 sub-band
    accorder(f8::BANDES_KHZ[i]);
    f8::effacer();
    ft8_defil = 0;
    char m[48];
    snprintf(m, sizeof m, "FT8 %s : %d kHz USB", f8::BANDES_NOM[i], f8::BANDES_KHZ[i]);
    message(m);
}
static void ft8_bande_suivante()
{
    int b = ft8_bande_proche();
    if (b < 0) {                                     // the FT8 band closest to the frequency listened to
        double mieux = 1e9;
        for (int i = 0; i < f8::NB_BANDES; i++) { double d = fabs(cfg::R.freq_khz - f8::BANDES_KHZ[i]); if (d < mieux) { mieux = d; b = i; } }
        ft8_bande(b);
    } else ft8_bande((b + 1) % f8::NB_BANDES);
}
static void ft8_liste(int YT, int HT)
{
    const int LH = 15;
    int visibles = (HT - 6) / LH;
    int n = f8::nb();
    if (ft8_defil > n - visibles) ft8_defil = n - visibles;
    if (ft8_defil < 0) ft8_defil = 0;
    decoupe(4, YT + 1, W - 4, YT + HT - 1);
    uint32_t per_prec = 0;
    for (int k = 0; k < visibles && ft8_defil + k < n; k++) {
        const f8::Message &m = f8::message(ft8_defil + k);
        int y = YT + 3 + k * LH;
        if (k > 0 && m.periode != per_prec) rect(10, y - 1, W - 20, 1, LIGNE);   // separation between periods
        per_prec = m.periode;
        char t[16];
        snprintf(t, sizeof t, "%+d", m.snr);
        texte(34, y, t, POLICE_11, m.snr >= -10 ? VERT : (m.snr >= -18 ? JAUNE : AMBRE), 255, DROITE);
        snprintf(t, sizeof t, "%u", m.hz);
        texte(64, y, t, POLICE_11, TXT2, 255, DROITE);
        texte(70, y, tronquer(m.texte, POLICE_11, 210), POLICE_11, m.cq ? VERT_T : TXT);
        char d[48];
        if (m.km) snprintf(d, sizeof d, "%s %u km", m.pays, m.km); else snprintf(d, sizeof d, "%s", m.pays);
        texte(W - 8, y, tronquer(d, POLICE_11, 110), POLICE_11, TXT2, 255, DROITE);
    }
    sans_decoupe();
    if (n == 0) {
        const char *a = !f8::heure_ok() ? "Heure inconnue : en attente de l'heure Internet" :
                        (ft8_bande_proche() < 0 ? "Touche la bande pour aller sur une fréquence FT8" : "En attente de la fin de la période…");
        texte(CX, YT + HT / 2 - 8, a, POLICE_13, TXT2, 255, CENTRE);
    } else if (ft8_defil > 0) {
        char t[24];
        snprintf(t, sizeof t, "▲ %d plus récents", ft8_defil);
        texte(W - 8, YT + HT - 15, t, POLICE_11, CYAN, 255, DROITE);
    }
    zone(4, YT, W - 8, HT, B_DEC_LISTE, Z_GLISSE);
}

// splits the text into lines that fit the width, keeps the last ones
static int couper_lignes(const char *t, const PoliceAA &p, int largeur, char lignes[][64], int max)
{
    static char tmp[64];
    int n = 0;
    const char *debut = t;
    while (*debut) {
        int k = 0, dernier_espace = -1;
        const char *q = debut;
        while (*q && *q != '\n' && k < 62) {
            tmp[k] = *q;
            tmp[k + 1] = 0;
            if (largeur_texte(tmp, p) > largeur) break;
            if (*q == ' ') dernier_espace = k;
            k++;
            q++;
        }
        int pris = k;
        if (*q && *q != '\n' && dernier_espace > 0) pris = dernier_espace + 1;
        if (pris == 0 && *q && *q != '\n') pris = 1;
        char *dst = lignes[n % max];
        memcpy(dst, debut, pris);
        dst[pris] = 0;
        n++;
        debut += pris;
        if (*debut == '\n') debut++;
    }
    return n;
}

static void ecran_decodeurs()
{
    rect(0, 0, W, 240, FOND);
    rect(0, 0, W, 26, PAN);
    rect(0, 26, W, 1, LIGNE);
    bool ap = tc_appui && tc_z.id == B_RETOUR;
    rect_arrondi(5, 3, 26, 20, 4, ap ? melange(BTN, TXT, 60) : BTN);
    chevron_retour(15, 8, TXT);
    zone(0, 0, 40, 26, B_RETOUR);
    static const char *ONG[4] = { "CW", "RTTY", "FAX", "FT8" };
    for (int i = 0; i < 4; i++) {
        bool on = dec::choisi() == i;
        bouton(38 + i * 56, 3, 52, 20, ONG[i], B_ONGLET + i, on ? 3 : 0, POLICE_13);
    }
    photo_x = 38 + 4 * 56 + 4;          // photo button after the tabs
    char fm[40];
    freq_mode(fm, sizeof fm);
    texte(W - 6, 7, fm, POLICE_11, AMBRE, 255, DROITE);

    // sound preview 0..3 kHz
    const int YS = 28, HS = 30;
    float hpp = dec::hz_par_point();
    for (int r = 0; r < HS; r++) {
        const uint8_t *l = dec::spectre(r);
        static PS_TAB(uint16_t, ligne, [PL]);
        for (int x = 0; x < PL; x++) ligne[x] = wf::couleur(cfg::R.palette, l[x * dec::SP_N / PL]);
        ligne_p(0, (YS + r) * S, ligne, PL);
        ligne_p(0, (YS + r) * S + 1, ligne, PL);
    }
    float bw = hpp * dec::SP_N;                       // Hz covered
    float ton = dec::tonalite_hz();
    float xt = ton * W / bw;
    rect((int)xt, YS, 2, HS, AMBRE, 220);
    zone(0, YS, W, HS, B_DEC_SPECTRE, Z_GLISSE);
    rect(0, YS + HS, W, 1, LIGNE);

    // information
    const int YI = YS + HS + 2;
    if (dec::choisi() == dec::FT8) {
        int b = ft8_bande_proche();
        char t[40];
        if (b >= 0) snprintf(t, sizeof t, "Bande %s  ›", f8::BANDES_NOM[b]); else snprintf(t, sizeof t, "Aller sur FT8  ›");
        bouton(4, YI, 140, 20, t, B_DEC_INFO1, b < 0 ? 1 : 0, POLICE_11);
        int s = f8::secondes_avant();
        if (s < 0) snprintf(t, sizeof t, "Heure inconnue");
        else snprintf(t, sizeof t, "Décodage dans %d s", s);
        texte(152, YI + 3, t, POLICE_11, s < 0 ? AMBRE : TXT);
        // 15 s period bar
        if (s >= 0) { rect(152, YI + 17, 144, 2, LIGNE); rect(152, YI + 17, (15 - s) * 144 / 15, 2, CYAN); }
        if (f8::version()) {
            snprintf(t, sizeof t, "%d msg · %.1f s", f8::derniers(), f8::duree_ms() / 1000.0f);
            texte(W - 6, YI + 3, t, POLICE_11, f8::derniers() ? VERT : TXT2, 255, DROITE);
        }
    } else {
        bouton(4, YI, 140, 20, dec::info1(), B_DEC_INFO1, 0, POLICE_11);
        bouton(148, YI, 150, 20, dec::info2(), B_DEC_INFO2, 0, POLICE_11);
        bool cale = dec::cale();
        disque(W - 70, YI + 10, 4, cale ? VERT : TXT2);
        texte(W - 62, YI + 3, cale ? "Calé" : "Cherche", POLICE_11, cale ? VERT : TXT2);
    }

    // text or image area
    const int YT = YI + 24, HT = 240 - 34 - YT;
    rect_arrondi(4, YT, W - 8, HT, 6, NOIR);
    contour_arrondi(4, YT, W - 8, HT, 6, 1, LIGNE);
    if (dec::choisi() == dec::FT8) {
        ft8_liste(YT, HT);
    } else if (dec::choisi() == dec::FAX) {
        int n = dec::fax_nb_lignes();
        int h = HT - 4;
        for (int r = 0; r < h && r < n; r++) {
            const uint8_t *l = dec::fax_ligne(r);
            // one FAX line = 2 x 2 pixels per point, centred image (640 pixels for FAX_L = W)
            static PS_TAB(uint16_t, ligne, [dec::FAX_L * S]);
            for (int x = 0; x < dec::FAX_L; x++) { uint8_t v = l[x]; ligne[2 * x] = ligne[2 * x + 1] = rgb(v, v, v); }
            int x0 = (PL - dec::FAX_L * S) / 2, yp = (YT + 2 + h - 1 - r) * S;
            ligne_p(x0, yp, ligne, dec::FAX_L * S);
            ligne_p(x0, yp + 1, ligne, dec::FAX_L * S);
        }
        if (n == 0) texte(CX, YT + HT / 2 - 16, "En attente d'une image…", POLICE_13, TXT2, 255, CENTRE);
        texte(CX, YT + HT / 2 + 2, n ? "" : "USB, 1,9 kHz sous la fréquence annoncée", POLICE_11, TXT2, 255, CENTRE);
        zone(4, YT, W - 8, HT, B_DEC_IMAGE, Z_GLISSE);
    } else {
        static PS_TAB(char, lignes, [12][64]);
        tr::brut++;                                     // the decoded text is never translated
        int nl = couper_lignes(dec::texte(), POLICE_13, W - 20, lignes, 12);
        int visibles = (HT - 8) / 17;
        int d = nl > visibles ? nl - visibles : 0;
        for (int i = d; i < nl; i++) {
            const char *t = lignes[i % 12];
            int y = YT + 4 + (i - d) * 17;
            int l = texte(10, y, t, POLICE_13, VERT_T);
            if (i == nl - 1 && (t_ms / 400) % 2) rect(11 + l, y + 2, 7, 13, VERT_T, 180);
        }
        tr::brut--;
        if (nl == 0) {
            const char *aide = dec::choisi() == dec::CW ? "Cale le signal CW dans le filtre" : "Signal RTTY : USB ou LSB";
            texte(CX, YT + HT / 2 - 8, aide, POLICE_13, TXT2, 255, CENTRE);
        }
    }

    vol_bord(YT, HT);                                   // volume by finger without leaving the decoders

    // buttons
    int y = 240 - 31;
    if (dec::choisi() == dec::FT8) {
        bouton(4, y, 127, 27, "Effacer", B_DEC_EFFACER);
        bouton(135, y, 127, 27, "Carte", B_DEC_CARTE, f8::nb() ? 1 : 0);
        bouton(266, y, 130, 27, "Sauver SD", B_DEC_SAUVER, 2);
    } else if (dec::choisi() == dec::RTTY) {
        bouton(4, y, 94, 27, "Effacer", B_DEC_EFFACER);
        bouton(102, y, 94, 27, "Calage", B_DEC_CALER);
        bouton(200, y, 94, 27, "Inverser", B_DEC_INV, dec::inverse() ? 3 : 0);
        bouton(298, y, 98, 27, "Sauver SD", B_DEC_SAUVER, 2);
    } else {
        bouton(4, y, 127, 27, dec::choisi() == dec::FAX ? "Nouvelle" : "Effacer", B_DEC_EFFACER);
        bouton(135, y, 127, 27, "Calage", B_DEC_CALER);
        bouton(266, y, 130, 27, "Sauver SD", B_DEC_SAUVER, 2);
    }
}

// the board screen follows the tabs of the web page (setting saved in NVS)
static bool s_suivre_web = true;
static void suivre_web(bool oui)
{
    s_suivre_web = oui;
    uint8_t v = oui ? 1 : 2;                         // 0 = never saved (on by default)
    plat_nvs_ecrire("suivre_web", &v, 1);
}
bool suit_page_web() { return s_suivre_web; }


// ============================ MONITOR =========================
// Diagnostics: three lines overlaid at the bottom of the waterfall, recomputed once a second,
// drawn at each frame (last: they stay up to date even if the waterfall freezes).
// Green = normal, orange = to watch, red = critical.
static bool s_moniteur = false;
static void moniteur_regler(bool oui)
{
    s_moniteur = oui;                            // no longer saved, off at each start-up
}
bool moniteur_actif() { return s_moniteur; }
// tests on request (the platform raises a flag; the network task acts and writes in the log)
static void test_wifi()
{
    message(plat_test_wifi() ? "Test : WiFi coupé 30 s" : "Test impossible : WiFi pas connecté");
}
static void test_liaison()
{
    message(plat_test_liaison() ? "Test : liaison coupée, reprise attendue" : "Test impossible : pas d'écoute KiwiSDR");
}
int numero_ecran() { return ecran; }
const char *nom_ecran(int n)
{
    static const char *const N[] = { "Radio", "Menu", "Recepteurs", "Frequence", "Decodeurs", "Reglages", "Favoris", "WiFi",
                                     "FM", "Liste FM", "Canaux", "FM trouvees", "Quoi ecouter", "Carte", "Webradio", "Memoire",
                                     "Stations AM", "Notes", "Exploration", "Ecoute", "Accueil" };
    return n >= 0 && n < (int)(sizeof N / sizeof N[0]) ? N[n] : "?";
}

struct MonMorceau { char t[28]; uint16_t c; };
static PS_TAB(MonMorceau, mon_l, [3][8]);
static int mon_n[3] = { 0, 0, 0 };
static uint32_t mon_t = 0;                     // last update of the texts
static uint32_t mon_son0 = 0, mon_wf0 = 0, mon_lig0 = 0, mon_t0 = 0;
static float mon_son_s = -1, mon_wf_s = -1, mon_lig_s = -1;

static uint16_t mon_couleur(int niveau) { return niveau >= 2 ? ROUGE : (niveau == 1 ? AMBRE : VERT); }
static void mon_ajouter(int l, uint16_t c, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void mon_ajouter(int l, uint16_t c, const char *fmt, ...)
{
    if (mon_n[l] >= 8) return;
    MonMorceau &m = mon_l[l][mon_n[l]++];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(m.t, sizeof m.t, fmt, ap);
    va_end(ap);
    m.c = c;
}
static void mon_ko(char *s, size_t n, uint32_t octets)       // 812o, 1,5Ko, 31Ko, 4,8Mo
{
    if (octets >= 1000000) snprintf(s, n, "%u,%uMo", (unsigned)(octets / 1048576), (unsigned)(octets % 1048576 * 10 / 1048576));
    else if (octets >= 10240) snprintf(s, n, "%uKo", (unsigned)(octets / 1024));
    else if (octets >= 1024) snprintf(s, n, "%u,%uKo", (unsigned)(octets / 1024), (unsigned)(octets % 1024 * 10 / 1024));
    else snprintf(s, n, "%uo", (unsigned)octets);
}

static void moniteur_maj()
{
    for (int l = 0; l < 3; l++) mon_n[l] = 0;
    // rates: sound packets, waterfall frames received, lines added to the waterfall (per second)
    uint32_t son, t_son, wfr;
    kw::diag_flux(&son, &t_son, &wfr);
    uint32_t lig = wf::compteur();
    if (mon_t0 && t_ms > mon_t0) {
        float d = (t_ms - mon_t0) / 1000.0f;
        mon_son_s = (son - mon_son0) / d;
        mon_wf_s = (wfr - mon_wf0) / d;
        mon_lig_s = (lig - mon_lig0) / d;
    }
    mon_son0 = son; mon_wf0 = wfr; mon_lig0 = lig; mon_t0 = t_ms;

    PlatMoniteur m;
    bool ok = plat_moniteur(&m);
    // line 1: cores (and the task working the most), frames per second, time since start-up
    if (!ok) mon_ajouter(0, AMBRE, "mesure en attente");
    else if (t_ms - m.t_ms > 3000) mon_ajouter(0, ROUGE, "MESURE FIGEE %us", (unsigned)((t_ms - m.t_ms) / 1000));
    else {
        for (int c = 0; c < 2; c++) {
            int p = m.cpu[c];
            // no colour (90-100 % is normal: the screen is redrawn continuously); the real
            // signs of overload are the frames/s, the audio buffer and the memory
            mon_ajouter(0, p < 0 ? TXT2 : TXT, "C%d %d%%", c, p);
            if (m.tache[c][0]) mon_ajouter(0, TXT2, "%.8s %d ", m.tache[c], m.tache_pct[c]);
        }
    }
    int ips = (int)(s_ips + 0.5f);
    mon_ajouter(0, mon_couleur(ips < 2 ? 2 : (ips < 5 ? 1 : 0)), "%di/s", ips);
    {
        uint32_t s = t_ms / 1000;
        mon_ajouter(0, TXT, " %u:%02u:%02u", (unsigned)(s / 3600), (unsigned)(s / 60 % 60), (unsigned)(s % 60));
    }
    // line 2: internal memory (free / largest block), PSRAM, lowest stack, WiFi
    if (ok) {
        char a[12], b[12];
        mon_ko(a, sizeof a, m.ram_libre);
        mon_ko(b, sizeof b, m.ram_bloc);
        int nl = m.ram_libre < 15000 ? 2 : (m.ram_libre < 30000 ? 1 : 0), nb = m.ram_bloc < 8000 ? 2 : (m.ram_bloc < 16000 ? 1 : 0);
        mon_ajouter(1, mon_couleur(nl > nb ? nl : nb), "RAM %s/%s", a, b);   // free / largest block
        mon_ko(a, sizeof a, m.psram_libre);
        mon_ajouter(1, mon_couleur(m.psram_libre < 300000 ? 2 : (m.psram_libre < 1000000 ? 1 : 0)), "PS %s", a);
        if (m.pile_nom[0]) {
            mon_ko(a, sizeof a, m.pile_min);
            mon_ajouter(1, mon_couleur(m.pile_min < 300 ? 2 : (m.pile_min < 700 ? 1 : 0)), "pile %.8s %s", m.pile_nom, a);
        }
    }
    {
        int r = plat_wifi_rssi();
        if (r) mon_ajouter(1, mon_couleur(r < -85 ? 2 : (r < -75 ? 1 : 0)), "WiFi %d", r);
        else mon_ajouter(1, ROUGE, "WiFi ?");
        if (ok && m.wifi_coupures) mon_ajouter(1, AMBRE, "x%u", (unsigned)m.wifi_coupures);   // WiFi dropouts
    }
    // line 3: sound (packets received per second, age of the last one, buffer, dropouts), waterfall (frames, lines)
    bool kiwi_actif = kw::etat() == kw::ACTIF && !fm::actif() && !wr::actif();
    if (kiwi_actif && mon_son_s >= 0) {
        int ps = (int)lroundf(mon_son_s);
        bool owrx = cfg::R.proto == cfg::OWRX;
        mon_ajouter(2, mon_couleur(ps == 0 ? 2 : (!owrx && ps < 4 ? 1 : 0)), "SON %dp/s", ps);
        uint32_t age = t_son ? t_ms - t_son : 99999;
        mon_ajouter(2, mon_couleur(age > 1000 ? 2 : (age > 500 ? 1 : 0)), "dern %u,%us", (unsigned)(age / 1000), (unsigned)(age % 1000 / 100));
    } else {
        mon_ajouter(2, TXT2, "SON --");
    }
    {
        int r = aud::reserve_ms();
        mon_ajouter(2, mon_couleur(r <= 0 || r > 5000 ? 2 : (r < 100 ? 1 : 0)), "res %dms", r);
        mon_ajouter(2, TXT2, "coup %u", (unsigned)aud::coupures());
        if (ok && m.relances) mon_ajouter(2, AMBRE, "rec %u", (unsigned)m.relances);   // KiwiSDR reconnections
        if (aud::silence()) mon_ajouter(2, AMBRE, "SQ");   // squelch closed: the loudspeaker is muted on purpose
    }
    if (kiwi_actif && !kw::sans_cascade() && mon_wf_s >= 0) {
        int w = (int)lroundf(mon_wf_s), li = (int)lroundf(mon_lig_s);
        mon_ajouter(2, mon_couleur(w == 0 ? 2 : (w < 2 ? 1 : 0)), "WF %d/s", w);
        if (li < w - 1) mon_ajouter(2, mon_couleur(li == 0 ? 2 : 1), "lig %d/s", li);   // only if lines are lost
    }
}

static void moniteur_dessin()
{
    if (!s_moniteur || ecran == E_REGLAGES) return;
    if (!mon_t || t_ms - mon_t >= 1000) { mon_t = t_ms ? t_ms : 1; moniteur_maj(); }
    const int y0 = Y_BAS - 39, h = 13;
    rect(0, y0, W, 39, rgb(0, 0, 0), 150);              // dark veil: the waterfall stays visible behind
    for (int l = 0; l < 3; l++) {
        int x = 3, y = y0 + l * h;
        for (int k = 0; k < mon_n[l]; k++) {
            const MonMorceau &m = mon_l[l][k];
            texte(x + 1, y + 1, m.t, POLICE_11, rgb(0, 0, 0));   // shadow: readable on bright colours
            x += texte(x, y, m.t, POLICE_11, m.c) + 4;
            if (x > W - 4) break;
        }
    }
}

// ============================ SETTINGS ======================================
static const int R_ETALONNER = 0, R_VOLUME = 1, R_BP = 2, R_VITESSE = 3, R_LUMIERE = 4, R_AGC = 5, R_PALETTE = 6,
                 R_ETIQ = 7, R_ADPCM = 8, R_TAMPON = 9, R_AMPLI = 10, R_LIMITEUR = 11, R_SUIVRE = 12, R_SCAN = 13, R_MOLETTE = 14,
                 R_SQUELCH = 15, R_SAM = 16, R_REPRISE = 17, R_VOX = 18, R_GRAVES = 19, R_AIGUS = 20, R_NUIT = 21, R_CWTXT = 22, R_MONITEUR = 23, R_SD = 24, R_INFO = 25,
                 R_SCAN_PAUSE = 26, R_SCAN_ZONE = 27, R_SCAN_BORNES = 28, R_ACCUEIL = 29, NB_R = 30;   // R_ACCUEIL (its buttons have their own numbers)   // scan options (their buttons have their own numbers)   // R_MONITEUR (NB_R stays < 26 + 1: B_REG + 26 is taken)
static uint32_t t_confirme = 0;     // confirmation (calibration, formatting): 2nd touch within 3 s
static int a_confirmer = -1;
static float reg_dec = 0, reg_v = 0;
static const int H_REG = 34;

static const int CUR_X = 200, CUR_LR = 130;          // settings sliders: x from 200 to 330
static void curseur(int x, int y, int l, float t, const char *val, int id)
{
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    rect_arrondi(x, y + 12, l, 6, 3, LIGNE);
    rect_arrondi(x, y + 12, (int)(l * t) + 3, 6, 3, CYAN);
    disque(x + l * t, y + 15, 7, TXT);
    texte(W - 6, y + 8, val, POLICE_13, TXT, 255, DROITE);
    zone(x - 8, y, l + 16, H_REG - 4, id, Z_GLISSE);
    static const int PAS[NB_R] = { 1, 50, 40, 1, 19, 1, 1, 1, 1, 27, 1, 1, 1, 1, 1, 1, 1, 1, 1, 8, 8, 1, 1, 1, 1, 1, 1, 1, 1, 1 };   // one step = one useful step
    int i = id - B_REG;
    reg_curseur(id, x, l, t, i >= 0 && i < NB_R ? PAS[i] : 40);
}

static void segments(int x, int y, int l, const char *const *noms, int n, int sel, int id0)
{
    int w = (l - (n - 1) * 4) / n;
    for (int i = 0; i < n; i++) bouton(x + i * (w + 4), y + 4, w, 22, noms[i], id0 + i, i == sel ? 3 : 0, POLICE_11);
}

static void interrupteur(int x, int y, bool on, int id)
{
    rect_arrondi(x, y + 6, 40, 20, 10, on ? VERT : LIGNE);
    disque(x + (on ? 30 : 10), y + 16, 8, TXT);
    zone(x - 10, y, 60, H_REG - 4, id);
}

static void ecran_reglages()
{
    rect(0, 0, W, 240, FOND);
    entete("Réglages", KIWI_VERSION, TXT2);
    const int y0 = 30;
    // the "Rotary knob" line is only shown if the board has one (ESP32-P4: no)
    int vis[NB_R], nvis = 0;
    for (int i = 0; i < R_SCAN_PAUSE; i++) {
        if (i == R_INFO) vis[nvis++] = R_ACCUEIL;      // welcome screen at start-up
        if (i != R_MOLETTE || mol_existe) vis[nvis++] = i;
        if (i == R_SCAN) { vis[nvis++] = R_SCAN_PAUSE; vis[nvis++] = R_SCAN_ZONE; vis[nvis++] = R_SCAN_BORNES; }
    }
    int max_dec = nvis * H_REG - (240 - y0) + 4;
    if (!tc_appui) { reg_dec += reg_v; reg_v *= 0.9f; if (fabsf(reg_v) < 0.2f) reg_v = 0; }
    if (reg_dec < 0) reg_dec = 0;
    if (reg_dec > max_dec) reg_dec = (float)max_dec;
    decoupe(0, y0, W, 240);
    for (int k = 0; k < nvis; k++) {
        const int i = vis[k];
        int y = y0 + k * H_REG - (int)reg_dec;
        if (y > 240 || y + H_REG < y0) continue;
        rect_arrondi(4, y, W - 8, H_REG - 4, 6, PAN);
        zone(4, y, W - 8, H_REG - 4, B_REG_LISTE, Z_GLISSE);
        static const char *N[NB_R] = { "Étalonner l'écran", "Volume", "Bande passante", "Vitesse waterfall", "Luminosité",
                                       "AGC", "Palette", "Noms des stations", "Audio compressé", "Réserve audio",
                                       "Ampli actif bas", "Limiteur de volume", "Suit la page web", "Sensibilité scan",
                                       "Bouton rotatif", "Squelch", "AM synchrone", "Reprise automatique", "Enregistrer à la voix",
                                       "Graves", "Aigus", "Mode nuit", "Texte morse (Radio)",
                                       "Moniteur (test)", "Carte SD", "Version",
                                       "Pause du scan", "Scan : où chercher", "Bornes du scan", "Écran d'accueil" };
        texte(12, y + 8, N[i], POLICE_13, TXT);
        char v[40];
        int id = B_REG + i;
        switch (i) {
        case R_VOLUME: snprintf(v, sizeof v, "%d %%", cfg::R.volume); curseur(CUR_X, y, CUR_LR, cfg::R.volume / 100.0f, v, id); break;
        case R_BP: {
            int m = cfg::R.mode;
            fmt_hz(v, sizeof v, cfg::R.bp[m]);
            curseur(CUR_X, y, CUR_LR, (float)(cfg::R.bp[m] - cfg::bp_min(m)) / (cfg::bp_max(m) - cfg::bp_min(m)), v, id);
            break;
        }
        case R_VITESSE: { static const char *S[4] = { "1", "2", "3", "4" }; segments(200, y, W - 208, S, 4, cfg::R.wf_vitesse - 1, B_REG + 26); break; }
        case R_LUMIERE: snprintf(v, sizeof v, "%d %%", cfg::R.luminosite); curseur(CUR_X, y, CUR_LR, (cfg::R.luminosite - 5) / 95.0f, v, id); break;
        case R_AGC: { static const char *S[4] = { "Off", "Lent", "Moyen", "Rapide" }; segments(170, y, W - 178, S, 4, cfg::R.agc, B_REG + 30); break; }
        case R_PALETTE:
            for (int p = 0; p < 4; p++) {
                int x = 190 + p * 50;
                for (int k = 0; k < 44; k++) rect(x + k, y + 7, 1, 16, wf::couleur(p, k * 255 / 43));
                if (p == cfg::R.palette) contour_arrondi(x - 2, y + 5, 48, 20, 3, 2, TXT);
                zone(x - 2, y, 48, H_REG - 4, B_REG + 40 + p);
            }
            break;
        case R_ADPCM: texte(W - 70, y + 8, cfg::R.adpcm ? "/4" : "brut", POLICE_11, TXT2, 255, DROITE); interrupteur(W - 54, y, cfg::R.adpcm, id); break;
        case R_TAMPON: snprintf(v, sizeof v, "%d ms", cfg::R.tampon_ms); curseur(CUR_X, y, CUR_LR, (cfg::R.tampon_ms - 150) / 1350.0f, v, id); break;
        case R_AMPLI: interrupteur(W - 54, y, cfg::R.ampli_bas, id); break;
        case R_LIMITEUR: interrupteur(W - 54, y, cfg::R.limiteur, id); break;
        case R_SUIVRE: interrupteur(W - 54, y, s_suivre_web, id); break;
        case R_SCAN: segments(200, y, W - 208, NOMS_SENSIB, 3, sc_sensibilite, B_SCAN_SENS); break;
        case R_SCAN_PAUSE: segments(200, y, W - 208, NOMS_PAUSE, 3, sc_pause_i % 3, B_SCAN_PAUSE); break;
        case R_SCAN_ZONE: { static const char *const Z[3] = { "Tout", "Zones", "Bornes" }; segments(200, y, W - 208, Z, 3, sc_zone_mode % 3, B_SCAN_ZONE); break; }
        case R_SCAN_BORNES: {
            char a[20], b[20];                       // limit set: its frequency (kHz) on the button
            if (sc_bmin > 0) snprintf(a, sizeof a, "MIN %.0f", sc_bmin); else snprintf(a, sizeof a, "MIN ici");
            if (sc_bmax > 0) snprintf(b, sizeof b, "MAX %.0f", sc_bmax); else snprintf(b, sizeof b, "MAX ici");
            bouton(170, y + 4, 70, 22, a, B_SCAN_MIN, sc_bmin > 0 ? 3 : 0, POLICE_11);
            bouton(244, y + 4, 70, 22, b, B_SCAN_MAX, sc_bmax > 0 ? 3 : 0, POLICE_11);
            bouton(318, y + 4, W - 326, 22, "Effacer", B_SCAN_BRAZ, 0, POLICE_11);
            break;
        }
        case R_MOLETTE: { static const char *const M[3] = { "Arrêt", "Normal", "Inversé" };
                          segments(200, y, W - 208, M, 3, mol_reglage, B_MOL_REG); break; }
        case R_SQUELCH: { static const char *const S[4] = { "Arrêt", "Bas", "Moyen", "Haut" }; segments(170, y, W - 178, S, 4, opt.squelch, B_SQUELCH); break; }
        case R_SAM: { static const char *const S[4] = { "Arrêt", "2 bandes", "Haute", "Basse" }; segments(170, y, W - 178, S, 4, opt.sam > 3 ? 1 : opt.sam, B_SAM_SEG); break; }
        case R_REPRISE: interrupteur(W - 54, y, opt.reprise, B_OPT_REPRISE); break;
        case R_VOX: interrupteur(W - 54, y, opt.vox, B_OPT_VOX); break;
        case R_GRAVES: snprintf(v, sizeof v, "%+d dB", opt2.graves); curseur(CUR_X, y, CUR_LR, (opt2.graves + 8) / 16.0f, v, id); break;
        case R_AIGUS: snprintf(v, sizeof v, "%+d dB", opt2.aigus); curseur(CUR_X, y, CUR_LR, (opt2.aigus + 8) / 16.0f, v, id); break;
        case R_NUIT: { static const char *const S[4] = { "Arrêt", "1 min", "5 min", "15 min" }; segments(170, y, W - 178, S, 4, opt2.nuit, B_NUIT); break; }
        case R_CWTXT: texte(W - 70, y + 8, "en CW", POLICE_11, TXT2, 255, DROITE); interrupteur(W - 54, y, !opt2.sans_cw, B_OPT_CWTXT); break;
        case R_MONITEUR:
            if (s_moniteur) {                           // test buttons, only with the monitor on
                bouton(W - 226, y + 3, 80, 24, "WiFi 30 s", B_TEST_WIFI, 0, POLICE_11);
                bouton(W - 142, y + 3, 80, 24, "Liaison", B_TEST_LIAISON, 0, POLICE_11);
            } else texte(W - 70, y + 8, "diagnostic", POLICE_11, TXT2, 255, DROITE);
            interrupteur(W - 54, y, s_moniteur, B_OPT_MONITEUR);
            break;
        case R_ETALONNER: {
            bool c = a_confirmer == R_ETALONNER && t_ms - t_confirme < 3000;
            bouton(W - 116, y + 3, 108, 24, c ? "Confirmer ?" : "Lancer", id, c ? 2 : 0);
            break;
        }
        case R_ETIQ: { static const char *S[4] = { "Non", "EiBi", "Commu.", "Propr." }; segments(200, y, W - 208, S, 4, cfg::R.etiquettes, B_REG + 50); break; }
        case R_SD: {
            if (plat_sd()) texte(200, y + 9, tronquer(plat_sd_etat(), POLICE_11, W - 208), POLICE_11, VERT);
            else {
                // no card: reload (card inserted after start-up) or format; the reason is on the web page
                bool c = a_confirmer == R_SD && t_ms - t_confirme < 3000;
                bouton(W - 184, y + 3, 80, 24, "Relire", B_SD_RELIRE, 0);
                bouton(W - 100, y + 3, 92, 24, c ? "Confirmer ?" : "Formater", id, c ? 2 : 0);
            }
            break;
        }
        case R_ACCUEIL:                                  // at start-up yes / no, and open it right away
            bouton(W - 150, y + 3, 86, 24, "Ouvrir", B_ACC_REG_OUVRIR, 0, POLICE_11);
            interrupteur(W - 54, y, acc_affiche, B_ACC_REG_AFFICHE);
            break;
        case R_INFO:
            bouton(150, y + 3, 96, 24, "Mémoire DMA", B_DIAG_OUV, 0, POLICE_11);     // memory screen here
            {   // touching the version opens the release notes
                int lv = largeur_texte(KIWI_VERSION " ›", POLICE_13);
                bool ap = tc_appui && tc_z.id == B_NOTES_OUV;
                if (ap) rect_arrondi(W - 18 - lv, y + 3, lv + 12, 24, 5, melange(PAN, TXT, 40));
                texte(W - 12, y + 9, KIWI_VERSION " ›", POLICE_13, CYAN, 255, DROITE);
                zone(W - 20 - lv, y, lv + 20, 30, B_NOTES_OUV);
            }
            break;
        }
    }
    sans_decoupe();
}

static void reglage_curseur(int i, int x)
{
    float t = (x - CUR_X) / (float)CUR_LR;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    switch (i) {
    case R_VOLUME: cfg::R.volume = (uint8_t)lroundf(t * 100); plat_volume(cfg::R.volume); break;
    case R_BP: {
        int m = cfg::R.mode;
        int v = cfg::bp_min(m) + (int)(t * (cfg::bp_max(m) - cfg::bp_min(m)));
        v = (v + 50) / 100 * 100;
        if (v != cfg::R.bp[m]) { cfg::R.bp[m] = (uint32_t)v; kw::regler(); }
        break;
    }
    case R_LUMIERE: cfg::R.luminosite = (uint8_t)(5 + lroundf(t * 95)); plat_luminosite(cfg::R.luminosite); break;
    case R_TAMPON: cfg::R.tampon_ms = (uint16_t)((150 + (int)(t * 1350)) / 50 * 50); aud::reserve_visee(cfg::R.tampon_ms); break;
    case R_GRAVES: case R_AIGUS: {                      // -8 .. +8 dB in steps of 2, snaps to 0
        int d = (int)lroundf((t * 16 - 8) / 2) * 2;
        int8_t &val = i == R_GRAVES ? opt2.graves : opt2.aigus;
        if (d != val) { val = (int8_t)d; opt2_appliquer(); opt2_sauver(); }
        return;
    }
    default: return;
    }
    cfg::marquer();
}

static void regler_option(const char *nom, int v)
{
    if (!strcmp(nom, "sq")) opt.squelch = (uint8_t)(v < 0 ? 0 : (v > 3 ? 3 : v));
    else if (!strcmp(nom, "sam")) {
        opt.sam = (uint8_t)(v < 0 ? 0 : (v > 3 ? 3 : v));
        if (opt.sam && cfg::R.proto != cfg::KIWI) message("AM synchrone : sur un KiwiSDR seulement");
    }
    else if (!strcmp(nom, "reprise")) opt.reprise = v ? 1 : 0;
    else if (!strcmp(nom, "vox")) {
        if (mot::enregistre()) { message("Arrête d'abord l'enregistrement"); return; }
        opt.vox = v ? 1 : 0;
    }
    else if (!strcmp(nom, "cwtxt")) { opt2.sans_cw = v ? 0 : 1; opt2_sauver(); return; }
    else if (!strcmp(nom, "nuit")) { opt2.nuit = (uint8_t)(v < 0 ? 0 : (v > 3 ? 3 : v)); opt2_sauver(); t_geste = t_ms; return; }
    else if (!strcmp(nom, "graves")) { opt2.graves = (int8_t)(v < -8 ? -8 : (v > 8 ? 8 : v)); opt2_sauver(); opt2_appliquer(); return; }
    else if (!strcmp(nom, "aigus")) { opt2.aigus = (int8_t)(v < -8 ? -8 : (v > 8 ? 8 : v)); opt2_sauver(); opt2_appliquer(); return; }
    else return;
    opt_sauver();
    opt_appliquer();
}

// ============================ FAVOURITES =======================================
static float fav_dec = 0, fav_v = 0;

// distance of each favourite (its receiver searched in the KiwiSDR and VHF/UHF lists); 65000 = unknown
static uint16_t fav_km[MAX_FAV];
static void maj_fav_km()
{
    static const srv::Serveur **vk = (const srv::Serveur **)plat_malloc_ps(sizeof(void *) * (srv::MAX_PUBLICS + srv::MAX_PERSO));
    static const owl::RecepteurVHF **vv = (const owl::RecepteurVHF **)plat_malloc_ps(sizeof(void *) * owl::MAX_VHF);
    int nk = 0;                                         // all regions (the "Nearby" view is limited to 40)
    for (int r = 0; vk && r < srv::NB_REGIONS; r++)
        if (r != srv::PROCHES) nk += srv::filtrer(r, vk + nk, srv::MAX_PUBLICS + srv::MAX_PERSO - nk);
    int nv = vv ? owl::chercher("", vv, owl::MAX_VHF) : 0;
    for (int i = 0; i < nfav; i++) {
        fav_km[i] = 65000;
        if (!favs[i].hote[0]) continue;
        if (favs[i].libre & 1) { for (int k = 0; k < nv; k++) if (strstr(vv[k]->url, favs[i].hote)) { fav_km[i] = vv[k]->km; break; } }
        else for (int k = 0; k < nk; k++) if (!strcmp(vk[k]->hote, favs[i].hote)) { fav_km[i] = vk[k]->km; break; }
    }
}

static void ecran_favoris()
{
    rect(0, 0, W, 240, FOND);
    { static uint32_t t = 0; if (!t || t_ms - t > 3000) { t = t_ms ? t_ms : 1; maj_fav_km(); } }
    char n[24];
    snprintf(n, sizeof n, "%d / %d", nfav, MAX_FAV);
    entete("Favoris");
    texte(W - 94, 8, n, POLICE_11, TXT2, 255, DROITE);
    bouton(W - 88, 3, 82, 20, sc_liste && sl_fav ? "Arrêter" : "Scanner", B_FAV_SCAN, sc_liste && sl_fav ? 2 : 1, POLICE_13);
    const int y0 = 30, h = 36, hp = 30;
    int total = (nfav ? nfav * h : 50) + 24 + NB_PRESETS * hp;
    int max_dec = total - (240 - y0) + 4;
    if (max_dec < 0) max_dec = 0;
    if (!tc_appui) { fav_dec += fav_v; fav_v *= 0.9f; }
    if (fav_dec < 0) fav_dec = 0;
    if (fav_dec > max_dec) fav_dec = (float)max_dec;
    decoupe(0, y0, W, 240);
    int y = y0 - (int)fav_dec;
    for (int i = 0; i < nfav; i++, y += h) {
        if (y > 240 || y + h < y0) continue;
        bool ap = tc_appui && !tc_glisse && tc_z.id == B_FAV_LIGNE + i;
        rect_arrondi(4, y, W - 8, h - 4, 6, ap ? melange(PAN, TXT, 40) : PAN);
        char f[24];
        fmt_freq_aff(f, sizeof f, favs[i].f);
        texte(12, y + 6, f, POLICE_22, AMBRE);
        rect_arrondi(128, y + 8, 40, 16, 4, PUCE);
        texte(148, y + 8, cfg::nom_mode(favs[i].mode), POLICE_11, PUCE_T, 255, CENTRE);
        texte(176, y + 2, nom_bande(favs[i].f), POLICE_11, TXT2);
        char nr[72];
        const char *nb = favs[i].nom[0] ? favs[i].nom : (favs[i].hote[0] ? favs[i].hote : "récepteur courant");
        if (fav_km[i] < 65000) { char k[16]; snprintf(k, sizeof k, "%u km · ", fav_km[i]); snprintf(nr, sizeof nr, "%s%s", k, nb); }
        else snprintf(nr, sizeof nr, "%s", nb);
        texte(176, y + 16, tronquer(nr, POLICE_11, 212), POLICE_11, TXT);
        zone(4, y, W - 8, h - 4, B_FAV_LIGNE + i, Z_GLISSE | Z_LONG);
    }
    if (!nfav) {
        texte(CX, y + 6, "Aucun favori : touche l'étoile sur l'écran Radio", POLICE_11, TXT2, 255, CENTRE);
        texte(CX, y + 22, "(appui long sur un favori pour le retirer)", POLICE_11, TXT2, 255, CENTRE);
        y += 50;
    }
    texte(8, y + 6, "Préréglages · stations fixes", POLICE_13, CYAN);
    y += 24;
    for (int i = 0; i < NB_PRESETS; i++, y += hp) {
        if (y > 240 || y + hp < y0) continue;
        bool ap = tc_appui && !tc_glisse && tc_z.id == B_PRESET + i;
        rect_arrondi(4, y, W - 8, hp - 4, 6, ap ? melange(PAN, TXT, 40) : PAN);
        char f[24];
        fmt_freq(f, sizeof f, PRESETS[i].f, PRESETS[i].f < 1000 ? 1 : 1);
        texte(12, y + 5, f, POLICE_16, AMBRE);
        texte(100, y + 6, cfg::nom_mode(PRESETS[i].mode), POLICE_11, PUCE_T);
        texte(134, y + 6, tronquer(PRESETS[i].nom, POLICE_11, 256), POLICE_11, TXT);
        zone(4, y, W - 8, hp - 4, B_PRESET + i, Z_GLISSE);
    }
    sans_decoupe();
    vol_bord(y0, 240 - y0);                             // volume by finger
}

static void ouvrir_fav(const Favori &f);
static void ouvrir_favori(int i)
{
    if (i < 0 || i >= nfav) return;
    ouvrir_fav(favs[i]);
}
// a favourite or a recent station (same format)
static void ouvrir_fav(const Favori &f)
{
    cfg::R.mode = f.mode;
    cfg::R.bp[f.mode] = f.bp ? f.bp : cfg::R.bp[f.mode];
    accorder(f.f);
    bool owrx = f.libre & 1;
    bool autre = f.hote[0] && (strcmp(f.hote, cfg::R.hote) || f.port != cfg::R.port || owrx != (cfg::R.proto == cfg::OWRX));
    if (autre || (f.hote[0] && kw::etat() != kw::ACTIF)) {
        if (owrx) connecter(f.hote, f.port, "", f.nom, cfg::OWRX, (f.libre & 2) != 0, f.chemin);
        else connecter(f.hote, f.port, f.mdp, f.nom);
        cfg::R.freq_khz = f.f;                          // the connection may have reset the frequency to zero
    }
    aller(E_RADIO);
}

// ============================ WIFI ==========================================
static void ecran_wifi()
{
    rect(0, 0, W, 240, FOND);
    entete("WiFi et portail web");
    int w = plat_wifi_etat();
    static const char *ETATS[4] = { "Hors ligne", "Connexion…", "Connecté", "Point d'accès" };
    char l[7][2][64];
    snprintf(l[0][0], 64, "État");          snprintf(l[0][1], 64, "%s", ETATS[w & 3]);
    snprintf(l[1][0], 64, "Réseau");        snprintf(l[1][1], 64, "%s", plat_wifi_nom());
    snprintf(l[2][0], 64, "Adresse");       snprintf(l[2][1], 64, "%s", plat_wifi_ip());
    snprintf(l[3][0], 64, "Signal WiFi");   if (w == WIFI_OK) snprintf(l[3][1], 64, "%d dBm", plat_wifi_rssi()); else snprintf(l[3][1], 64, "–");
    snprintf(l[4][0], 64, "Flux · écran");  snprintf(l[4][1], 64, "%u,%u ko/s · %d images/s", (unsigned)(kw::debit_octets() / 1000), (unsigned)(kw::debit_octets() % 1000 / 100), (int)(s_ips + 0.5f));
    if (kw::etat() == kw::ACTIF) {
        snprintf(l[5][0], 64, "Réserve son"); snprintf(l[5][1], 64, "%d ms%s · %u coupures", aud::reserve_ms(), aud::en_lecture() ? "" : " (remplissage)", (unsigned)aud::coupures());
    } else {
        snprintf(l[5][0], 64, "Réserve son"); snprintf(l[5][1], 64, "– · %u coupures", (unsigned)aud::coupures());
    }
    snprintf(l[6][0], 64, "Écran tactile");
    snprintf(l[6][1], 64, "%s", doigts_max >= 2 ? "2 doigts vus : pincement OK" : "pose 2 doigts pour tester");
    rect_arrondi(6, 30, W - 12, 126, 8, PAN);
    for (int i = 0; i < 7; i++) {
        texte(16, 34 + i * 17, l[i][0], POLICE_13, TXT2);
        texte(W - 16, 34 + i * 17, tronquer(l[i][1], POLICE_13, 280), POLICE_13, i == 6 && doigts_max >= 2 ? VERT : TXT, 255, DROITE);
    }
    rect_arrondi(6, 160, W - 12, 40, 8, PUCE);
    char u[64];
    snprintf(u, sizeof u, "http://%s/", plat_wifi_ip());
    texte(CX, 164, "Portail : ouvre cette adresse sur ton téléphone", POLICE_11, PUCE_T, 255, CENTRE);
    texte(CX, 179, u, POLICE_16, TXT, 255, CENTRE);
    bouton(6, 206, W - 12, 28, "Oublier ce WiFi (appui long)", B_OUBLIER_WIFI, 0, POLICE_13, Z_LONG);
}

// ============================ Navigation ====================================
static int ecran_prec = E_RADIO;
static int vol_avant_muet = 70;
static uint32_t t_repet = 0;

// ============================ Auto AM ==================================
static bool am_auto_en_jeu()
{
    return smart_actif() && cfg::R.mode == cfg::AM && cfg::R.proto == cfg::KIWI && kw::etat() == kw::ACTIF && cfg::R.freq_khz < 30000;
}

// Smart RX: does a neighbouring station (channel 5 kHz away) spill over one side? On the waterfall we compare
// what rises above the noise between 2 and 4.5 kHz on each side of the carrier. If one side is clearly more
// disturbed (8 dB more, 10 dB above the noise), the other sideband is kept (synchronous AM on one sideband: the
// carrier and the clean sideband). It needs a fine enough waterfall (250 Hz per point at most).
static void smart_cote(float kpp)
{
    static int prop = 0, vu = 0;
    static uint32_t t_sym = 0;
    // when no measurement is possible (zoom too fine: +-10 kHz off screen, or narrow filter), go back to both
    // sidebands instead of keeping an old choice (SAU stays stuck on a station that has nothing to do with it any more)
    if (kpp <= 0 || kpp > 0.25f || cfg::R.bp[cfg::AM] < 5000) { prop = vu = 0; if (aa_cote) { aa_cote = 0; aa_t = t_ms; } return; }
    const float *sp = wf::spectre();
    double f0 = kw::cascade_centre_khz() - kw::cascade_largeur_khz() / 2;
    int ic = (int)lround((cfg::R.freq_khz - f0) / kpp);
    int r = (int)ceilf(10.0f / kpp);
    if (ic - r < 0 || ic + r >= wf::L) { prop = vu = 0; if (aa_cote) { aa_cote = 0; aa_t = t_ms; } return; }
    // noise: 25th percentile of +-10 kHz (partial sort on a small sample)
    float ech[64];
    int ne = 0;
    for (int k = -r; k <= r && ne < 64; k += (2 * r / 64) + 1) ech[ne++] = sp[ic + k];
    std::sort(ech, ech + ne);
    float bruit = ech[ne / 4];
    float cote[2] = { -99, -99 };
    int a = (int)(2.0f / kpp), b = (int)(4.5f / kpp);
    for (int s = 0; s < 2; s++) {
        float m = 0;
        int n = 0;
        for (int k = a; k <= b; k++) { m += sp[ic + (s ? k : -k)]; n++; }
        cote[s] = n ? m / n - bruit : -99;               // [0] lower, [1] upper
    }
    int c = 0;
    if (cote[1] > 10 && cote[1] - cote[0] > 8) c = 3;     // disturbed above: lower sideband
    else if (cote[0] > 10 && cote[0] - cote[1] > 8) c = 2;  // disturbed below: upper sideband
    if (fabsf(cote[1] - cote[0]) > 4) t_sym = t_ms;
    if (c && c == prop) { if (vu < 10) vu++; } else { prop = c; vu = c ? 1 : 0; }
    if (vu >= 3 && aa_cote != prop) { aa_cote = prop; aa_t = t_ms; }      // 1.5 s in a row: switch
    else if (aa_cote && !c && t_ms - t_sym > 10000) { aa_cote = 0; aa_t = t_ms; }   // 10 s symmetrical: 2 sidebands
}

// local DSP according to the choice and the mode
static void dsp_tic()
{
    int f = aud::DSP_AUCUN, nrl = 0, m = cfg::R.mode;
    bool kiwi = cfg::R.proto == cfg::KIWI;
    switch (orx.dsp) {
    case DSPP_AUTO:
        if (m == cfg::CW) f = aud::DSP_CW;
        else if (m == cfg::AM) f = aud::DSP_MUSIQUE;      // 50 Hz - 5.5 kHz (Voice cut at 3 kHz: muffled sound)
        else if (m == cfg::LSB || m == cfg::USB || m == cfg::FM) f = aud::DSP_VOIX;
        break;
    case DSPP_VOIX: f = m == cfg::CW ? aud::DSP_CW : aud::DSP_VOIX; break;
    case DSPP_MUSIQUE: f = m == cfg::CW ? aud::DSP_CW : aud::DSP_MUSIQUE; break;
    case DSPP_DX:
        f = m == cfg::CW ? aud::DSP_CW : aud::DSP_VOIX;
        if (kiwi && m != cfg::CW && !cfg::R.nr) nrl = 1;    // gentle noise reduction by the board (not twice)
        break;
    default: break;
    }
    if (m == cfg::WFM) f = aud::DSP_AUCUN;
    aud::filtre_local(f);
    kw::nr_local(nrl);
}

// IQ Expert, under the DMA memory guard (admission 24576 / 16384 never lowered, + 8 KB of margin
// to enter: the IQ stream is 2 to 8 times larger than the sound). Automatic return to normal sound if the DMA
// runs short, if the sound cuts out (network too slow) or if the server sends no IQ.
static void iq_suspendre(const char *raison, uint32_t ms)
{
    kw::iq_expert(false);
    iq_bloque = t_ms + ms;
    iq_raison = raison;
    char m[96];
    snprintf(m, sizeof m, "IQ Expert en pause : %s", raison);
    message(m);
    plat_journal("IQ", "suspendu", raison);
}

// general DMA guard. Below 32 KB free (the admission threshold is 24 KB), the board reduces by itself
// what it receives: slowest waterfall, IQ Expert paused. Back to normal after 10 s above 40 KB.
static bool dma_basse = false;
static void dma_garde_tic()
{
    static uint32_t t_haut = 0;
    PlatMemoire pm;
    plat_memoire(&pm);
    if (pm.dma_libre < 32768u || pm.dma_bloc < 16384u) {
        if (!dma_basse) {
            dma_basse = true;
            char j[64];
            snprintf(j, sizeof j, "DMA %u o libres, bloc %u : waterfall ralenti", (unsigned)pm.dma_libre, (unsigned)pm.dma_bloc);
            plat_journal("P4", "garde DMA", j);
            message("Mémoire DMA basse : waterfall ralenti, son compressé");
        }
        t_haut = t_ms;
    } else if (dma_basse && pm.dma_libre >= 40960u && t_ms - t_haut > 10000) {
        dma_basse = false;
        plat_journal("P4", "garde DMA", "reserve revenue : waterfall normal");
    }
    if (dma_basse && pm.dma_libre < 40960u) t_haut = t_ms;    // 10 s in a row above 40 KB to come back
    kw::cascade_lente(dma_basse);
    kw::son_compresse_secours(dma_basse);                     // raw sound = 4 x more data: compressed while the DMA is low
    if (dma_basse && kw::iq_expert_voulu()) iq_suspendre("mémoire DMA basse", 120000);
}

static void iq_tic()
{
    static uint32_t t0 = 0, coup0 = 0;
    int m = cfg::R.mode;
    bool voulu = orx.reception == RX_IQ && cfg::R.proto == cfg::KIWI && kw::etat() == kw::ACTIF &&
                 (m == cfg::AM || m == cfg::LSB || m == cfg::USB || m == cfg::CW) && !mot::enregistre();
    if (!voulu) { if (kw::iq_expert_voulu()) kw::iq_expert(false); return; }
    PlatMemoire pm;
    plat_memoire(&pm);
    if (!kw::iq_expert_voulu()) {
        if ((int32_t)(t_ms - iq_bloque) < 0) return;
        if (dma_basse || pm.dma_libre < 24576u + 8192u || pm.dma_bloc < 16384u) { iq_raison = "mémoire DMA juste, en attente"; return; }
        kw::iq_expert(true);
        t0 = t_ms; coup0 = aud::coupures(); iq_raison = "";
        char j[64];
        snprintf(j, sizeof j, "DMA %u o libres, bloc %u", (unsigned)pm.dma_libre, (unsigned)pm.dma_bloc);
        plat_journal("IQ", "marche", j);
        return;
    }
    if (pm.dma_libre < 24576u || pm.dma_bloc < 16384u) { iq_suspendre("mémoire DMA basse", 120000); return; }
    if (t_ms - t0 > 6000 && !kw::iq_expert_actif()) { iq_suspendre("le serveur n'envoie pas d'IQ", 120000); return; }
    if (aud::coupures() - coup0 >= 3) {
        if (t_ms - t0 < 30000) { iq_suspendre("réseau trop lent (son coupé)", 120000); return; }
        t0 = t_ms - 6001; coup0 = aud::coupures();
    }
    if (t_ms - t0 > 30000 && t_ms - t0 < 30600) { coup0 = aud::coupures(); }
}

static void rx_suivant()
{
    orx.reception = (uint8_t)((orx.reception + 1) % NB_RX);
    orx_sauver();
    iq_bloque = 0;
    aa_classe = -1;
    static const char *const M[NB_RX] = {
        "Réception Direct : le KiwiSDR fait tout, aucun réglage automatique",
        "Smart RX : filtre, parasites, synchro et bande la moins gênée réglés seuls",
        "IQ Expert : Smart RX + démodulation par la carte (flux IQ sans compression)" };
    message(M[orx.reception]);
}

static void dsp_suivant()
{
    orx.dsp = (uint8_t)((orx.dsp + 1) % NB_DSPP);
    orx_sauver();
    static const char *const M[NB_DSPP] = {
        "DSP arrêté : son du récepteur tel quel",
        "DSP Auto : filtre adapté au mode (voix, musique, CW)",
        "DSP Voix : 220 – 3000 Hz, parole plus nette",
        "DSP Musique : graves gardés, 50 – 5500 Hz",
        "DSP DX : voix + réduction de bruit faite par la carte" };
    message(M[orx.dsp]);
}

static void rx_etat(char *e, int n)
{
    if (orx.reception == RX_IQ) {
        if (kw::iq_expert_actif()) {
            if (cfg::R.mode == cfg::AM) snprintf(e, n, "IQ Expert en marche · %s · porteuse %+.0f Hz%s", kw::iq_accroche() > 0.8f ? "synchro accrochée" : "enveloppe (signal faible)",
                                                kw::iq_ecart_hz(), aa_cote == 2 ? " · bande haute" : (aa_cote == 3 ? " · bande basse" : ""));
            else snprintf(e, n, "IQ Expert en marche · démodulation par la carte");
            return;
        }
        if (iq_raison[0]) { snprintf(e, n, "IQ Expert : %s", iq_raison); return; }
        if (cfg::R.mode == cfg::FM || cfg::R.proto != cfg::KIWI) { snprintf(e, n, "IQ Expert : AM, BLU et CW sur KiwiSDR seulement"); return; }
        snprintf(e, n, "IQ Expert : démarrage…");
        return;
    }
    if (orx.reception == RX_DIRECT) { snprintf(e, n, "Direct : réglages à la main (Réglages › AM synchrone)"); return; }
    if (cfg::R.mode != cfg::AM) { snprintf(e, n, "Smart RX agit en AM : filtre, parasites, synchro, bande"); return; }
    char b[16];
    fmt_hz(b, sizeof b, cfg::R.bp[cfg::AM]);
    const char *sy = aa_cote == 2 ? "bande haute (gêne en bas)" : (aa_cote == 3 ? "bande basse (gêne en haut)" :
                     (kw::am_bande() ? (aa_sync ? "synchro : le signal fluctue" : "synchro (Réglages)") : "AM simple : signal stable"));
    snprintf(e, n, "Smart RX · filtre %s · %s", b, sy);
}

// every 500 ms: filter, noise blanker, buffer, and synchronous AM if the signal fluctuates
static void am_calage_tic();
static void af_tic();
static void am_auto_tic()
{
    static uint32_t t = 0, t_calme = 0;
    static double f_prec = -1;
    if (t_ms - t < 500) return;
    t = t_ms;
    am_calage_tic();                                    // lock on the carrier (AM stations)
    af_tic();                                           // automatic fine tuning (Smart RX)
    bool jeu = am_auto_en_jeu();
    dma_garde_tic();
    dsp_tic();
    iq_tic();
    if (!wr::actif() && !fm::actif()) {                 // the web radio and the FM keep their buffer
        int r = cfg::R.tampon_ms;
        if (jeu && r < 300) r = 300;                    // the network is shaky: 300 ms avoid gaps
        aud::reserve_visee(r);
    }
    kw::anti_parasites_auto(jeu ? 1 : 0);
    kw::agc_am_lent(smart_actif());                     // AM in Smart RX: slow AGC with hang
    if (cfg::R.mode != cfg::AM || !smart_actif()) aa_classe = -1;
    if (!jeu) {
        if (aa_sync || aa_cote) { aa_sync = false; aa_cote = 0; kw::am_synchrone(opt.sam); }
        return;
    }
    // filter: once per frequency class (it can then be changed by hand)
    int classe = cfg::R.freq_khz < 1800 ? 0 : 1;
    if (classe != aa_classe) {
        aa_classe = classe;
        uint32_t l = classe == 0 ? 9000 : 7000;         // LW/MW: 9 kHz channels; shortwave: 5 kHz
        if (cfg::R.bp[cfg::AM] != l || cfg::decal[cfg::AM]) { cfg::R.bp[cfg::AM] = l; cfg::decal[cfg::AM] = 0; cfg::marquer(); kw::regler(); }
    }
    // other station: start again in plain AM, the measurement starts again
    if (fabs(cfg::R.freq_khz - f_prec) > 2) { f_prec = cfg::R.freq_khz; aa_sync = false; aa_cote = 0; aa_t = t_ms; aa_snr = 0; aa_ecart = 0; t_calme = t_ms; }
    // signal fluctuation over 5 s (standard deviation of the S-meter)
    int n = sig_n < 10 ? sig_n : 10;
    if (n >= 8) {
        float m = 0, m2 = 0;
        for (int k = 0; k < n; k++) { float v = sig_h[(sig_i - 1 - k + 2 * NB_SIG) % NB_SIG]; m += v; m2 += v * v; }
        m /= n; m2 = m2 / n - m * m;
        aa_ecart = m2 > 0 ? sqrtf(m2) : 0;
    }
    // signal / noise where the filter is
    float kpp = khz_par_px();
    if (kpp > 0) {
        int bas, haut;
        cfg::bande_passante_ecran(cfg::R.mode, cfg::R.bp[cfg::R.mode], &bas, &haut);
        double f0 = kw::cascade_centre_khz() - kw::cascade_largeur_khz() / 2;
        double a = cfg::R.freq_khz + bas / 1000.0, b = cfg::R.freq_khz + haut / 1000.0;
        if (b - a < 3 * kpp) { double mm = (a + b) / 2; a = mm - 1.5 * kpp; b = mm + 1.5 * kpp; }
        float au = 0;
        if (quoi::compter(wf::spectre(), wf::L, f0, kpp, a, b, 1, 0, nullptr, &au) <= 0) au = 0;
        aa_snr += (au - aa_snr) * 0.3f;
    }
    if (aa_ecart >= 1.2f) t_calme = t_ms;
    if (opt.sam == 0 && n >= 8) {
        // fading (the signal varies by more than 2.5 dB) on a strong enough signal: synchronous AM.
        // It only goes back to plain AM if the signal becomes too weak or stays calm for a minute.
        if (!aa_sync && aa_ecart > 2.5f && aa_snr > 10 && t_ms - aa_t > 8000) { aa_sync = true; aa_t = t_ms; }
        else if (aa_sync && t_ms - aa_t > 15000 && (aa_snr < 6 || t_ms - t_calme > 60000)) { aa_sync = false; aa_t = t_ms; }
    }
    if (opt.sam) aa_sync = false;
    smart_cote(kpp);
    int voulu = opt.sam ? opt.sam : (aa_cote ? aa_cote : (aa_sync ? 1 : 0));
    if (kw::am_bande() != voulu) kw::am_synchrone(voulu);
}

// mode shown on the chip: "SAM" when synchronous AM is running
static const char *nom_mode_aff()
{
    if (cfg::R.mode == cfg::AM && cfg::R.proto == cfg::KIWI) {
        static const char *const S[4] = { "AM", "SAM", "SAU", "SAL" };
        if (kw::iq_expert_actif()) return kw::am_bande() >= 2 ? S[kw::am_bande()] : (kw::iq_accroche() > 0.8f ? "SAM" : "AM");
        return S[kw::am_bande() & 3];
    }
    return cfg::nom_mode(cfg::R.mode);
}

// ============================ reliable AM stations =========================
static int ams_ordre[32], ams_n = 0;

// clean AM listening. Before, touching a station only changed the mode and the step: zoom 3.7 kHz, squelch,
// single sideband (SAU), double noise reductions stayed from before (choppy sound, whistle, hiss). Here, a
// simple and safe chain: zoom 29 kHz, both sidebands (auto sync may come later), squelch off,
// KiwiSDR noise reduction and notch off, DX profile (double reduction) brought back to Auto,
// then automatic lock on the real carrier (transmitters drift: +-1.5 kHz).
static uint32_t amc_t = 0;                       // carrier lock requested (0: none)
static double amc_f = 0;                         // station frequency
static int amc_vu = 0;
static double amc_pic = 0;
static void ecoute_am_propre()
{
    cfg::R.mode = cfg::AM;
    appliquer_zoom_mode();
    aa_classe = -1;                                     // filter reset for this station
    aa_cote = 0; aa_sync = false; aa_t = t_ms;
    if (opt.squelch || opt.sam) { opt.squelch = 0; opt.sam = 0; opt_sauver(); opt_appliquer(); }
    if (cfg::R.nr || cfg::R.notch || cfg::R.nb) { cfg::R.nr = 0; cfg::R.notch = 0; cfg::R.nb = 0; kw::regler_bruit(); }
    if (orx.dsp == DSPP_DX || orx.dsp == DSPP_VOIX) { orx.dsp = DSPP_AUTO; orx_sauver(); }
    if (orx.reception == RX_DIRECT) { orx.reception = RX_SMART; orx_sauver(); }
    cfg::marquer();
}
static void ams_regler(const ams::Station &st)
{
    ecoute_am_propre();
    cfg::R.pas = (uint8_t)cfg::pas_par_defaut(cfg::AM, st.khz);
    amc_f = st.khz; amc_t = t_ms ? t_ms : 1; amc_vu = 0; amc_pic = 0;
}
// lock on the carrier: when the waterfall shows the new window, strongest peak within +-1.5 kHz, at least 10 dB
// above the noise, at the same place (+-30 Hz) for two measurements in a row; only once per station.
static void am_calage_tic()
{
    if (!amc_t || t_ms - amc_t < 2500) return;
    if (t_ms - amc_t > 20000 || cfg::R.mode != cfg::AM || fabs(cfg::R.freq_khz - amc_f) > 2) { amc_t = 0; return; }
    if (mr.phase) { amc_t = t_ms - 2000; return; }      // Best in progress: wait for the end
    if (kw::etat() != kw::ACTIF) return;
    float sp = kw::cascade_largeur_khz(), kpp = sp / wf::L;
    if (sp <= 0 || kpp > 0.08f) return;                // window not yet at the right zoom
    double f0 = kw::cascade_centre_khz() - sp / 2;
    int a = (int)lround((amc_f - 1.5 - f0) / kpp), b = (int)lround((amc_f + 1.5 - f0) / kpp);
    if (a < 1 || b > wf::L - 2) return;
    const float *s = wf::spectre();
    int im = -1; float m = -999;
    for (int i = a; i <= b; i++) if (s[i] > m) { m = s[i]; im = i; }
    if (im < 0 || m < wf::plancher_db() + 10) { if (t_ms - amc_t > 10000) { amc_t = 0; message("Pas de porteuse nette ici : essaie Meilleur"); } return; }
    float y0 = s[im - 1], y1 = s[im], y2 = s[im + 1], den = y0 - 2 * y1 + y2, d = 0;
    if (den < 0) { d = 0.5f * (y0 - y2) / den; d = d > 0.5f ? 0.5f : (d < -0.5f ? -0.5f : d); }
    double f = f0 + (im + d + 0.5) * kpp;
    if (amc_vu && fabs(f - amc_pic) < 0.03) {
        amc_t = 0;
        double fr = floor(f * 100 + 0.5) / 100;         // to 10 Hz
        if (fabs(fr - cfg::R.freq_khz) >= 0.02) {
            char t[64];
            snprintf(t, sizeof t, "Calé sur la porteuse : %+d Hz", (int)lround((fr - amc_f) * 1000));
            accorder(fr);
            message(t);
        }
        return;
    }
    amc_pic = f; amc_vu = 1;
}

// ---- automatic fine tuning (Smart RX) ----
// When you stop on a station (end of a tuning gesture, station found by the scan), only once:
//  AM: lock on the carrier (like the AM stations); light noise reduction if the signal is weak.
//  SSB: filter width according to what the voice really occupies (1.8 to 3 kHz), medium AGC, light NR if weak signal.
//  CW: lock on the note, 500 Hz filter (300 Hz if weak signal), fast AGC, no NR.
// Synchronous AM, single sideband and noise blanker stay managed by Smart RX (am_auto_tic).
static double af_fait = -1, af_vu = -1;
static uint32_t af_t = 0;
static bool af_scan = false;                     // the scan has just stopped on a station
static void af_station_trouvee() { af_scan = true; af_t = t_ms; af_vu = cfg::R.freq_khz; }
static float af_snr(double a, double b)          // signal / noise between a and b (kHz)
{
    float kpp = khz_par_px(), au = 0;
    double f0 = kw::cascade_centre_khz() - kw::cascade_largeur_khz() / 2;
    if (kpp <= 0 || quoi::compter(wf::spectre(), wf::L, f0, kpp, a, b, 1, 0, nullptr, &au) <= 0) return 0;
    return au;
}
static void af_appliquer()
{
    char m[96];
    m[0] = 0;
    const float *sp = wf::spectre();
    float kpp = khz_par_px(), plancher = wf::plancher_db();
    int md = cfg::R.mode;
    bool change_bruit = false;
    if (md == cfg::AM) {
        amc_f = cfg::R.freq_khz; amc_t = t_ms - 2500; amc_vu = 0; amc_pic = 0;   // carrier lock (am_calage_tic)
        float snr = af_snr(cfg::R.freq_khz - 3, cfg::R.freq_khz + 3);
        uint8_t nr = snr > 0 && snr < 12 ? 1 : 0;
        if (cfg::R.nr != nr) { cfg::R.nr = nr; change_bruit = true; }
        snprintf(m, sizeof m, "Accord fin : AM, %s", nr ? "signal faible : réduction de bruit" : "signal propre");
    } else if ((md == cfg::USB || md == cfg::LSB) && kpp > 0 && kpp <= 0.1f) {
        // voice occupancy: from the filter edge outwards, where the average level stays 6 dB above the noise
        int sens = md == cfg::USB ? 1 : -1;
        double fin = 0;
        for (double d = 0.3; d <= 4.0; d += 0.1) {
            int x = (int)lroundf(x_de_f(cfg::R.freq_khz + sens * d));
            if (x < 2 || x >= wf::L - 2) break;
            float v = (sp[x - 1] + sp[x] + sp[x + 1]) / 3;
            if (v > plancher + 6) fin = d;
        }
        float snr = af_snr(cfg::R.freq_khz + (sens > 0 ? 0.3 : -3.0), cfg::R.freq_khz + (sens > 0 ? 3.0 : -0.3));
        if (fin >= 1.0) {
            uint32_t l = (uint32_t)(lround((fin + 0.2) * 10) * 100);
            if (l < 1800) l = 1800;
            if (l > 3000) l = 3000;
            if (cfg::R.bp[md] != l) { cfg::R.bp[md] = l; cfg::marquer(); kw::regler(); }
        }
        uint8_t nr = snr > 0 && snr < 12 ? 1 : 0;
        if (cfg::R.nr != nr) { cfg::R.nr = nr; change_bruit = true; }
        if (cfg::R.agc != 2) { cfg::R.agc = 2; kw::regler_agc(); }
        char b[16];
        fmt_hz(b, sizeof b, cfg::R.bp[md]);
        snprintf(m, sizeof m, "Accord fin : filtre %s, AGC moyen%s", b, nr ? ", réduction de bruit" : "");
    } else if (md == cfg::CW && kpp > 0 && kpp <= 0.05f) {
        int c = (int)lroundf(x_de_f(cfg::R.freq_khz)), r = (int)(0.3f / kpp) + 1;
        int im = -1; float mx = -999;
        for (int i = c - r; i <= c + r; i++) if (i > 0 && i < wf::L - 1 && sp[i] > mx) { mx = sp[i]; im = i; }
        bool net = im > 0 && mx > plancher + 8;
        if (net) {
            float y0 = sp[im - 1], y1 = sp[im], y2 = sp[im + 1], den = y0 - 2 * y1 + y2, d = 0;
            if (den < 0) { d = 0.5f * (y0 - y2) / den; d = d > 0.5f ? 0.5f : (d < -0.5f ? -0.5f : d); }
            accorder(floor(f_de_x((float)im + d + 0.5f) * 100 + 0.5) / 100);
        }
        uint32_t l = net && mx > plancher + 15 ? 500 : 300;
        if (cfg::R.bp[md] != l) { cfg::R.bp[md] = l; cfg::marquer(); kw::regler(); }
        if (cfg::R.nr) { cfg::R.nr = 0; change_bruit = true; }
        if (cfg::R.agc != 3) { cfg::R.agc = 3; kw::regler_agc(); }
        snprintf(m, sizeof m, "Accord fin : CW %s, filtre %u Hz, AGC rapide", net ? "calé sur la note" : "(pas de note nette)", (unsigned)l);
    }
    if (change_bruit) { cfg::marquer(); kw::regler_bruit(); }
    if (m[0]) message(m);
}
static void af_tic()
{
    if (orx.reception != RX_SMART || cfg::R.proto != cfg::KIWI || kw::etat() != kw::ACTIF || mr.phase) { af_vu = -1; af_scan = false; return; }
    if (sc_sens && !(af_scan && sc_phase == SC_ECOUTE)) return;            // during the scan search: nothing
    if (tc_appui) { af_t = t_ms; return; }                                 // gesture in progress
    double f = cfg::R.freq_khz;
    if (fabs(f - af_vu) > 0.05) { af_vu = f; af_t = t_ms; return; }        // the frequency is still moving
    if (fabs(f - af_fait) < 2.0 && !af_scan) return;                       // already done for this station
    if (t_ms - af_t < 1500) return;                                        // 1.5 s without moving (waterfall up to date)
    af_scan = false;
    af_fait = f;
    af_appliquer();
}

// look for the best free KiwiSDR starting from the transmitter
static void ams_meilleur(const ams::Station &st)
{
    if (srv::nb_publics() + srv::nb_perso() == 0) {
        if (plat_wifi_etat() == WIFI_OK && !plat_liste_en_cours()) plat_liste_telecharger();
        message("Liste des KiwiSDR en chargement : réessaie dans un instant");
        return;
    }
    ams_regler(st);
    cfg::R.freq_khz = st.khz;
    cfg::marquer();
    if (kw::etat() == kw::ACTIF && cfg::R.proto == cfg::KIWI) kw::regler();
    if (mr.phase) mr_fin(nullptr);
    aller(E_RADIO);
    mr_ref_la = st.lat; mr_ref_lo = st.lon; mr_hf = true;
    mr_lancer();
}

// distance between the receiver listened to and the transmitter (km; -1 unknown)
static int ams_km(const ams::Station &st)
{
    if (!(kw::etat() == kw::ACTIF && cfg::R.proto == cfg::KIWI)) return -1;
    float la = q_ctx.lat, lo = q_ctx.lon;
    if (la == 0 && lo == 0) { la = cfg::R.lat; lo = cfg::R.lon; }
    if (la == 0 && lo == 0) return -1;
    return srv::distance_km(la, lo, st.lat, st.lon);
}
static const int AMS_LOIN_KM = 3500;            // beyond that, on shortwave by day, often noise: Best right away
static void ams_ecouter(int i)
{
    const ams::Station &st = ams::station(i);
    if (!(kw::etat() == kw::ACTIF && cfg::R.proto == cfg::KIWI)) { ams_meilleur(st); return; }   // no KiwiSDR: look for one
    {   // transmitter too far from the receiver listened to: look at once for a KiwiSDR near the transmitter
        int km = ams_km(st);
        if (km > AMS_LOIN_KM && ams::a_lantenne(st, plat_epoch())) {
            char m[80];
            snprintf(m, sizeof m, "%s est à %d km d'ici : recherche d'un récepteur proche…", st.nom, km);
            message(m);
            ams_meilleur(st);
            return;
        }
    }
    ams_regler(st);
    accorder(st.khz);
    aller(E_RADIO);
    char m[80];
    int av = ams::minutes_avant(st, plat_epoch());
    if (av) snprintf(m, sizeof m, "%s : hors antenne, reprise dans %d h %02d", st.nom, av / 60, av % 60);
    else snprintf(m, sizeof m, "%s · si rien ne s'entend : Meilleur dans la liste", st.nom);
    message(m);
}

static void ecran_ams()
{
    rect(0, 0, W, 240, FOND);
    uint32_t ep = plat_epoch();
    char hd[24] = "";
    if (ep) snprintf(hd, sizeof hd, "%02u:%02u UTC", (unsigned)(ep % 86400u / 3600u), (unsigned)(ep % 3600u / 60u));
    entete("Stations AM sûres", hd[0] ? hd : nullptr, TXT2);
    texte(8, 30, "Toucher : écouter (récepteur proche si besoin) · Meilleur : comparer", POLICE_11, TXT2);
    // first on the air and within range of the receiver listened to (from nearest to farthest), then on the air
    // but far (Best will be started), then off the air
    ams_n = 0;
    for (int pass = 0; pass < 3; pass++) {
        int deb = ams_n;
        for (int i = 0; i < ams::nb() && ams_n < 32; i++) {
            const ams::Station &s = ams::station(i);
            bool on = ams::a_lantenne(s, ep);
            int km = ams_km(s);
            bool loin = km > AMS_LOIN_KM;
            if ((pass == 0 && on && !loin) || (pass == 1 && on && loin) || (pass == 2 && !on)) ams_ordre[ams_n++] = i;
        }
        if (pass == 0) std::sort(ams_ordre + deb, ams_ordre + ams_n, [](int a, int b) { return ams_km(ams::station(a)) < ams_km(ams::station(b)); });
    }
    const int y0 = 46, h = 42, yb = 218;
    int max_dec = ams_n * h - (yb - y0);
    if (max_dec < 0) max_dec = 0;
    if (!tc_appui) { liste_dec += liste_v; liste_v *= 0.9f; if (fabsf(liste_v) < 0.3f) liste_v = 0; }
    if (liste_dec < 0) { liste_dec = 0; liste_v = 0; }
    if (liste_dec > max_dec) { liste_dec = (float)max_dec; liste_v = 0; }
    decoupe(0, y0, W, yb);
    bool ecoute = kw::etat() == kw::ACTIF && cfg::R.proto == cfg::KIWI && cfg::R.mode == cfg::AM;
    for (int k = 0; k < ams_n; k++) {
        int y = y0 + k * h - (int)liste_dec;
        if (y > yb || y + h < y0) continue;
        int i = ams_ordre[k];
        const ams::Station &st = ams::station(i);
        bool on = ams::a_lantenne(st, ep);
        bool loin = on && ams_km(st) > AMS_LOIN_KM;
        bool ici = ecoute && fabs(cfg::R.freq_khz - st.khz) < 0.6;
        bool ap = tc_appui && !tc_glisse && tc_z.id == B_AMS + k;
        rect_arrondi(4, y, W - 8, h - 4, 6, ap ? melange(PAN, TXT, 40) : PAN);
        if (ici) contour_arrondi(4, y, W - 8, h - 4, 6, 1, CYAN);
        disque(13, y + 12, 4, on ? (loin ? AMBRE : VERT) : LIGNE);
        char f[24];
        fmt_freq(f, sizeof f, st.khz, fmodf(st.khz, 1.0f) > 0.05f ? 1 : 0);
        texte(22, y + 3, f, POLICE_16, on ? AMBRE : TXT2);
        texte(22, y + 22, "kHz · AM", POLICE_11, TXT2);
        const int lc = W - 62 - 96 - 4;                 // text column, up to the button
        texte(96, y + 2, tronquer(st.nom, POLICE_13, lc), POLICE_13, on ? TXT : TXT2);
        char hr[32], l2[64], e[32];
        ams::horaire(st, hr, sizeof hr);
        int av = ams::minutes_avant(st, ep);
        if (on) snprintf(e, sizeof e, ici ? " · en écoute" : (loin ? " · loin : récepteur proche" : " · à l'antenne"));
        else snprintf(e, sizeof e, " · dans %d h %02d", av / 60, av % 60);
        snprintf(l2, sizeof l2, "%s · %s", st.pays, hr);
        int le = largeur_texte(e, POLICE_11);
        int l1 = texte(96, y + 17, tronquer(l2, POLICE_11, lc - le), POLICE_11, TXT2);
        texte(96 + l1, y + 17, e, POLICE_11, ici ? CYAN : (on && !loin ? VERT : AMBRE));
        texte(96, y + 28, tronquer(st.info, POLICE_11, lc), POLICE_11, melange(TXT2, FOND, 60));
        zone(4, y, W - 62, h - 4, B_AMS + k, Z_GLISSE);
        bool apm = tc_appui && tc_z.id == B_AMS_PRES + k;
        rect_arrondi(W - 60, y + 7, 54, 24, 5, apm ? melange(BTN, TXT, 60) : BTN);
        texte(W - 33, y + 12, "Meilleur", POLICE_11, CYAN, 255, CENTRE);
        zone(W - 62, y, 58, h - 4, B_AMS_PRES + k, Z_APPUI);
    }
    sans_decoupe();
    pied_liste(nullptr, 0, "Horaires vérifiés le 18/12/2026 (hiver 2026-27) · à revoir fin mars", 0);
}

// ============================ RELEASE NOTES ============================
// Settings > touch the version. List scrolled by finger (and by the rotary knob if there is one), the most recent
// at the top. Texts in notes_version.h (program memory: nothing in internal memory).
// Cuts a line at the last space that fits in lmax pixels; returns the number of bytes taken.
static int notes_couper(const char *s, int n, const PoliceAA &p, int lmax)
{
    int fin = 0, dernier_esp = -1, l = 0;
    for (int i = 0; i < n;) {
        int k = 1;                                      // length of the UTF-8 character
        while (i + k < n && (s[i + k] & 0xC0) == 0x80 && k < 4) k++;
        char c[5];
        memcpy(c, s + i, k);
        c[k] = 0;
        l += largeur_texte(c, p);                       // width character by character: a single pass
        if (l > lmax) break;
        if (s[i] == ' ') dernier_esp = i;
        i += k;
        fin = i;
    }
    if (fin >= n) return n;
    if (dernier_esp > 0) return dernier_esp + 1;
    return fin > 0 ? fin : n;
}

#include "ui_exploration.h"                     // Exploration navigation mode
#include "ui_accueil.h"                         // welcome screen at start-up

static void ecran_notes()
{
    rect(0, 0, W, 240, FOND);
    entete("Notes de version", KIWI_VERSION, TXT2);
    const int y0 = 28, yb = 218, x0 = 10, lmax = W - x0 - 16;
    if (!tc_appui) { liste_dec += liste_v; liste_v *= 0.9f; if (fabsf(liste_v) < 0.3f) liste_v = 0; }
    if (liste_dec < 0) { liste_dec = 0; liste_v = 0; }
    decoupe(0, y0, W, yb);
    int y = y0 + 4 - (int)liste_dec;
    for (int k = 0; k < NB_NOTES_VERSION; k++) {
        const NoteVersion &nv = NOTES_VERSION[k];
        if (y + 18 > y0 && y < yb) {
            int l = texte(x0, y, nv.version, POLICE_13, k == 0 ? CYAN : TXT);
            texte(x0 + l + 8, y + 2, nv.date, POLICE_11, TXT2);
        }
        y += 18;
        const char *p = nv.lignes;
        tr::brut++;                                    // the release notes are not translated
        while (*p) {
            const char *f = strchr(p, '\n');
            int n = f ? (int)(f - p) : (int)strlen(p);
            bool premier = true;
            while (n > 0) {
                int m = notes_couper(p, n, POLICE_11, lmax - 10);
                if (y + 14 > y0 && y < yb) {
                    if (premier) disque(x0 + 3, y + 6, 2, k == 0 ? CYAN : TXT2);
                    char b[160];
                    int c = m < (int)sizeof b - 1 ? m : (int)sizeof b - 1;
                    memcpy(b, p, c);
                    b[c] = 0;
                    texte(x0 + 10, y, b, POLICE_11, k == 0 ? TXT : TXT2);
                }
                y += 13;
                p += m; n -= m;
                premier = false;
            }
            if (f) p = f + 1; else break;
        }
        tr::brut--;
        y += 8;
    }
    sans_decoupe();
    int total = y + (int)liste_dec - y0;
    int max_dec = total - (yb - y0);
    if (max_dec < 0) max_dec = 0;
    if (liste_dec > max_dec) { liste_dec = (float)max_dec; liste_v = 0; }
    zone(0, y0, W, yb - y0, B_NOTES, Z_GLISSE);
    pied_liste(nullptr, 0, "Glisser pour faire défiler", 0);
}

static void ouvrir(int e)
{
    if (e != ecran) ecran_prec = ecran;
    aller(e);
    if (e == E_RECEPTEURS) {
        liste_dec = 0;
        liste_v = 0;
        liste_vhf = cfg::R.proto == cfg::OWRX;
        if (liste_proches) ouvrir_proches();
        if (srv::nb_publics() == 0 && srv::nb_perso() > 0) region = srv::PERSO;
        if (plat_wifi_etat() == WIFI_OK && !plat_liste_en_cours() && srv::age_liste_ms() > 15u * 60u * 1000u)
            plat_liste_telecharger();
        maj_vue();
    }
    if (e == E_FREQ) saisie[0] = 0;
    if (e == E_CANAUX) { liste_dec = 0; liste_v = 0; maj_vue_can(); }
    if (e == E_QUOI) {
        liste_dec = 0; liste_v = 0;
        if (ecran_prec != E_FREQ) {                     // category of the receiver listened to (except when back from the keypad)
            if (kw::etat() == kw::ACTIF && cfg::R.proto == cfg::OWRX) q_cat = cfg::R.freq_khz < 30000 ? quoi::OC : (cfg::R.freq_khz < 300000 ? quoi::VHF : quoi::UHF);
            else if (kw::etat() == kw::ACTIF) q_cat = quoi::OC;
        }
        q_maj();
    }
    if (e == E_FM_TROUVEES || e == E_AMS || e == E_NOTES) { liste_dec = 0; liste_v = 0; }
    if (e == E_FM_LISTE) {
        liste_dec = 0;
        liste_v = 0;
        if (!fml::nb() && plat_wifi_etat() == WIFI_OK && !plat_fm_liste_en_cours()) plat_fm_liste_telecharger();
        maj_vue_fm();
    }
}

static void retour()
{
    int e = ecran == E_MENU ? E_RADIO : (ecran_prec == ecran ? E_RADIO : ecran_prec);
    ecran_prec = E_RADIO;
    aller(e);
}

// ============================ Gestures ========================================
// KiwiSDR sound gain (0, +6, +12 dB), saved in NVS
static void regler_gain(int n)
{
    aud::gain_kiwi(n);
    uint8_t v = (uint8_t)(n + 1);                  // 0 = never saved
    plat_nvs_ecrire("gain_kiwi", &v, 1);
}

static void reglage_volume(int x)
{
    float t = (x - 86) / (float)CUR_L;
    int v = (int)lroundf((t < 0 ? 0 : (t > 1 ? 1 : t)) * 100);
    if (v != cfg::R.volume) { cfg::R.volume = (uint8_t)v; plat_volume(v); cfg::marquer(); }
}

static void fm_volume(int x)                    // volume slider of the frequency card of the FM screen
{
    float t = (x - (60 + 62)) / (float)(162 - 74);
    int v = (int)lroundf((t < 0 ? 0 : (t > 1 ? 1 : t)) * 100);
    if (v != cfg::R.volume) { cfg::R.volume = (uint8_t)v; plat_volume(v); cfg::marquer(); }
}

static void action(const Zone &z, int x, int y);

static bool cw_accrocher(double f_khz, double rayon_khz, bool annoncer);
static void presse(const Zone &z, int x, int y)
{
    if (z.id == B_BP_CURS) { bp_curseur(x); return; }
    if (z.id == B_BP_DECAL) { bp_decalage(x); return; }
    if (z.fl & Z_APPUI) { action(z, x, y); return; }      // immediate response
    if (z.id == B_CASCADE || z.id == B_SPEC || z.id == B_FREQ) { glisse_f0 = cfg::R.freq_khz; glisse_virt = 0; }
    if (z.id == B_VOL_BORD) { glisse_vol0 = cfg::R.volume; t_vol_bord = t_ms; }
    if (z.id == B_FM_FREQ) { fm::Info i; fm::info(&i); glisse_mhz = i.mhz; }
    if (z.id >= B_REG && z.id < B_REG + NB_R) reglage_curseur(z.id - B_REG, x);
}

static void glisse(const Zone &z, int x, int y, int dx, int dy)
{
    (void)y;
    if (z.id == B_EXP_VOLC) { exp_vol_x(x); return; }      // volume of the bubbles / light listening
    if (z.id == B_FM_VOL) {
        fm_volume(x);
    } else if (z.id == B_WR_VOL) {
        reglage_volume(86 + (x - (W - 70)) * CUR_L / 62);
    } else if (z.id == B_AUD_VOL) {
        reglage_volume(x);
    } else if (z.id == B_AUD_SEUIL) {
        reglage_seuil(x);
    } else if (z.id == B_BP_CURS) {
        bp_curseur(x);
    } else if (z.id == B_BP_DECAL) {
        bp_decalage(x);
    } else if (z.id == B_SEPAR) {                    // bar between spectrum and waterfall
        int h = y - Y_SPEC - H_BARRE / 2;
        if (h != H_SPEC) { radio_disposer(h); sep_modifie = true; }
    } else if (z.id == B_VOL_BORD) {
        int v = glisse_vol0 + (tc_y0 - y) * 100 / 110;     // 110 pixels = 0 to 100 %
        v = v < 0 ? 0 : (v > 100 ? 100 : v);
        if (v != cfg::R.volume) { cfg::R.volume = (uint8_t)v; plat_volume(v); cfg::marquer(); }
        t_vol_bord = t_ms;
    } else if (z.id == B_FREQ) {
        int pas = cfg::PAS_HZ[cfg::R.pas];
        int n = (x - tc_x0) / 10;                       // one step every 10 pixels
        accorder(arrondi_pas(glisse_f0, pas) + n * pas / 1000.0);
    } else if ((z.id >= B_TIR && z.id < B_TIR + 40) || (z.id >= B_FAVR && z.id < B_FAVR + 24)) {   // side menus
        tir_dec -= dy;
        tir_v = -(float)dy;
    } else if ((z.id == B_CASCADE || z.id == B_SPEC) && lp_on) {   // magnifier: the finger moves 8 times less
        lp_x += dx * S / 8.0f;
        if (lp_x < 1) lp_x = 1;
        if (lp_x > wf::L - 2) lp_x = wf::L - 2;
    } else if (z.id == B_ECHELLE) {                  // shift the spectrum scale
        ech_decal += dy * (ech_haut - ech_bas) / (H_SPEC > 10 ? H_SPEC : 10);
        if (ech_decal > 40) ech_decal = 40;
        if (ech_decal < -40) ech_decal = -40;
    } else if (z.id == B_CASCADE || z.id == B_SPEC) {
        // tuning by ear. The orange line follows the finger (same direction, no more "dragged map"); the waterfall
        // window stays fixed and is only re-centred near the edges. Like the tuning knob of a receiver
        // (VFO acceleration, reversed): slow finger = 4 times finer tuning, fast finger = 1 to 1.
        // During the gesture, the sound buffer is shortened (aud::accord): the tuning is heard almost at once.
        int ad = dx < 0 ? -dx : dx;
        float g = ad <= 1 ? 0.25f : (ad <= 3 ? 0.5f : 1.0f);
        glisse_virt += dx * g;
        double f = glisse_f0 + glisse_virt * kpl();
        float hz_pt = kpl() * 1000.0f * g;              // Hz per point at the current finger pace
        int p = hz_pt <= 60 ? 10 : (hz_pt <= 200 ? 50 : 100);
        aud::accord();
        accorder(arrondi_pas(f, p));
    } else if (z.id == B_FM_FREQ) {
        int n = (x - tc_x0) / 12;                       // 0.1 MHz every 12 pixels
        if (glisse_mhz > 0 && n) {
            float f = roundf(glisse_mhz * 10) / 10 + n * 0.1f;
            fm::accorder(f < 64 ? 64 : (f > 108 ? 108 : f));
        }
    } else if (z.id == B_CARTE) {
        carte_glisser(dx, dy);
    } else if ((z.id >= B_LISTE && z.id < B_LISTE + 40) || (z.id >= B_AMS && z.id < B_AMS + 24) || z.id == B_NOTES) {
        liste_dec -= dy;
        liste_v = -(float)dy;
    } else if (z.id == B_REG_LISTE) {
        reg_dec -= dy;
        reg_v = -(float)dy;
    } else if ((z.id >= B_FAV_LIGNE && z.id < B_FAV_LIGNE + MAX_FAV) || (z.id >= B_PRESET && z.id < B_PRESET + NB_PRESETS)) {
        fav_dec -= dy;
        fav_v = -(float)dy;
    } else if (z.id >= B_REG && z.id < B_REG + NB_R) {
        reglage_curseur(z.id - B_REG, x);
    } else if (z.id == B_DEC_SPECTRE) {
        dec::regler_tonalite(x * dec::hz_par_point() * dec::SP_N / (float)W);
    } else if (z.id == B_DEC_IMAGE) {
        dec::fax_decaler(-dx);
    } else if (z.id == B_DEC_LISTE) {                   // the finger goes down: move up towards the oldest
        ft8_defil_px -= dy;
        int k = (int)(ft8_defil_px / 15);
        if (k) { ft8_defil += k; ft8_defil_px -= k * 15; if (ft8_defil < 0) ft8_defil = 0; }
    }
}

static void appui_long(const Zone &z)
{
    if (exp_appui_long(z.id)) return;                   // station -> favori ; favori -> renommer
    if (z.id >= B_FM_PRE && z.id < B_FM_PRE + NB_FMPRE) { fmpre_enregistrer(z.id - B_FM_PRE); return; }
    // no more magnifier on long press (the user tunes by ear, the magnifier got in the way of the gesture)
    switch (z.id) {
    case B_FREQ: fav_ajouter(); break;
    case B_FAV: ouvrir(E_FAVORIS); break;
    case B_PHOTO: plat_capture_session(); message("Nouvelle session de copies d'écran"); break;
    case B_BP_ORIG: bp_origine(true); bp_popup_jusqua = t_ms + 5000; break;
    case B_OUBLIER_WIFI: message("WiFi oublié : redémarrage en point d'accès"); plat_wifi_oublier(); break;
    case B_TOUCHE + 11: saisie[0] = 0; break;
    case B_SAI_TOUCHE + 39: if (sai_etape == 2) { ed_vider(ed_sai); sai_maj = true; } break;      // long press on delete
    case B_RECH_TOUCHE + 39: if (rech_on) ed_vider(ed_rech); break;
    default:
        if (z.id >= B_FAV_LIGNE && z.id < B_FAV_LIGNE + MAX_FAV) {
            int i = z.id - B_FAV_LIGNE;
            if (i < nfav) {
                for (int k = i; k < nfav - 1; k++) favs[k] = favs[k + 1];
                nfav--;
                fav_sauver();
                message("Favori retiré");
            }
        } else if (z.id >= B_LISTE && z.id < B_LISTE + 40) {
            int i = premier_liste + z.id - B_LISTE;
            if (i < nvue && vue[i]->perso) {
                for (int k = 0; k < srv::nb_perso(); k++)
                    if (srv::perso(k) == vue[i]) { srv::retirer_perso(k); message("Récepteur perso retiré"); break; }
                maj_vue();
            }
        }
        break;
    }
}

static bool caler_pic(int xl);
static void action(const Zone &z, int x, int y)
{
    (void)y;
    int id = z.id;
    sai_x = x;
    if (sai_action(id)) return;                         // input window on top of everything
    if (exp_action(id, x, y)) return;                   // bubbles, light listening, mode choice
    if (acc_action(id)) return;                         // ecran d'accueil
    // side menus, quick favourites, FM presets, spectrum
    if (id == B_MENU_G) { tir_ouvrir(1); return; }
    if (id == B_MENU_C) { tir_ouvrir(2); return; }
    if (id == B_TIR_FOND || id == B_TIR_FERMER) { tiroir = 0; return; }
    if (id == B_FAVR_FOND) return;
    if (id >= B_TIR && id < B_TIR + 40) { tiroir_action(id - B_TIR); return; }
    if (id == B_DIAG_OUV) { ouvrir(E_DIAG); return; }
    if (id == B_NOTES_OUV) { ouvrir(E_NOTES); return; }   // Settings > touch the version
    if (id >= B_FAVR_ONG && id < B_FAVR_ONG + 3) { favr_ong = id - B_FAVR_ONG; tir_dec = 0; tir_v = 0; return; }
    if (id >= B_FAVR && id < B_FAVR + 24) { favr_rappeler(id - B_FAVR); return; }
    if (id >= B_FM_PRE && id < B_FM_PRE + NB_FMPRE) { fmpre_rappeler(id - B_FM_PRE); return; }
    if (id == B_DIAG_RAZ) { plat_memoire_raz(); mem_min_raz = 0xFFFFFFFF; message("Compteurs remis à zéro"); return; }
    if (id == B_FM_VOL) { fm_volume(x); return; }
    if (id >= B_FMR_RAIL && id < B_FMR_RAIL + 5) {     // FM screen rail
        static const int E[5] = { -1, E_WEBRADIO, E_FM_LISTE, -1, E_REGLAGES };
        int k = id - B_FMR_RAIL;
        if (k == 3) { favr_ong = 1; tir_ouvrir(3); return; }   // presets: quick favourites, FM tab
        if (E[k] >= 0) ouvrir(E[k]);
        return;
    }
    if (id >= B_FMR_WEBFAV && id < B_FMR_WEBFAV + 5) { int k = id - B_FMR_WEBFAV; if (k < wr::nb_favoris()) { fm::deconnecter(); wr::jouer(wr::favori(k)); } return; }
    if (id == B_FMR_AJOUT) { ouvrir(E_WEBRADIO); return; }
    if (id == B_FMR_PAGE) { ouvrir(E_WIFI); return; }
    if (id == B_FMR_SOURCE) { ouvrir(E_FM_LISTE); return; }
    if (id == B_FMR_JOUER) { if (fm::actif()) fm::deconnecter(); else ouvrir(E_FM_LISTE); return; }
    // search in the receivers
    if (ecran == E_RECEPTEURS && rech_on) {
        if (id == B_RETOUR) { rech_on = false; liste_dec = 0; return; }
        if (id == B_RECH_CHAMP) { if (rech_kb) ed_toucher(ed_rech, x); rech_kb = true; return; }
        if (id == B_RECH_GAUCHE) { ed_gauche(ed_rech); return; }
        if (id == B_RECH_DROITE) { ed_droite(ed_rech); return; }
        if (id == B_RECH_MASQUER) { rech_kb = false; return; }
        if (id == B_RECH_EFFACER) { ed_vider(ed_rech); rech_kb = true; return; }
        if (id == B_RECH_ESPACE) { if (ed_rech.cur > 0 && rech_txt[ed_rech.cur - 1] != ' ' && rech_txt[ed_rech.cur] != ' ') ed_inserer(ed_rech, ' '); return; }
        if (id == B_RECH_ADRESSE) { rech_connecter_adresse(); return; }
        if (id >= B_RECH_TOUCHE && id < B_RECH_TOUCHE + 40) { rech_touche(id - B_RECH_TOUCHE); return; }
        if (id >= B_LISTE && id < B_LISTE + 40) {
            int i = (int)(liste_dec / H_LIGNE) + id - B_LISTE;
            if (i >= rech_n || !rech_vue) return;
            const srv::Serveur *s = rech_vue[i];
            if (!s->perso && s->umax && s->users >= s->umax) { message("Ce récepteur est plein"); return; }
            connecter(s->hote, s->port, s->mdp, s->nom);
            rech_on = false;
            aller(E_RADIO);
            return;
        }
    }
    if (id == B_RECH_OUVRIR) { rech_ouvrir(); return; }
    if (id == B_LANG_FR || id == B_LANG_EN) { langue_choisir(id == B_LANG_EN); return; }
    // scan
    if (id == B_SCAN_RESTER) { scan_arreter("Scan arrêté : tu restes sur cette station"); return; }
    if (id == B_SCAN_PAUSEB) { sc_pause_i = (uint8_t)((sc_pause_i + 1) % 3); scan_options_sauver(); return; }
    if (id >= B_SCAN_PAUSE && id < B_SCAN_PAUSE + 3) { sc_pause_i = (uint8_t)(id - B_SCAN_PAUSE); scan_options_sauver(); return; }
    if (id >= B_SCAN_ZONE && id < B_SCAN_ZONE + 3) {
        sc_zone_mode = (uint8_t)(id - B_SCAN_ZONE);
        if (sc_zone_mode == 2 && !(sc_bmin > 0 && sc_bmax > sc_bmin + 1)) message("Règle d'abord MIN et MAX (ligne suivante)");
        scan_options_sauver();
        return;
    }
    if (id == B_SCAN_MIN || id == B_SCAN_MAX) {
        float f = (float)cfg::R.freq_khz;
        if (id == B_SCAN_MIN) sc_bmin = f; else sc_bmax = f;
        if (sc_bmin > 0 && sc_bmax > 0 && sc_bmin > sc_bmax) { float t = sc_bmin; sc_bmin = sc_bmax; sc_bmax = t; }
        if (sc_bmin > 0 && sc_bmax > sc_bmin + 1) sc_zone_mode = 2;
        scan_options_sauver();
        char m[64], a[20];
        fmt_freq_u(a, sizeof a, f);
        snprintf(m, sizeof m, "%s du scan : %s", id == B_SCAN_MIN ? "MIN" : "MAX", a);
        message(m);
        return;
    }
    if (id == B_SCAN_BRAZ) { sc_bmin = sc_bmax = 0; if (sc_zone_mode == 2) sc_zone_mode = 0; scan_options_sauver(); message("Bornes du scan effacées"); return; }
    switch (id) {
    case B_RETOUR: retour(); return;
    case B_PHOTO: plat_capture_demander("ecran"); return;
    case B_MENU: panneau_audio = false; ouvrir(E_MENU); return;
    case B_MOINS: if (ecran == E_FM) fm_pas(-1); else pas_freq(-1); return;
    case B_PLUS: if (ecran == E_FM) fm_pas(+1); else pas_freq(+1); return;
    case B_FM_SERVEURS: case B_FM_CHOISIR: ouvrir(E_FM_LISTE); return;
    case B_FM_ARRET: fm::deconnecter(); return;
    case B_FM_MEILLEUR: fb_lancer(); return;
    case B_FM_WEB: ouvrir(E_WEBRADIO); return;
    case B_WR_FM: ouvrir(ecran == E_WEBRADIO ? E_FM_LISTE : E_FM); return;
    case B_WR_STOP: wr_arreter(); return;
    case B_WR_FAV: wr::basculer_favori(wr::en_cours()); return;
    case B_WR_VOL: reglage_volume(86 + (x - (W - 70)) * CUR_L / 62); return;
    case B_MODE: changer_mode(cfg::R.mode + 1); return;
    case B_BANDE: case B_FREQ: ouvrir(E_FREQ); return;
    case B_FAV: fav_basculer(); return;
    case B_AUDIO: panneau_audio = !panneau_audio; return;
    case B_AUD_FOND: return;
    case B_AUD_VOL: reglage_volume(x); return;
    case B_AUD_SEUIL: reglage_seuil(x); return;
    case B_AUD_NOTCH: cfg::R.notch = !cfg::R.notch; cfg::marquer(); kw::regler_bruit(); return;
    case B_AUD_NB: cfg::R.nb = (uint8_t)((cfg::R.nb + 1) % 4); cfg::marquer(); kw::regler_bruit(); return;   // off, low, medium, high
    case B_AUD_GAIN: regler_gain((aud::gain_kiwi() + 1) % 3); return;
    case B_PROCHE: {                                   // free receiver nearest to me (except the one that failed)
        uint16_t km = 0;
        if (cfg::R.proto == cfg::OWRX) {               // the nearest VHF/UHF receiver, other than this one
            static const owl::RecepteurVHF **v = (const owl::RecepteurVHF **)plat_malloc_ps(sizeof(void *) * owl::MAX_VHF);
            if (!v) return;
            int n = owl::chercher("", v, owl::MAX_VHF);
            for (int i = 0; i < n; i++)
                if (!strstr(v[i]->url, cfg::R.hote)) { connecter_url(v[i]->url, v[i]->nom); return; }
            message("Liste VHF/UHF vide : ouvre Récepteurs");
            return;
        }
        { kw::Etat e = kw::etat(); if (e == kw::OCCUPE || e == kw::REFUS || e == kw::PANNE) rp_noter_echec(cfg::R.hote); }
        const srv::Serveur *r = srv::plus_proche_libre(cfg::R.lat, cfg::R.lon, &km, cfg::R.hote, rp_a_echoue);
        if (!r) { message("Liste des récepteurs vide : ouvre Récepteurs"); return; }
        connecter(r->hote, r->port, "", r->nom);
        return;
    }
    case B_PAS: cfg::R.pas = (uint8_t)((cfg::R.pas + 1) % cfg::NB_PAS); cfg::marquer(); return;
    case B_ZOOM_M: zoom(-1); return;
    case B_ZOOM_P: zoom(+1); return;
    case B_CASCADE: case B_SPEC: {
        // double touch = x4 zoom centred on the touched place; audio magnifier: lock on a line
        static uint32_t t_clic = 0;
        static int x_clic = -100;
        bool double_t = t_clic && t_ms - t_clic < 400 && abs(x - x_clic) < 20;
        t_clic = double_t ? 0 : t_ms;
        x_clic = x;
        if (double_t) { accorder(arrondi_pas(f_de_xl((float)x), 10)); zoom(+2); return; }
        if (id == B_SPEC && ovue.vue == 5) { loupe_audio_caler(x); return; }
        if (cfg::R.mode == cfg::CW) {                   // in CW: lock on the trace nearest to the finger
            double r = 6 * kpl();
            if (r < 0.15) r = 0.15;
            if (cw_accrocher(f_de_xl((float)x), r, false)) return;
        }
        // lock on the peak (always when touching the spectrum; on the waterfall if the option is chosen)
        if ((id == B_SPEC || ospec.calage) && caler_pic(x)) return;
        accorder(arrondi_pas(f_de_xl((float)x), cfg::PAS_HZ[cfg::R.pas]));
        return;
    }
    case B_VUE: ovue.vue = (uint8_t)((ovue.vue + 1) % NB_VUES); ovue_sauver(); { char t[48]; snprintf(t, sizeof t, "Vue du spectre : %s", VUE_NOMS[ovue.vue]); message(t); } return;
    case B_ECHELLE: ech_decal = 0; return;
    case B_VOLUME:
        if (cfg::R.volume) { vol_avant_muet = cfg::R.volume; cfg::R.volume = 0; }
        else cfg::R.volume = (uint8_t)(vol_avant_muet ? vol_avant_muet : 50);
        plat_volume(cfg::R.volume);
        cfg::marquer();
        return;
    case B_SERVEUR:
        if (kw::etat() == kw::ACTIF || !cfg::R.hote[0]) ouvrir(E_RECEPTEURS);
        else reconnecter();
        return;
    case B_CHOISIR: ouvrir(E_RECEPTEURS); return;
    case B_REESSAYER: reconnecter(); return;
    case B_ACTUALISER:
        if (ecran == E_FM_LISTE) {
            if (plat_wifi_etat() != WIFI_OK) message("Pas de connexion Internet");
            else if (!plat_fm_liste_en_cours()) plat_fm_liste_telecharger();
            return;
        }
        if (plat_wifi_etat() != WIFI_OK) message("Pas de connexion Internet");
        else if (ecran == E_RECEPTEURS && liste_proches) {
            if (!plat_liste_en_cours()) plat_liste_telecharger();
            if (!plat_vhf_liste_en_cours()) plat_vhf_liste_telecharger();
            if (!plat_fm_liste_en_cours()) plat_fm_liste_telecharger();
        }
        else if (ecran == E_RECEPTEURS && liste_vhf) { if (!plat_vhf_liste_en_cours()) plat_vhf_liste_telecharger(); }
        else if (!plat_liste_en_cours()) plat_liste_telecharger();
        return;
    case B_DEC_EFFACER: if (dec::choisi() == dec::FAX) dec::caler(); else if (dec::choisi() == dec::FT8) { f8::effacer(); ft8_defil = 0; } else dec::effacer(); return;
    case B_DEC_CARTE:
        carte_vhf = false; carte_k = nullptr; carte_v = nullptr; carte_ft8 = true;
        if (!carte_placee) { carte_placee = true; carte_clon = cfg::R.lon; carte_clat = cfg::R.lat; }
        carte_niv = 0;
        ouvrir(E_CARTE);
        return;
    case B_DEC_CALER: dec::caler(); return;
    case B_DEC_INV: dec::inverser(); return;
    case B_DEC_SAUVER: mot::sauver_decodage(); return;
    case B_DEC_INFO1: if (dec::choisi() == dec::RTTY) dec::vitesse_suivante(); else if (dec::choisi() == dec::FT8) ft8_bande_suivante(); return;
    case B_DEC_INFO2: if (dec::choisi() == dec::RTTY) dec::shift_suivant(); return;
    case B_DEC_SPECTRE: dec::regler_tonalite(x * dec::hz_par_point() * dec::SP_N / (float)W); return;
    }
    if (id >= B_ETIQ && id < B_ETIQ + kw::MAX_MARQUEURS) {
        int i = id - B_ETIQ;
        if (i < nmk) {
            cfg::R.mode = mk[i].mode;
            cfg::R.pas = (uint8_t)cfg::pas_par_defaut(cfg::R.mode, cfg::R.freq_khz);
            accorder(mk[i].khz);
            char m[64];
            snprintf(m, sizeof m, "%s", mk[i].nom);
            message(m);
        }
        return;
    }
    if (id >= B_PRESET && id < B_PRESET + NB_PRESETS) { rappeler_preset(id - B_PRESET); return; }
    if (id >= B_AUD_AGC && id < B_AUD_AGC + 4) { cfg::R.agc = (uint8_t)(id - B_AUD_AGC); cfg::marquer(); kw::regler_agc(); return; }
    if (id >= B_AUD_NR && id < B_AUD_NR + 3) { cfg::R.nr = (uint8_t)(id - B_AUD_NR); cfg::marquer(); kw::regler_bruit(); return; }
    if (id >= B_TUILE && id < B_TUILE + 9) {
        static const int E[9] = { E_RADIO, E_RECEPTEURS, E_QUOI, E_FAVORIS, E_DECODEURS, -1, E_REGLAGES, E_WIFI, E_FM };
        int i = id - B_TUILE;
        if (i == 8 && wr::actif() && !fm::actif()) { ouvrir(E_WEBRADIO); return; }
        if (i == 5) {
            if (!mot::enregistre() && kw::etat() != kw::ACTIF) message("Connecte-toi d'abord à un récepteur");
            else mot::enregistrer(!mot::enregistre());
        } else {
            ouvrir(E[i]);
        }
        return;
    }
    if (id >= B_REGION && id < B_REGION + (int)srv::NB_REGIONS) {
        region = id - B_REGION;
        liste_dec = 0;
        liste_v = 0;
        maj_vue();
        return;
    }
    if (id >= B_WR_RAPIDE && id < B_WR_RAPIDE + wr::NB_RAPIDES) { wr_choisir_rapide(id - B_WR_RAPIDE); return; }
    if (id >= B_WR_ETOILE && id < B_WR_ETOILE + 10) { int i = premier_liste + id - B_WR_ETOILE; if (i < wr_nb()) { wr::Station s = wr_st(i); wr::basculer_favori(s); } return; }
    if (id >= B_LISTE && id < B_LISTE + 40 && ecran == E_WEBRADIO) {
        int i = premier_liste + id - B_LISTE;
        if (i < wr_nb()) { wr::Station s = wr_st(i); wr_jouer(s); }
        return;
    }
    if (id >= B_LISTE && id < B_LISTE + 40 && ecran == E_FM_LISTE) {
        int i = premier_liste + id - B_LISTE;
        if (i >= nvue_fm) return;
        const fml::ServeurFM *s = vue_fm[i];
        if (s->etat == 0) message("Serveur hors ligne : nouvel essai quand même");
        else if (s->etat == 2) message("Serveur verrouillé : écoute seule");
        kw::deconnecter();
        fm::connecter(s->url, s->nom);
        aller(E_FM);
        return;
    }
    if (id >= B_LISTE && id < B_LISTE + 40 && ecran == E_CANAUX) {
        int i = premier_liste + id - B_LISTE;
        if (v_can != vhf::version()) { maj_vue_can(); return; }      // list rebuilt in the meantime: do not tune at random
        if (i < nvue_can) regler_canal(vue_can[i]->khz, vue_can[i]->mode);
        return;
    }
    if (id >= B_CAN_CAT && id < B_CAN_CAT + 5) { can_cat = id - B_CAN_CAT; liste_dec = 0; liste_v = 0; maj_vue_can(); return; }
    if (id == B_CANAUX) { ouvrir(E_CANAUX); return; }
    if (id == B_QUOI) { ouvrir(E_QUOI); return; }
    if (id == B_CARTE_OUVRIR) {
        carte_vhf = liste_vhf && !liste_proches; carte_k = nullptr; carte_v = nullptr; carte_ft8 = false;
        if (!carte_placee) { carte_placee = true; carte_clon = cfg::R.lon; carte_clat = cfg::R.lat; carte_niv = 0; }   // the zoom starts from my place
        ouvrir(E_CARTE);
        return;
    }
    if (id == B_CARTE) { carte_toucher(x, y); return; }
    if (id == B_CARTE_KIWI || id == B_CARTE_VHF) {
        carte_vhf = id == B_CARTE_VHF; carte_k = nullptr; carte_v = nullptr;
        if (carte_vhf && !owl::nb() && plat_wifi_etat() == WIFI_OK && !plat_vhf_liste_en_cours()) plat_vhf_liste_telecharger();
        return;
    }
    if (id == B_CARTE_MONDE) { carte_niv = 0; return; }
    if (id == B_CARTE_PLUS) { carte_zoomer(1); return; }
    if (id == B_CARTE_MOINS) { carte_zoomer(-1); return; }
    if (id == B_CARTE_ECOUTER) { carte_ecouter(); return; }
    if (id == B_MEILLEUR) { if (ecran != E_RADIO) aller(E_RADIO); mr_lancer(); return; }
    if (id >= B_AMS && id < B_AMS + 24) { if (id - B_AMS < ams_n) ams_ecouter(ams_ordre[id - B_AMS]); return; }
    if (id >= B_AMS_PRES && id < B_AMS_PRES + 24) { if (id - B_AMS_PRES < ams_n) ams_meilleur(ams::station(ams_ordre[id - B_AMS_PRES])); return; }
    if (id == B_AM_AUTO) { rx_suivant(); return; }
    if (id == B_DSP_SUIV) { dsp_suivant(); return; }
    if (id >= B_Q_CAT && id < B_Q_CAT + 4) {
        if (qm_phase) q_mesure_fin(nullptr);
        q_cat = id - B_Q_CAT; liste_dec = 0; liste_v = 0; q_maj();
        return;
    }
    if (id == B_Q_MESURER) { q_mesurer(); return; }
    if (id == B_Q_RECEPTEURS) {                         // the receiver list that suits the category
        bool vhf_voulu = q_cat == quoi::VHF || q_cat == quoi::UHF;
        ouvrir(E_RECEPTEURS);
        liste_proches = q_cat == quoi::TOUT;
        if (liste_proches) ouvrir_proches();
        else {
            liste_vhf = vhf_voulu;
            maj_vue();
            if (liste_vhf && !owl::nb() && plat_wifi_etat() == WIFI_OK && !plat_vhf_liste_en_cours()) plat_vhf_liste_telecharger();
        }
        return;
    }
    if (id >= B_LISTE && id < B_LISTE + 40 && ecran == E_QUOI) { q_ecouter(premier_liste + id - B_LISTE); return; }
    if (id == B_CAN_ICI) { can_ici = !can_ici; liste_dec = 0; liste_v = 0; maj_vue_can(); return; }
    if (id == B_FMSCAN_BAS || id == B_FMSCAN_HAUT) { fs_appui(id == B_FMSCAN_HAUT ? 1 : -1); return; }
    if (id == B_FM_TROUVEES) { ouvrir(E_FM_TROUVEES); return; }
    if (id == B_FMT_EFFACER) { nfmt = 0; return; }
    if (id >= B_LISTE && id < B_LISTE + 40 && ecran == E_FM_TROUVEES) {
        int i = premier_liste + id - B_LISTE;
        if (i < nfmt) { fm::accorder(fmt[i].mhz); aller(E_FM); }
        return;
    }
    if (id == B_CAN_SCAN) {
        if (sc_liste) scan_arreter();
        else { scan_liste_lancer(cats_de(can_cat)); if (sc_liste) aller(E_RADIO); }
        return;
    }
    if (id >= B_LISTE && id < B_LISTE + 40 && liste_vhf && !liste_proches && ecran == E_RECEPTEURS) {
        int i = premier_liste + id - B_LISTE;
        if (i >= nvue_vhf) return;
        if (connecter_url(vue_vhf[i]->url, vue_vhf[i]->nom)) aller(E_RADIO);
        return;
    }
    if (id == B_BP) { if (ecran == E_RADIO && !bp_popup_jusqua) bp_popup_jusqua = t_ms + 5000; else if (bp_popup_jusqua) bp_popup_jusqua = t_ms + 5000; return; }
    if (id == B_BP_ORIG) { bp_origine(false); bp_popup_jusqua = t_ms + 5000; return; }
    if (id >= B_BP_PRE0 && id <= B_BP_PRE2) { bp_regler(bp_rapides(cfg::R.mode)[id - B_BP_PRE0]); bp_popup_jusqua = t_ms + 5000; return; }
    if (id == B_LISTE_PROCHES) { ouvrir_proches(); return; }
    if (id == B_LOCALISER) {
        if (plat_wifi_etat() != WIFI_OK) message("Pas de connexion Internet");
        else if (!geo::en_cours()) geo::localiser();
        return;
    }
    if (id >= B_LISTE && id < B_LISTE + 40 && ecran == E_RECEPTEURS && liste_proches) {
        int i = premier_liste + id - B_LISTE;
        if (i >= nproches || proches[i].type == 0) return;
        const LigneProche &l = proches[i];
        if (l.type == 1) { const srv::Serveur *r = (const srv::Serveur *)l.p; connecter(r->hote, r->port, r->mdp, r->nom); aller(E_RADIO); }
        else if (l.type == 2) { const owl::RecepteurVHF *r = (const owl::RecepteurVHF *)l.p; if (connecter_url(r->url, r->nom)) aller(E_RADIO); }
        else { const fml::ServeurFM *r = (const fml::ServeurFM *)l.p; kw::deconnecter(); fm::connecter(r->url, r->nom); aller(E_FM); }
        return;
    }
    if (id == B_LISTE_HF || id == B_LISTE_VHF) {
        liste_proches = false;
        liste_vhf = id == B_LISTE_VHF;
        liste_dec = 0;
        liste_v = 0;
        maj_vue();
        if (liste_vhf && !owl::nb() && plat_wifi_etat() == WIFI_OK && !plat_vhf_liste_en_cours()) plat_vhf_liste_telecharger();
        return;
    }
    if (id >= B_LISTE && id < B_LISTE + 40) {
        int i = premier_liste + id - B_LISTE;
        if (i >= nvue) return;
        const srv::Serveur *s = vue[i];
        if (!s->perso && s->umax && s->users >= s->umax) { message("Ce récepteur est plein"); return; }
        connecter(s->hote, s->port, s->mdp, s->nom);
        aller(E_RADIO);
        return;
    }
    if (id >= B_TOUCHE && id < B_TOUCHE + 13) { touche_pave(id - B_TOUCHE); return; }
    if (id >= B_BANDE_RAC && id < B_BANDE_RAC + 12 && cfg::R.proto == cfg::OWRX) {
        int k = id - B_BANDE_RAC;
        if (nprofs > 10 && k == 9) { page_profils = (page_profils + 1) % ((nprofs + 8) / 9); return; }
        int i = page_profils * 9 + k;
        if (i < nprofs) {
            kw::choisir_profil(profs[i].id);
            char m[64];
            snprintf(m, sizeof m, "Bande %s (aussi pour les autres auditeurs)", profs[i].nom);
            message(m);
            aller(E_RADIO);
        }
        return;
    }
    if (id >= B_BANDE_RAC && id < B_BANDE_RAC + 12) {
        const Raccourci &r = RACC[id - B_BANDE_RAC];
        uint8_t md = (uint8_t)r.mode;
        double fr = mem_rappel(r.f, 0, 1e9, &md);          // the last frequency listened to in this band
        cfg::R.mode = md;
        accorder(fr);
        saisie[0] = 0;
        aller(E_RADIO);
        return;
    }
    if (id >= B_ONGLET && id < B_ONGLET + dec::NB) { choisir_decodeur(id - B_ONGLET); return; }   // FT8 included
    if (id >= B_FAV_LIGNE && id < B_FAV_LIGNE + MAX_FAV) { ouvrir_favori(id - B_FAV_LIGNE); return; }
    // settings
    if (id == B_REG + R_ADPCM) { cfg::R.adpcm = !cfg::R.adpcm; cfg::marquer(); kw::regler_compression(); return; }
    if (id == B_REG + R_AMPLI) { cfg::R.ampli_bas = !cfg::R.ampli_bas; cfg::marquer(); plat_ampli(cfg::R.ampli_bas); return; }
    if (id == B_REG + R_ETALONNER || id == B_REG + R_SD) {
        int r = id - B_REG;
        if (a_confirmer != r || t_ms - t_confirme > 3000) { a_confirmer = r; t_confirme = t_ms; return; }
        a_confirmer = -1;
        if (r == R_ETALONNER) { plat_etalonner(); return; }
        if (mot::enregistre()) { message("Arrête d'abord l'enregistrement"); return; }
        message(plat_sd_formater() ? "Carte SD formatée (FAT32)" : "Échec du formatage : vérifie la carte");
        return;
    }
    if (id == B_SD_RELIRE) {
        if (mot::enregistre()) { message("Arrête d'abord l'enregistrement"); return; }
        message(plat_sd_relire() ? "Carte SD lue" : "Pas de carte SD : vérifie qu'elle est en FAT32");
        return;
    }
    if (id >= B_REG + 50 && id < B_REG + 54) { cfg::R.etiquettes = (uint8_t)(id - B_REG - 50); cfg::marquer(); kw::regler_etiquettes(); return; }
    if (id == B_REG + R_SUIVRE) { suivre_web(!s_suivre_web); return; }
    if (id >= B_SQUELCH && id < B_SQUELCH + 4) { regler_option("sq", id - B_SQUELCH); return; }
    if (id >= B_NUIT && id < B_NUIT + 4) { regler_option("nuit", id - B_NUIT); return; }
    if (id == B_OPT_CWTXT) { regler_option("cwtxt", opt2.sans_cw ? 1 : 0); return; }
    if (id == B_OPT_MONITEUR) { moniteur_regler(!s_moniteur); return; }
    if (id == B_TEST_WIFI) { test_wifi(); return; }
    if (id == B_TEST_LIAISON) { test_liaison(); return; }
    if (id == B_CW_BANDEAU) { ouvrir(E_DECODEURS); return; }
    if (id == B_SMETRE) { if (ecran == E_RADIO) sig_affiche = !sig_affiche; return; }
    if (id == B_OPT_SAM) { regler_option("sam", opt.sam ? 0 : 1); return; }
    if (id >= B_SAM_SEG && id < B_SAM_SEG + 4) { regler_option("sam", id - B_SAM_SEG); return; }
    if (id == B_OPT_REPRISE) { regler_option("reprise", !opt.reprise); return; }
    if (id == B_OPT_VOX) { regler_option("vox", !opt.vox); return; }
    if (id == B_FAV_SCAN) {
        if (sc_liste) scan_arreter();
        else { scan_favoris_lancer(); if (sc_liste) aller(E_RADIO); }
        return;
    }
    if (id >= B_SCAN_SENS && id < B_SCAN_SENS + 3) { scan_sensibilite(id - B_SCAN_SENS); return; }
    if (id >= B_MOL_REG && id < B_MOL_REG + 3) {
        mol_reglage = id - B_MOL_REG;
        uint8_t b = (uint8_t)(mol_reglage + 1);
        plat_nvs_ecrire("molette", &b, 1);
        return;
    }
    if (id == B_SCAN_BAS || id == B_SCAN_HAUT) { scan_appui(id == B_SCAN_HAUT ? 1 : -1); return; }
    if (id == B_REG + R_LIMITEUR) { cfg::R.limiteur = !cfg::R.limiteur; cfg::marquer(); aud::limiteur(cfg::R.limiteur); return; }
    if (id >= B_REG + 26 && id < B_REG + 30) { cfg::R.wf_vitesse = (uint8_t)(id - B_REG - 26 + 1); cfg::marquer(); kw::regler_cascade(); return; }
    if (id >= B_REG + 30 && id < B_REG + 34) { cfg::R.agc = (uint8_t)(id - B_REG - 30); cfg::marquer(); kw::regler_agc(); return; }
    if (id >= B_REG + 40 && id < B_REG + 44) { cfg::R.palette = (uint8_t)(id - B_REG - 40); cfg::marquer(); wf::palette(cfg::R.palette); return; }
}

static void clic(const Zone &z, int x, int y)
{
    if (!(z.fl & Z_APPUI)) action(z, x, y);          // the "on press" zones have already acted
}

static int tc_manque = 0;

// ============================ KY-040 rotary knob ============================
// When the knob is turned, a thin strip appears at the bottom of the waterfall (the centre stays visible):
//  - frequency: a line goes from the middle towards + or -, further the faster it is turned, with the jump;
//  - volume, bandwidth: a gauge with the value.
// It disappears 1.2 s after the last step. (Up to v0.13, it was a large round wheel in the middle of the screen.)
static uint32_t mol_jusqua = 0, mol_t_cran = 0;
static float mol_rythme = 0;                            // steps per second (smoothed)
static int mol_mode = 0;                                // the knob sets: 0 the frequency, 1 the volume, 2 the bandwidth
#define mol_volume (mol_mode == 1)
static char mol_l1[24] = "", mol_l2[24] = "";
static int mol_sens = 0;                                // last direction turned (+1 / -1), 0: mode announcement
static float mol_jauge = -1;                            // 0..1: gauge (volume, bandwidth); -1: frequency
static const uint32_t MOL_DUREE_MS = 1200;

// ============================ CW LOCK ===================================
// Tunes the radio to the strongest Morse station near a frequency: the spectrum peak (waterfall),
// refined between two points; it needs at least 6 dB above the noise. In CW, the displayed frequency is
// the station's: the note heard is then 500 Hz, where the decoder expects it.
static bool cw_accrocher(double f_khz, double rayon_khz, bool annoncer)
{
    if (kw::etat() != kw::ACTIF || kw::cascade_largeur_khz() <= 0) return false;
    const float *sp = wf::spectre();
    int x0 = (int)floorf(x_de_f(f_khz - rayon_khz)), x1 = (int)ceilf(x_de_f(f_khz + rayon_khz));
    if (x0 < 1) x0 = 1;
    if (x1 > wf::L - 2) x1 = wf::L - 2;
    if (x1 < x0) return false;
    int xp = x0;
    for (int x = x0; x <= x1; x++) if (sp[x] > sp[xp]) xp = x;
    // noise: median of the screen
    static PS_TAB(uint16_t, hist, [400]);
    memset(hist, 0, sizeof hist);
    float mn = 1e9f;
    for (int x = 0; x < wf::L; x++) if (sp[x] < mn) mn = sp[x];
    for (int x = 0; x < wf::L; x++) { int k = (int)((sp[x] - mn) * 2); hist[k < 0 ? 0 : (k > 399 ? 399 : k)]++; }
    int c = 0, k = 0;
    for (; k < 400; k++) { c += hist[k]; if (c >= wf::L / 2) break; }
    float bruit = mn + k * 0.5f;
    if (sp[xp] - bruit < 6) {
        if (annoncer) message("Pas de station morse assez forte ici");
        return false;
    }
    float a = sp[xp - 1], b = sp[xp], cc = sp[xp + 1], den = a - 2 * b + cc;
    float d = den < -1e-3f ? 0.5f * (a - cc) / den : 0;                 // top of the parabola
    if (d > 0.5f) d = 0.5f;
    if (d < -0.5f) d = -0.5f;
    double f = f_de_x(xp + d);
    f = floor(f * 100 + 0.5) / 100;                                    // to 10 Hz
    accorder(f);
    if (dec::choisi() == dec::CW) dec::caler();                        // the decoder realigns its note
    mol_jusqua = t_ms + 1800; mol_sens = 0; mol_jauge = -1;
    char h[24];
    snprintf(h, sizeof h, "%.2f kHz", f);
    for (char *p = h; *p; p++) if (*p == '.') *p = ',';
    snprintf(mol_l1, sizeof mol_l1, "Accroché %s", h);
    snprintf(mol_l2, sizeof mol_l2, "+%.0f dB sur le bruit", sp[xp] - bruit);
    return true;
}

// in FT8, the noise reduction, the notch and the noise blanker distort the signals
// (the notch can erase a station): off while FT8 decodes, restored as they were afterwards
static void ft8_tic()
{
    static bool coupe = false;
    static uint8_t nr = 0, notch = 0, nb = 0;
    bool f = f8::actif();
    if (f && !coupe) {
        coupe = true;
        nr = cfg::R.nr; notch = cfg::R.notch; nb = cfg::R.nb;
        if (nr || notch || nb) {
            cfg::R.nr = 0; cfg::R.notch = 0; cfg::R.nb = 0;
            kw::regler_bruit();
            message("FT8 : filtres audio coupés");
        }
    } else if (!f && coupe) {
        coupe = false;
        if (nr || notch || nb) {
            cfg::R.nr = nr; cfg::R.notch = notch; cfg::R.nb = nb;
            kw::regler_bruit();
        }
    }
}

// in CW, the notch would erase the Morse note: off in CW, restored when leaving this mode
static void cw_tic()
{
    static int mode_prec = -1;
    static bool notch_coupe = false;
    if (cfg::R.mode == mode_prec) return;
    if (cfg::R.mode == cfg::CW && cfg::R.notch) { cfg::R.notch = 0; notch_coupe = true; kw::regler_bruit(); message("Anti-sifflement coupé en CW"); }
    else if (cfg::R.mode != cfg::CW && notch_coupe) { notch_coupe = false; cfg::R.notch = 1; kw::regler_bruit(); }
    mode_prec = cfg::R.mode;
}

// ============================ ROTARY KNOB CONTROL ====================
// Everywhere (except tuning on the Radio screen and zooming the map): turning moves a frame over the touch
// zones of the screen, in reading order; a short press acts like a finger; a long press goes back.
// On a slider, the press enters the setting (orange frame): turning changes the value, a press confirms.
// Lists scroll to keep the chosen line visible.
static bool nav_on = false, nav_regle = false, nav_synth = false;
static int nav_ecran = -1, nav_fx = 0, nav_fy = 0;
static uint32_t t_nav = 0;
static struct { bool actif; float dec0; int id; } nav_att = { false, 0, -1 };
static const int MOL_BOUTONS = 3;               // knob mode on the Radio and FM screens: go through the buttons

static float *nav_defil()                       // the scroll value of the screen (nullptr: no list)
{
    switch (ecran) {
    case E_REGLAGES: reg_v = 0; return &reg_dec;
    case E_FAVORIS: fav_v = 0; return &fav_dec;
    case E_RECEPTEURS: case E_FM_LISTE: case E_WEBRADIO: case E_CANAUX: case E_FM_TROUVEES: case E_QUOI: case E_NOTES: liste_v = 0; return &liste_dec;
    default: return nullptr;
    }
}
static bool nav_exclue(int i)
{
    const Zone &z = zs_prec[i];
    switch (z.id) {
    case B_CASCADE: case B_SPEC: case B_SEPAR: case B_ECHELLE: case B_VOL_BORD: case B_CARTE: case B_DEC_LISTE: case B_DEC_SPECTRE: case B_DEC_IMAGE: case B_REG_LISTE: case B_BP:
        return true;
    }
    if ((int)z.l * z.h > W * H / 3) return true;
    for (int k = 0; k < nz_prec; k++) {          // a background that contains other zones (panel, settings line...)
        if (k == i) continue;
        const Zone &o = zs_prec[k];
        if (o.x >= z.x && o.y >= z.y && o.x + o.l <= z.x + z.l && o.y + o.h <= z.y + z.h && (o.l < z.l || o.h < z.h)) return true;
    }
    return false;
}
static int nav_ordre(int *ord)                  // zones to go through, in reading order
{
    int n = 0;
    for (int i = 0; i < nz_prec && n < 96; i++) {
        if (nav_exclue(i)) continue;
        bool double_ = false;                    // same id already seen (zone drawn twice)
        for (int k = 0; k < n && !double_; k++) double_ = zs_prec[ord[k]].id == zs_prec[i].id;
        if (!double_) ord[n++] = i;
    }
    for (int a = 1; a < n; a++)
        for (int b = a; b > 0; b--) {
            const Zone &p = zs_prec[ord[b - 1]], &q = zs_prec[ord[b]];
            int cp = p.y + p.h / 2, cq = q.y + q.h / 2, tol = (p.h < q.h ? p.h : q.h) / 2;
            bool apres = abs(cp - cq) <= tol ? p.x > q.x : cp > cq;
            if (!apres) break;
            int t = ord[b]; ord[b] = ord[b - 1]; ord[b - 1] = t;
        }
    return n;
}
static int nav_courant(const int *ord, int n)
{
    int best = -1;
    long db = 1L << 30;
    for (int k = 0; k < n; k++) {
        const Zone &z = zs_prec[ord[k]];
        if (nav_fx >= z.x && nav_fx < z.x + z.l && nav_fy >= z.y && nav_fy < z.y + z.h) return k;
        long dx = nav_fx - (z.x + z.l / 2), dy = nav_fy - (z.y + z.h / 2), d = dx * dx + dy * dy;
        if (d < db) { db = d; best = k; }
    }
    return best;
}
static void nav_viser(const Zone &z) { nav_fx = z.x + z.l / 2; nav_fy = z.y + z.h / 2; }
static void nav_premier(const int *ord, int n)
{
    for (int k = 0; k < n; k++) if (zs_prec[ord[k]].id != B_RETOUR) { nav_viser(zs_prec[ord[k]]); return; }
    if (n) nav_viser(zs_prec[ord[0]]);
}
static bool nav_dans_liste(const Zone &z) { return z.c0 > 0 || z.c1 < 240; }   // drawn in a scrolling zone
static bool meme_cadre(const Zone &a, const Zone &b) { return a.c0 == b.c0 && a.c1 == b.c1; }

static void nav_deplacer(int dir)
{
    static PS_TAB(int, ord, [96]);
    int n = nav_ordre(ord);
    t_nav = t_ms;
    if (!n) return;
    if (!nav_on || nav_ecran != ecran) { nav_on = true; nav_ecran = ecran; nav_regle = false; nav_premier(ord, n); return; }
    if (!dir) return;
    int c = nav_courant(ord, n);
    if (c < 0) { nav_premier(ord, n); return; }
    const Zone &zc = zs_prec[ord[c]];
    int t = c + dir;
    float *dv = nav_defil();
    bool liste = dv && nav_dans_liste(zc);
    float pas = zc.h + 4.0f;                      // a line of the list
    if (liste) for (int k = 0; k < n; k++) if (meme_cadre(zs_prec[ord[k]], zc) && zs_prec[ord[k]].h + 4.0f > pas && !(zs_prec[ord[k]].fl & (Z_COUPE_HAUT | Z_COUPE_BAS))) pas = zs_prec[ord[k]].h + 4.0f;
    if (t >= 0 && t < n) {
        const Zone &zt = zs_prec[ord[t]];
        bool dedans = meme_cadre(zt, zc);
        if (liste && dedans && dir > 0 && (zt.fl & Z_COUPE_BAS)) {          // half hidden at the bottom: bring it up
            *dv += pas;
            nav_fx = zt.x + zt.l / 2; nav_fy = zt.y + 6 - (int)pas;
            nav_att = { true, *dv - pas, zt.id };
            return;
        }
        if (liste && dedans && dir < 0 && (zt.fl & Z_COUPE_HAUT)) {
            *dv -= pas;
            nav_fx = zt.x + zt.l / 2; nav_fy = zt.y + zt.h - 6 + (int)pas;
            return;
        }
        if (liste && !dedans && dir < 0 && *dv > 0.5f) {                   // hidden lines above
            *dv -= pas;
            return;                                   // the previous line takes the place of the chosen line
        }
        if (liste && !dedans && dir > 0) {                                  // maybe hidden lines below
            *dv += pas;
            nav_att = { true, *dv - pas, zt.id };     // if the list did not move: go to the next one
            return;
        }
        nav_viser(zt);
        return;
    }
    if (liste && dir > 0) { *dv += pas; return; }
    if (liste && dir < 0 && *dv > 0.5f) { *dv -= pas; return; }
}

static const CurInfo *nav_curseur(int id)
{
    for (int i = 0; i < ncur_prec; i++) if (cur_prec[i].id == id) return &cur_prec[i];
    return nullptr;
}
static const Zone *nav_zone()
{
    static PS_TAB(int, ord, [96]);
    int n = nav_ordre(ord);
    int c = n ? nav_courant(ord, n) : -1;
    return c >= 0 ? &zs_prec[ord[c]] : nullptr;
}
static void nav_regler(int crans)
{
    const Zone *z = nav_zone();
    const CurInfo *ci = z ? nav_curseur(z->id) : nullptr;
    if (!ci) { nav_regle = false; return; }
    float t = ci->t + (float)crans / ci->pas;
    t = t < 0 ? 0 : (t > 1 ? 1 : t);
    int x = ci->x + (int)lroundf(ci->l * t);
    if (t > 0 && t < 1) x += crans > 0 ? 1 : 0;   // against rounding down
    Zone zz = *z;
    if (zz.fl & Z_APPUI) presse(zz, x, zz.y + zz.h / 2);
    else glisse(zz, x, zz.y + zz.h / 2, 0, 0);
    t_nav = t_ms;
}
static void nav_valider()
{
    t_nav = t_ms;
    if (nav_regle) { nav_regle = false; return; }
    if (!nav_on || nav_ecran != ecran) { nav_deplacer(0); return; }
    const Zone *z = nav_zone();
    if (!z) return;
    if (nav_curseur(z->id)) { nav_regle = true; return; }
    int x = z->x + z->l / 2, y = z->y + z->h / 2;
    nav_synth = true;
    toucher(true, x, y);
    toucher(false, x, y);                        // twice: the release needs two readings without a finger
    toucher(false, x, y);
    nav_synth = false;
}
// after drawing a frame: the selection frame, and what was waiting for the frame (list reached the end, new screen)
static void nav_apres_image()
{
    memcpy(cur_prec, cur_inf, sizeof(CurInfo) * ncur);
    ncur_prec = ncur;
    if (!nav_on) return;
    if (nav_ecran != ecran) {                        // a press opened another screen: the frame goes there too
        nav_ecran = ecran;
        nav_regle = false;
        nav_att.actif = false;
        static PS_TAB(int, ord, [96]);
        memcpy(zs_prec, zs, sizeof(Zone) * nz);
        nz_prec = nz;
        int n = nav_ordre(ord);
        nav_premier(ord, n);
        return;
    }
    if (nav_att.actif) {
        nav_att.actif = false;
        float *dv = nav_defil();
        if (dv && fabsf(*dv - nav_att.dec0) < 0.5f)   // the list did not move: end of list, go to the next one
            for (int i = 0; i < nz; i++) if (zs[i].id == nav_att.id) { nav_viser(zs[i]); break; }
    }
}
static void nav_dessin()
{
    if (!nav_on || nav_ecran != ecran || (ecran == E_RADIO || ecran == E_FM ? mol_mode != MOL_BOUTONS : false)) return;
    const Zone *z = nullptr;
    for (int i = nz - 1; i >= 0 && !z; i--) {
        const Zone &c = zs[i];
        if (nav_fx >= c.x && nav_fx < c.x + c.l && nav_fy >= c.y && nav_fy < c.y + c.h) {
            // the smallest zone under the point (not the background of a panel)
            const Zone *m = &c;
            for (int k = 0; k < nz; k++) {
                const Zone &o = zs[k];
                if (nav_fx >= o.x && nav_fx < o.x + o.l && nav_fy >= o.y && nav_fy < o.y + o.h && (int)o.l * o.h < (int)m->l * m->h && o.id != B_CASCADE) m = &o;
            }
            z = m;
        }
    }
    if (!z) return;
    decoupe(0, z->c0, W, z->c1);
    uint16_t c = nav_regle ? AMBRE : CYAN;
    contour_arrondi(z->x - 2, z->y - 2, z->l + 4, z->h + 4, 7, 2, c);
    sans_decoupe();
}

static void molette_crans(int n)
{
    if (!n) return;
    uint32_t dt = t_ms - mol_t_cran;
    mol_t_cran = t_ms;
    float inst = dt > 0 ? 1000.0f * abs(n) / dt : 50;
    mol_rythme = dt > 400 ? inst * 0.5f : mol_rythme * 0.6f + inst * 0.4f;
    if (ecran == E_CARTE) { carte_zoomer(n > 0 ? 1 : -1); return; }     // on the map: the knob zooms
    // elsewhere (and on Radio / FM in "Buttons" mode): the selection frame, or the chosen slider
    if ((ecran != E_RADIO && ecran != E_FM) || mol_mode == MOL_BOUTONS) {
        if (nav_regle) { nav_regler(n); return; }
        for (int k = 0; k < abs(n) && k < 4; k++) nav_deplacer(n > 0 ? 1 : -1);
        return;
    }
    if (ecran == E_FM && mol_volume) {                  // long press done before: the knob sets the sound, here too
        int v = cfg::R.volume + 2 * n;
        v = v < 0 ? 0 : (v > 100 ? 100 : v);
        cfg::R.volume = (uint8_t)v;
        plat_volume(v);
        cfg::marquer();
        return;
    }
    if (ecran == E_FM) { fs_arreter(); for (int k = 0; k < abs(n); k++) fm_pas(n > 0 ? 1 : -1); return; }
    if (ecran != E_RADIO) return;
    if (sc_sens && !sc_liste && mol_mode == 0) {         // during an autoscan: same direction = faster, opposite direction = slower then turn around
        int d = n > 0 ? 1 : -1;
        if (d == sc_sens) { if (sc_vitesse < 4) scan_appui(d); }
        else if (sc_vitesse > 1) sc_vitesse--;
        else scan_lancer(d);
        return;
    }
    if (sc_sens) scan_arreter();
    mol_jusqua = t_ms + MOL_DUREE_MS;
    mol_sens = n > 0 ? 1 : -1;
    mol_jauge = -1;
    if (mol_mode == 2) {
        mol_jauge = (float)((int)cfg::R.bp[cfg::R.mode] + n * bp_pas(cfg::R.mode) - cfg::bp_min(cfg::R.mode)) / (float)(cfg::bp_max(cfg::R.mode) - cfg::bp_min(cfg::R.mode));                                 // bandwidth: one step = one filter step
        bp_regler((int)cfg::R.bp[cfg::R.mode] + n * bp_pas(cfg::R.mode));
        char h[16];
        fmt_hz(h, sizeof h, cfg::R.bp[cfg::R.mode]);
        snprintf(mol_l1, sizeof mol_l1, "BP %s", h);
        snprintf(mol_l2, sizeof mol_l2, "règle le filtre");
        t_bp = 0;                                       // the wheel already shows the value
        return;
    }
    if (mol_volume) {
        int v = cfg::R.volume + 2 * n;
        v = v < 0 ? 0 : (v > 100 ? 100 : v);
        cfg::R.volume = (uint8_t)v;
        plat_volume(v);
        cfg::marquer();
        snprintf(mol_l1, sizeof mol_l1, "Volume %d", v);
        snprintf(mol_l2, sizeof mol_l2, "règle le son");
        mol_jauge = v / 100.0f;
        return;
    }
    int mult = cfg::R.mode == cfg::CW ? 1 : (mol_rythme < 6 ? 1 : (mol_rythme < 14 ? 5 : 20));   // in CW: one step = one step, always
    int p = cfg::PAS_HZ[cfg::R.pas];
    double pas = (double)p * mult / 1000.0;
    double f = arrondi_pas(cfg::R.freq_khz, p) + n * pas;
    accorder(f);
    char h[16];
    fmt_hz(h, sizeof h, p * mult);
    snprintf(mol_l1, sizeof mol_l1, "%s%s", n > 0 ? "+" : "−", h);
    snprintf(mol_l2, sizeof mol_l2, "%s", mult == 1 ? "lent" : (mult == 5 ? "rapide" : "très rapide"));
}

static void molette_dessin()
{
    if (ecran != E_RADIO || (int32_t)(mol_jusqua - t_ms) <= 0) return;
    const int y = Y_FIN - 19, h = 17;
    rect(0, y, W, h, rgb(6, 10, 20), 215);
    rect(0, y, W, 1, LIGNE);
    if (mol_jauge >= 0) {                               // volume, bandwidth: gauge and value
        float f = mol_jauge > 1 ? 1 : mol_jauge;
        rect_arrondi(8, y + 6, CX - 40, 6, 3, LIGNE);
        if (f > 0.02f) rect_arrondi(8, y + 6, (int)((CX - 40) * f), 6, 3, AMBRE);
        texte(CX + 8, y + 2, mol_l1, POLICE_13, AMBRE);
        texte(W - 8, y + 3, mol_l2, POLICE_11, TXT2, 255, DROITE);
        return;
    }
    if (!mol_sens) {                                    // announcement: what the knob sets, or the new step
        texte(8, y + 2, mol_l1, POLICE_13, AMBRE);
        texte(W - 8, y + 3, mol_l2, POLICE_11, TXT2, 255, DROITE);
        return;
    }
    // frequency: from the middle towards + or -, further when turned fast; the line fades
    texte(8, y + 1, "−", POLICE_13, mol_sens < 0 ? AMBRE : TXT2);
    texte(W - 8, y + 1, "+", POLICE_13, mol_sens > 0 ? AMBRE : TXT2, 255, DROITE);
    rect_arrondi(22, y + 7, W - 44, 4, 2, LIGNE);
    rect(CX - 1, y + 3, 2, 12, TXT);
    float r = mol_rythme < 2 ? 2 : (mol_rythme > 24 ? 24 : mol_rythme);
    int l = 16 + (int)((CX - 40.0f) * (r - 2) / 22.0f);
    int reste = (int32_t)(mol_jusqua - t_ms);
    uint8_t al = reste > 600 ? 255 : (uint8_t)(reste * 255 / 600);
    if (mol_sens > 0) rect_arrondi(CX + 1, y + 6, l, 6, 3, AMBRE, al);
    else rect_arrondi(CX - 1 - l, y + 6, l, 6, 3, AMBRE, al);
    // the jump, on the side opposite the line
    char t[56];
    snprintf(t, sizeof t, "%s · %s", mol_l1, mol_l2);
    if (mol_sens > 0) texte(CX - 10, y + 3, t, POLICE_11, TXT, 255, DROITE);
    else texte(CX + 10, y + 3, t, POLICE_11, TXT);
}

static void molette_bouton()
{
    if (!mol_reglage) return;
    int crans = 0;
    bool appui = false;
    if (!plat_molette(&crans, &appui)) return;
    mol_existe = true;
    if (mol_reglage == 2) crans = -crans;
    if (crans || appui) {
        t_geste = t_ms;
        if (nuit_actif) { nuit_actif = false; plat_luminosite(cfg::R.luminosite); return; }   // wakes the screen up, without setting anything
    }
    if ((ecran == E_RADIO || ecran == E_FM) && mol_mode == MOL_BOUTONS && t_ms - t_nav > 10000) {   // 10 s without anything: back to tuning
        mol_mode = 0; nav_on = false; nav_regle = false;
        mol_jusqua = t_ms + 1500; mol_sens = 0; mol_jauge = -1;
        snprintf(mol_l1, sizeof mol_l1, "Bouton : fréquence");
        snprintf(mol_l2, sizeof mol_l2, "tourne pour accorder");
    }
    if (crans) molette_crans(crans);
    static bool b_prec = false, b_long = false;
    static uint32_t b_t0 = 0;
    if (appui && !b_prec) { b_t0 = t_ms; b_long = false; }
    if (appui && !b_long && t_ms - b_t0 > 600) {        // long press
        b_long = true;
        if (ecran == E_RADIO || ecran == E_FM) {        // Radio: frequency -> volume -> bandwidth -> buttons; FM: without the bandwidth
            do mol_mode = (mol_mode + 1) % 4; while (ecran == E_FM && mol_mode == 2);
            nav_regle = false;
            if (mol_mode == MOL_BOUTONS) { nav_on = false; nav_deplacer(0); }
            static const char *const M1[4] = { "Bouton : fréquence", "Bouton : volume", "Bouton : bande passante", "Bouton : boutons" },
                              *const M2[4] = { "tourne pour accorder", "tourne pour le son", "tourne pour le filtre", "tourne : choisir · appui : valider" };
            mol_jusqua = t_ms + 2000;
            mol_sens = 0; mol_jauge = -1;
            snprintf(mol_l1, sizeof mol_l1, "%s", M1[mol_mode]);
            snprintf(mol_l2, sizeof mol_l2, "%s", M2[mol_mode]);
            if (ecran == E_FM) message(M1[mol_mode]);
        } else if (nav_regle) nav_regle = false;        // in a slider: leave it
        else retour();                                  // elsewhere (map included): back
    }
    if (!appui && b_prec && !b_long && t_ms - b_t0 > 30) {   // short press
        if (ecran == E_CARTE) carte_ecouter();          // on the map: listen to the chosen receiver
        else if (ecran != E_RADIO && ecran != E_FM) nav_valider();   // elsewhere: like a finger on the chosen zone
        else if (mol_mode == MOL_BOUTONS) nav_valider();
        else if (ecran == E_RADIO && cfg::R.mode == cfg::CW && mol_mode == 0) cw_accrocher(cfg::R.freq_khz, 1.0, true);   // CW: lock
        else if (ecran == E_RADIO) {
            cfg::R.pas = (uint8_t)((cfg::R.pas + 1) % cfg::NB_PAS);
            cfg::marquer();
            mol_jusqua = t_ms + 1500;
            mol_sens = 0; mol_jauge = -1;
            char h[16];
            fmt_hz(h, sizeof h, cfg::PAS_HZ[cfg::R.pas]);
            snprintf(mol_l1, sizeof mol_l1, "Pas %s", h);
            snprintf(mol_l2, sizeof mol_l2, "pas suivant");
        }
    }
    b_prec = appui;
}

void second_doigt(bool present, int x, int y)
{
    d2_present = present;
    d2_x = x;
    d2_y = y;
}

void toucher(bool appui, int x, int y)
{
    uint32_t ms = plat_ms();
    if (exp_peek_tic(appui, x, y)) {                    // two fingers on the bubbles: details card while they are held
        tc_z = Zone{ 0, 0, 0, 0, -1, 0 };
        tc_glisse = false;
        tc_long = true;
        tc_appui = exp_peek_on;
        tc_manque = 0;
        return;
    }
    bool etait_pince = pince;
    if (pince_tic(appui, x, y)) {                       // two fingers: bandwidth; the simple touch is cancelled
        if (!etait_pince) {
            if (sc_sens) scan_arreter();
            if (tc_appui && (tc_z.id == B_CASCADE || tc_z.id == B_SPEC) && tc_glisse) accorder(glisse_f0);   // the 1st finger had started to slide: cancelled
            tc_z = Zone{ 0, 0, 0, 0, -1, 0 };
            tc_glisse = false;
            tc_long = true;
        }
        tc_appui = pince;
        tc_manque = 0;
        return;
    }
    // the sensor sometimes misses a reading: wait for 2 readings without a finger before concluding it was released
    if (!appui && tc_appui && ++tc_manque < 2) return;
    if (appui) tc_manque = 0;
    if (appui) t_geste = t_ms;
    if (nuit_actif) {                                   // night mode: the first touch wakes the screen up, nothing else
        if (appui) { nuit_actif = false; plat_luminosite(cfg::R.luminosite); tc_z = Zone{ 0, 0, 0, 0, -1, 0 }; tc_appui = true; tc_glisse = false; tc_long = true; tc_t0 = ms; }
        return;
    }
    if (appui && !tc_appui && fs_sens) {               // FM autoscan: same button = faster, elsewhere = stop
        const Zone *z = chercher(x, y);
        if (!(z && z->id == (fs_sens > 0 ? B_FMSCAN_HAUT : B_FMSCAN_BAS))) {
            fs_arreter();
            tc_z = Zone{ 0, 0, 0, 0, -1, 0 };
            tc_appui = true;
            tc_glisse = false;
            tc_long = true;
            tc_t0 = ms;
            return;
        }
    }
    const Zone *zsc = (appui && !tc_appui && sc_sens) ? chercher(x, y) : nullptr;
    bool accelere = zsc && !sc_liste && (zsc->id == (sc_sens > 0 ? B_SCAN_HAUT : B_SCAN_BAS) || zsc->id == B_SCAN_RESTER || zsc->id == B_SCAN_PAUSEB);   // Stay / Pause
    if (appui && !tc_appui && sc_sens && !accelere) {
        // a finger on the screen stops the scan (this touch does nothing else)
        scan_arreter();
        tc_z = Zone{ 0, 0, 0, 0, -1, 0 };
        tc_appui = true;
        tc_glisse = false;
        tc_long = true;
        tc_t0 = ms;
        return;
    }
    if (appui && !tc_appui) {
        if (!nav_synth) { nav_on = false; nav_regle = false; }   // a finger: the rotary knob frame disappears
        const Zone *z = chercher(x, y);
        tc_z = z ? *z : Zone{ 0, 0, 0, 0, -1, 0 };
        tc_appui = true;
        tc_glisse = false;
        tc_long = false;
        tc_x0 = tc_xp = tc_x = x;
        tc_y0 = tc_yp = tc_y = y;
        tc_t0 = ms;
        t_repet = ms;
        if (z) presse(*z, x, y);
        return;
    }
    if (appui && tc_appui) {
        tc_x = x;
        tc_y = y;
        if (!tc_glisse && (abs(x - tc_x0) > 6 || abs(y - tc_y0) > 6) && (tc_z.fl & Z_GLISSE)) tc_glisse = true;
        if (tc_glisse && tc_z.id >= 0) glisse(tc_z, x, y, x - tc_xp, y - tc_yp);
        tc_xp = x;
        tc_yp = y;
        // auto-repeat of the - / + buttons
        if ((tc_z.id == B_MOINS || tc_z.id == B_PLUS) && ms - tc_t0 > 450 && ms - t_repet > 90) {
            t_repet = ms;
            tc_long = true;
            if (ecran == E_FM) fm_pas(tc_z.id == B_MOINS ? -1 : +1);
            else pas_freq(tc_z.id == B_MOINS ? -1 : +1);
        } else if (!tc_glisse && !tc_long && (tc_z.fl & Z_LONG) && ms - tc_t0 > 650) {
            tc_long = true;
            appui_long(tc_z);
        }
        return;
    }
    if (!appui && tc_appui) {
        if (lp_on) loupe_finir();                       // the magnifier tunes on release
        if (!tc_long && exp_glisser_fin()) { tc_appui = false; tc_z.id = -1; return; }   // bubble pages
        tc_appui = false;
        if (!tc_glisse && !tc_long && tc_z.id >= 0) {
            const Zone *z = chercher(tc_x, tc_y);
            if (z && z->id == B_VOL_BORD && tc_z.id == B_VOL_BORD) {
                // touch without sliding on the volume strip: it goes to the zone below
                const Zone *u = chercher_sous(tc_x, tc_y, B_VOL_BORD);
                if (u) { if (u->fl & Z_APPUI) presse(*u, tc_x, tc_y); else clic(*u, tc_x, tc_y); }
            } else if (z && z->id == tc_z.id) clic(tc_z, tc_x, tc_y);
        }
        tc_z.id = -1;
    }
}

// ============================ Commands from the web portal ==========================

// direct opening of a screen by its number (PC simulator: control of all the screens)
int exp_bulle(int i, int *x, int *y, const char **nom)
{
    if (i >= 0 && i < exp_n) { *x = (int)exp_b[i].x; *y = (int)exp_b[i].y; *nom = exp_b[i].nom; }
    return exp_n;
}
void ouvrir_ecran(int e) { if (e >= E_RADIO && e <= E_ACCUEIL) { panneau_audio = false; ouvrir(e); } }

static void ecran_web(const char *onglet)
{
    if (!s_suivre_web) return;
    struct { const char *nom; int e; } T[] = {
        { "Radio", E_RADIO }, { "Récepteurs", E_RECEPTEURS }, { "Stations", E_RADIO }, { "Quoi écouter", E_QUOI }, { "FM", E_FM },
        { "Favoris", E_FAVORIS }, { "Décodeurs", E_DECODEURS }, { "Réglages", E_REGLAGES }, { "Système", E_WIFI } };
    for (auto &t : T)
        if (!strcmp(onglet, t.nom)) {
            if (t.e != ecran) { panneau_audio = false; ouvrir(t.e); }
            return;
        }
}
static const int NCMD = 16, LCMD = 200;
static char (*s_cmd)[LCMD] = nullptr;           // [NCMD][LCMD] in PSRAM
static volatile int s_cmd_tete = 0, s_cmd_queue = 0;

void commande(const char *o)
{
    int q = s_cmd_queue, suiv = (q + 1) % NCMD;
    if (suiv == s_cmd_tete) return;                  // queue full
    if (!s_cmd) return;
    snprintf(s_cmd[q], LCMD, "%s", o);
    __atomic_store_n(&s_cmd_queue, suiv, __ATOMIC_RELEASE);
}

// "Quoi écouter" for the web page (called by the portal task: its own arrays)
int quoi_web(int cat, QuoiWeb *dst, int nmax, char *contexte, size_t nc, int *fait, int *total)
{
    static quoi::Sugg *tmp = (quoi::Sugg *)plat_malloc_ps(sizeof(quoi::Sugg) * quoi::MAX_SUGG);
    static QLigne *l = (QLigne *)plat_malloc_ps(sizeof(QLigne) * quoi::MAX_SUGG);
    *fait = qm_phase ? qm_fait : 0;
    *total = qm_phase ? qm_total : 0;
    if (contexte && nc) contexte[0] = 0;
    if (!tmp || !l || cat < 0 || cat > quoi::TOUT) return 0;
    quoi::Contexte c = q_ctx;
    int n = quoi::proposer(c, cat, tmp, quoi::MAX_SUGG);
    bool mes = q_mes_valide(), une = false;
    for (int i = 0; i < n; i++) {
        l[i].s = tmp[i];
        l[i].dispo = (uint8_t)q_ecoutable(l[i].s, false);
        l[i].mesure = 0; l[i].sig = 0; l[i].db = 0; l[i].f_fort = 0;
        for (int k = 0; mes && k < nq_mes; k++)
            if (q_mes[k].a == l[i].s.a && q_mes[k].b == l[i].s.b) { l[i].mesure = 1; l[i].sig = q_mes[k].sig; l[i].db = q_mes[k].db; une = true; break; }
    }
    std::stable_sort(l, l + n, [](const QLigne &x, const QLigne &y) {
        if ((x.dispo > 0) != (y.dispo > 0)) return x.dispo > 0;
        return q_niveau(x) > q_niveau(y);
    });
    if (contexte && nc) q_ligne_contexte(contexte, nc, une);
    if (n > nmax) n = nmax;
    for (int i = 0; i < n; i++) {
        QuoiWeb &w = dst[i];
        snprintf(w.nom, sizeof w.nom, "%s", l[i].s.nom);
        snprintf(w.detail, sizeof w.detail, "%s", l[i].s.detail);
        q_etat(l[i], w.etat, sizeof w.etat);
        w.a = l[i].s.a; w.b = l[i].s.b;
        w.genre = l[i].s.genre;
        w.niveau = (uint8_t)q_niveau(l[i]);
        w.dispo = l[i].dispo;
        w.mesure = l[i].mesure;
    }
    return n;
}

void options2(int *graves, int *aigus, int *nuit, int *cwtxt) { *graves = opt2.graves; *aigus = opt2.aigus; *nuit = opt2.nuit; *cwtxt = !opt2.sans_cw; }

int journal_web(EcouteWeb *dst, int nmax, EcouteWeb *cours)
{
    static_assert(sizeof(EcouteWeb) == sizeof(Ecoute), "meme structure");
    if (cours) {
        memcpy(cours, &jr_cours, sizeof(Ecoute));
        if (jr_cours.f > 0 && jr_t0) cours->duree_s = (uint16_t)((t_ms - jr_t0) / 1000 > 65535 ? 65535 : (t_ms - jr_t0) / 1000);
    }
    int n = 0;
    for (int k = jr_n - 1; k >= 0 && n < nmax && jr; k--) memcpy(&dst[n++], &jr[(jr_debut + k) % MAX_JOURNAL], sizeof(Ecoute));
    return n;
}

void options(int *squelch, int *sam, int *reprise, int *vox, int *muet)
{
    *squelch = opt.squelch; *sam = opt.sam; *reprise = opt.reprise; *vox = opt.vox; *muet = sq_muet;
}
int nb_favoris() { return nfav; }
bool favori(int i, double *khz, int *mode, char *nom, int nn, char *hote, int nh)
{
    if (i < 0 || i >= nfav) return false;
    *khz = favs[i].f;
    *mode = favs[i].mode;
    snprintf(nom, nn, "%s", favs[i].nom);
    snprintf(hote, nh, "%s", favs[i].hote);
    return true;
}
int nb_presets() { return NB_PRESETS; }
const char *preset(int i, double *khz, int *mode)
{
    if (i < 0 || i >= NB_PRESETS) return nullptr;
    *khz = PRESETS[i].f;
    *mode = PRESETS[i].mode;
    return PRESETS[i].nom;
}
void scan_etat(int *sens, int *ecoute, int *reste_s, int *sensibilite)
{
    *sens = sc_sens;
    *ecoute = sc_sens && sc_phase == SC_ECOUTE;
    *reste_s = *ecoute ? (int)((sc_ecoute_ms() - (t_ms - sc_t) + 999) / 1000) : 0;
    *sensibilite = sc_sensibilite;
}
int scan_vitesse() { return sc_sens ? sc_vitesse : 0; }
int canal_etat(double khz) { return canal_ecoutable(khz, false); }
int scan_fm(int *vitesse, int *reste_s)
{
    *vitesse = fs_sens ? fs_vitesse : 0;
    *reste_s = fs_sens && fs_phase == 2 ? (int)((SC_ECOUTE_MS - (t_ms - fs_t) + 999) / 1000) : 0;
    return fs_sens;
}
int fm_trouvees(float *mhz, float *sig, char (*ps)[10], int nmax)
{
    int n = nfmt < nmax ? nfmt : nmax;
    for (int i = 0; i < n; i++) { mhz[i] = fmt[i].mhz; sig[i] = fmt[i].sig; memcpy(ps[i], fmt[i].ps, 10); }
    return n;
}
bool scan_liste(char *canal, int n)
{
    if (!sc_liste) return false;
    if (sc_phase == SC_ECOUTE && sl_i >= 0) snprintf(canal, n, "%s · %s", sl[sl_i].nom, sl[sl_i].type);
    else snprintf(canal, n, sl_fav ? "%d favoris" : "%d canaux", sl_n);
    return true;
}

float images_par_seconde() { return s_ips; }

static void executer(char *o)
{
    char *a = strchr(o, ' ');
    if (a) *a++ = 0; else a = (char *)"";
    int n = atoi(a);
    static const char *const ARRETENT_SCAN[] = { "f", "m", "plus", "moins", "preset", "co", "station", "favgo", "deco", "fmco", "owrx", "profil", "zoom", "vhf" };
    static const char *const ARRETENT_FM[] = { "fmf", "fmco", "fmdeco", "fmtrouve", "station" };
    for (const char *c : ARRETENT_FM) if (!strcmp(o, c)) fs_arreter();
    for (const char *c : ARRETENT_SCAN) if (!strcmp(o, c)) scan_arreter();
    if (!strcmp(o, "scan")) { if (n == 0) scan_arreter(); else scan_appui(n); return; }
    if (!strcmp(o, "scansens")) { scan_sensibilite(n); return; }
    if (!strcmp(o, "langue")) { langue_choisir(n == 1); return; }   // web page
    if (!strcmp(o, "f")) { double f = atof(a); if (f >= 0 && f <= cfg::FREQ_MAX_KHZ) accorder(f); }
    else if (!strcmp(o, "owrx")) {
        // owrx <address>[<TAB>name]  (web portal, VHF/UHF receivers)
        char *nom = strchr(a, '\t');
        if (nom) *nom++ = 0;
        if (a[0] && connecter_url(a, nom ? nom : "")) aller(E_RADIO);
    }
    else if (!strcmp(o, "profil")) kw::choisir_profil(a);
    else if (!strcmp(o, "bporig")) bp_origine(n != 0);
    else if (!strcmp(o, "geoip")) geo::localiser();
    else if (!strcmp(o, "geoville")) geo::chercher_ville(a);
    else if (!strcmp(o, "fmscan")) { if (n == 0) fs_arreter(); else fs_appui(n); }
    else if (!strcmp(o, "fmtrouve")) { float f = (float)atof(a); if (f > 60 && f < 110) { fs_arreter(); fm::accorder(f); } }
    else if (!strcmp(o, "fmtefface")) nfmt = 0;
    else if (!strcmp(o, "vhf")) { double f = 0; int m = 0; if (sscanf(a, "%lf %d", &f, &m) == 2 && f > 0 && m >= 0 && m < cfg::NB_MODES) regler_canal(f, m); }
    else if (!strcmp(o, "scanliste")) { int c = n > 0 ? n : vhf::TOUS; if (sc_liste) scan_arreter(); else scan_liste_lancer(c); }
    else if (!strcmp(o, "vhfliste")) plat_vhf_liste_telecharger();
    else if (!strcmp(o, "quoi")) {                     // quoi <category> <start kHz> <end kHz>: listen to this suggestion
        int c = 0; double qa = 0, qb = 0;
        if (sscanf(a, "%d %lf %lf", &c, &qa, &qb) == 3 && c >= 0 && c <= quoi::TOUT) {
            if (qm_phase) q_mesure_fin(nullptr);
            q_cat = c;
            q_maj();
            for (int i = 0; i < nq && ql; i++)
                if (fabs(ql[i].s.a - qa) < 0.01 && fabs(ql[i].s.b - qb) < 0.01) { q_ecouter(i); break; }
        }
    }
    else if (!strcmp(o, "sq") || !strcmp(o, "sam") || !strcmp(o, "reprise") || !strcmp(o, "vox") || !strcmp(o, "nuit")
             || !strcmp(o, "graves") || !strcmp(o, "aigus") || !strcmp(o, "cwtxt")) regler_option(o, n);
    else if (!strcmp(o, "moniteur")) moniteur_regler(n != 0);
    else if (!strcmp(o, "testwifi")) { if (s_moniteur) test_wifi(); }
    else if (!strcmp(o, "testliaison")) { if (s_moniteur) test_liaison(); }
    else if (!strcmp(o, "journalvide")) {
        jr_n = 0; jr_debut = 0;
        if (plat_sd()) { const char *h = "date;heure;frequence_khz;mode;duree_s;signal_max_dbm;recepteur;station\r\n"; plat_texte_ecrire(JOURNAL_CSV, h, strlen(h)); }
    }
    else if (!strcmp(o, "noaa")) plat_noaa_regler(n != 0);
    else if (!strcmp(o, "meilleur")) { if (fm::actif()) fb_lancer(); else mr_lancer(); }
    else if (!strcmp(o, "scanfav")) { if (sc_liste) scan_arreter(); else scan_favoris_lancer(); }
    else if (!strcmp(o, "quoimes")) {                  // quoimes <category>: measure (or stop the measurement in progress)
        if (qm_phase) q_mesure_fin("Mesure arrêtée");
        else if (n >= 0 && n <= quoi::TOUT) { q_cat = n; q_mesurer(true); }
    }
    else if (!strcmp(o, "m")) changer_mode(n);
    else if (!strcmp(o, "pas")) { if (n >= 0 && n < cfg::NB_PAS) { cfg::R.pas = (uint8_t)n; cfg::marquer(); } }
    else if (!strcmp(o, "plus")) pas_freq(+1);
    else if (!strcmp(o, "moins")) pas_freq(-1);
    else if (!strcmp(o, "zoom")) zoom(n);
    else if (!strcmp(o, "vol")) { cfg::R.volume = (uint8_t)(n < 0 ? 0 : (n > 100 ? 100 : n)); plat_volume(cfg::R.volume); cfg::marquer(); }
    else if (!strcmp(o, "agc")) { cfg::R.agc = (uint8_t)(n & 3); cfg::marquer(); kw::regler_agc(); }
    else if (!strcmp(o, "nr")) { cfg::R.nr = (uint8_t)(n > 2 ? 0 : n); cfg::marquer(); kw::regler_bruit(); }
    else if (!strcmp(o, "notch")) { cfg::R.notch = n != 0; cfg::marquer(); kw::regler_bruit(); }
    else if (!strcmp(o, "nb")) { cfg::R.nb = (uint8_t)(n < 0 ? 0 : (n > 3 ? 3 : n)); cfg::marquer(); kw::regler_bruit(); }
    else if (!strcmp(o, "agcseuil")) { opt3.agc_seuil = (int8_t)(n < -130 ? -130 : (n > -60 ? -60 : n)); opt3_sauver(); opt3_appliquer(); }
    else if (!strcmp(o, "gainman")) { opt3.gain_man = (uint8_t)(n < 0 ? 0 : (n > 120 ? 120 : n)); opt3_sauver(); opt3_appliquer(); }
    else if (!strcmp(o, "lim")) { cfg::R.limiteur = n != 0; cfg::marquer(); aud::limiteur(cfg::R.limiteur); }
    else if (!strcmp(o, "favadd")) { if (!fav_existe()) fav_ajouter(); }
    else if (!strcmp(o, "favgo")) ouvrir_favori(n);
    else if (!strcmp(o, "favdel")) { fav_retirer(n); message("Favori retiré"); }
    else if (!strcmp(o, "favnom")) {
        char *nom = strchr(a, ' ');
        if (n >= 0 && n < nfav && nom) { snprintf(favs[n].nom, sizeof favs[n].nom, "%s", nom + 1); fav_sauver(); }
    }
    else if (!strcmp(o, "preset")) rappeler_preset(n);
    else if (!strcmp(o, "co")) {
        // co<TAB>host<TAB>port<TAB>password<TAB>name
        char *ch[4] = { nullptr, nullptr, nullptr, nullptr };
        char *p = a;
        for (int k = 0; k < 4 && p; k++) { ch[k] = p; p = strchr(p, '\t'); if (p) *p++ = 0; }
        if (ch[0] && ch[1] && ch[0][0]) connecter(ch[0], (uint16_t)atoi(ch[1]), ch[2] ? ch[2] : "", ch[3] && ch[3][0] ? ch[3] : ch[0]);
    }
    else if (!strcmp(o, "station")) {
        // station <kHz> <mode>[<TAB>host<TAB>port<TAB>receiver name]  (web portal, Stations tab)
        char *t = strchr(a, '\t');
        if (t) *t++ = 0;
        double f = 0;
        int m = 0;
        if (sscanf(a, "%lf %d", &f, &m) != 2 || f <= 0 || f > 32000 || m < 0 || m >= cfg::NB_MODES) return;
        cfg::R.mode = (uint8_t)m;
        cfg::R.pas = (uint8_t)cfg::pas_par_defaut(m, f);
        accorder(f);
        if (t) {
            char *ch[3] = { t, nullptr, nullptr };
            for (int k = 1; k < 3 && ch[k - 1]; k++) { char *p = strchr(ch[k - 1], '\t'); if (p) { *p++ = 0; ch[k] = p; } }
            if (ch[0][0] && ch[1]) connecter(ch[0], (uint16_t)atoi(ch[1]), "", ch[2] && ch[2][0] ? ch[2] : ch[0]);
        } else if (kw::etat() != kw::ACTIF && cfg::R.hote[0]) {
            message("Connecte-toi d'abord à un récepteur");
        }
        aller(E_RADIO);
    }
    else if (!strcmp(o, "fmco")) {
        // fmco <url>[<TAB>name]  (web portal, FM tab)
        char *nom = strchr(a, '\t');
        if (nom) *nom++ = 0;
        if (!a[0]) return;
        kw::deconnecter();
        fm::connecter(a, nom && nom[0] ? nom : a);
        aller(E_FM);
    }
    else if (!strcmp(o, "fmdeco")) fm::deconnecter();
    else if (!strcmp(o, "fmf")) { double f = atof(a); if (f > 0) fm::accorder((float)f); }
    else if (!strcmp(o, "ecran")) ecran_web(a);
    else if (!strcmp(o, "suivre")) suivre_web(n != 0);
    else if (!strcmp(o, "gain")) regler_gain(n);
    else if (!strcmp(o, "deco")) kw::deconnecter();
    else if (!strcmp(o, "dec")) { if (n >= 0 && n < dec::NB) choisir_decodeur(n); }
    else if (!strcmp(o, "decactif")) t_dec_web = t_ms;
    else if (!strcmp(o, "decclr")) { if (dec::choisi() == dec::FAX) dec::caler(); else if (dec::choisi() == dec::FT8) f8::effacer(); else dec::effacer(); }
    else if (!strcmp(o, "wrcherche")) {                // "name|country|genre"
        char t[120];
        snprintf(t, sizeof t, "%s", a);
        char *p1 = strchr(t, '|'), *p2 = p1 ? strchr(p1 + 1, '|') : nullptr;
        if (p1) *p1++ = 0;
        if (p2) *p2++ = 0;
        wr::chercher(t, p1 ? p1 : "", p2 ? p2 : "");
        wr_rapide = -1;                                // the screen shows these results
    }
    else if (!strcmp(o, "wrjoue") || !strcmp(o, "wrfav")) {   // "r 3" (result) or "f 0" (favourite)
        int i = atoi(a + 1);
        const wr::Station *s = nullptr;
        if (a[0] == 'r' && i >= 0 && i < wr::nb_resultats()) s = &wr::resultat(i);
        if (a[0] == 'f' && i >= 0 && i < wr::nb_favoris()) s = &wr::favori(i);
        if (s) { wr::Station c = *s; if (o[2] == 'j') { wr_jouer(c); if (s_suivre_web && ecran != E_WEBRADIO) ouvrir(E_WEBRADIO); } else wr::basculer_favori(c); }
    }
    else if (!strcmp(o, "wrstop")) wr_arreter();
    else if (!strcmp(o, "ft8bande")) { if (dec::choisi() != dec::FT8) choisir_decodeur(dec::FT8); ft8_bande(n); }
    else if (!strcmp(o, "deccal")) dec::caler();
    else if (!strcmp(o, "decinv")) dec::inverser();
    else if (!strcmp(o, "decvit")) dec::vitesse_suivante();
    else if (!strcmp(o, "decshift")) dec::shift_suivant();
    else if (!strcmp(o, "decsave")) mot::sauver_decodage();
    else if (!strcmp(o, "rec")) {
        if (n && kw::etat() != kw::ACTIF) message("Connecte-toi d'abord à un récepteur");
        else mot::enregistrer(n != 0);
    }
    else if (!strcmp(o, "reg")) {
        char cle[16];
        int v = 0;
        if (sscanf(a, "%15s %d", cle, &v) != 2) return;
        if (!strcmp(cle, "bp")) { int m = cfg::R.mode; if (v < cfg::bp_min(m)) v = cfg::bp_min(m); if (v > cfg::bp_max(m)) v = cfg::bp_max(m); cfg::R.bp[m] = (uint32_t)v; kw::regler(); }
        else if (!strcmp(cle, "wfv")) { cfg::R.wf_vitesse = (uint8_t)(v < 1 ? 1 : (v > 4 ? 4 : v)); kw::regler_cascade(); }
        else if (!strcmp(cle, "lum")) { cfg::R.luminosite = (uint8_t)(v < 5 ? 5 : (v > 100 ? 100 : v)); plat_luminosite(cfg::R.luminosite); }
        else if (!strcmp(cle, "pal")) { cfg::R.palette = (uint8_t)(v & 3); wf::palette(cfg::R.palette); }
        else if (!strcmp(cle, "adpcm")) { cfg::R.adpcm = v != 0; kw::regler_compression(); }
        else if (!strcmp(cle, "tampon")) { cfg::R.tampon_ms = (uint16_t)(v < 150 ? 150 : (v > 1500 ? 1500 : v)); aud::reserve_visee(cfg::R.tampon_ms); }
        else if (!strcmp(cle, "ampli")) { cfg::R.ampli_bas = v != 0; plat_ampli(cfg::R.ampli_bas); }
        else if (!strcmp(cle, "etiq")) { cfg::R.etiquettes = (uint8_t)(v & 3); kw::regler_etiquettes(); }
        else return;
        cfg::marquer();
    }
    else if (!strcmp(o, "etalon")) plat_etalonner();
    else if (!strcmp(o, "sdrelire")) {
        if (mot::enregistre()) message("Arrête d'abord l'enregistrement");
        else message(plat_sd_relire() ? "Carte SD lue" : "Pas de carte SD : vérifie qu'elle est en FAT32");
    }
    else if (!strcmp(o, "sdformat")) {
        if (mot::enregistre()) message("Arrête d'abord l'enregistrement");
        else message(plat_sd_formater() ? "Carte SD formatée (FAT32)" : "Échec du formatage : vérifie la carte");
    }
    else if (!strcmp(o, "liste")) plat_liste_telecharger();
    else if (!strcmp(o, "msg")) message(a);
}

static void ordres_web()
{
    while (s_cmd_tete != __atomic_load_n(&s_cmd_queue, __ATOMIC_ACQUIRE)) {
        char o[LCMD];
        snprintf(o, sizeof o, "%s", s_cmd[s_cmd_tete]);
        s_cmd_tete = (s_cmd_tete + 1) % NCMD;
        executer(o);
    }
}

// ============================ Frame ==========================================
void init()
{
    if (!vue) vue = (const srv::Serveur **)plat_malloc_ps(sizeof(void *) * (srv::MAX_PUBLICS + srv::MAX_PERSO));
    if (!vue_fm) vue_fm = (const fml::ServeurFM **)plat_malloc_ps(sizeof(void *) * fml::MAX_FM);
    if (!s_cmd) s_cmd = (char (*)[LCMD])plat_malloc_ps((size_t)NCMD * LCMD);
    if (!mk) mk = (kw::Marqueur *)plat_malloc_ps(sizeof(kw::Marqueur) * kw::MAX_MARQUEURS);
    fav_charger();
    ospec_charger();                                 // spectrum options
    ovue_charger();                                  // spectrum view, waterfall contrast
    orx_charger();                                   // reception (Direct, Smart RX, IQ Expert), DSP
    { uint8_t v = 0; if (plat_nvs_lire("suivre_web", &v, 1)) s_suivre_web = v != 2; }
    plat_nvs_effacer("moniteur");                     // monitor off at each start-up (old key freed)
    { uint8_t v = 0; if (plat_nvs_lire("gain_kiwi", &v, 1) && v >= 1 && v <= 3) aud::gain_kiwi(v - 1); }
    { uint8_t v = 0; if (plat_nvs_lire("scan_sens", &v, 1) && v >= 1 && v <= 3) sc_sensibilite = v - 1; }
    { uint8_t v = 0; bool lu = plat_nvs_lire("langue", &v, 1); tr::regler(!(lu && v == 1)); }   // language
    { uint8_t v = 0; if (plat_nvs_lire("nav20", &v, 1) && v == 2) nav_exp = true; }     // mode Exploration
    { uint8_t v = 0; if (plat_nvs_lire("exp_aide", &v, 1) && v <= 3) exp_aides = v; }
    {   // scan options
        uint8_t b[2] = { 0, 0 };
        if (plat_nvs_lire("scan_opt", b, 2)) { if (b[0] >= 1 && b[0] <= 3) sc_pause_i = b[0] - 1; if (b[1] >= 1 && b[1] <= 3) sc_zone_mode = b[1] - 1; }
        float f[2] = { 0, 0 };
        if (plat_nvs_lire("scan_bornes", f, sizeof f) && f[0] >= 0 && f[1] >= 0 && f[0] < 40000 && f[1] < 40000) { sc_bmin = f[0]; sc_bmax = f[1]; }
    }
    bp_am_init();
    { uint8_t v = 0; if (plat_nvs_lire("molette", &v, 1) && v >= 1 && v <= 3) mol_reglage = v - 1; }
    { Options o; if (plat_nvs_lire("options", &o, sizeof o) && o.squelch <= 3) opt = o; }
    { Options3 o; if (plat_nvs_lire("options3", &o, sizeof o) && o.agc_seuil >= -130 && o.agc_seuil <= -60 && o.gain_man <= 120) opt3 = o; }
    opt3_appliquer();
    { Options2 o; if (plat_nvs_lire("options2", &o, sizeof o) && o.nuit <= 3 && o.graves >= -8 && o.graves <= 8 && o.aigus >= -8 && o.aigus <= 8) opt2 = o; }
    opt2_appliquer();
    if (!plat_nvs_lire("bandes", mem_b, sizeof mem_b)) memset(mem_b, 0, sizeof mem_b);
    {   // v0.15.2: in CW, the displayed frequency becomes the station's (before: 0.5 kHz below).
        // CW frequencies already saved are moved up once, so that they always land on the same station.
        uint8_t fait = 0;
        if (!plat_nvs_lire("cw500", &fait, 1) || !fait) {
            const double D = cfg::NOTE_CW / 1000.0;
            bool fav = false, mem = false;
            for (int i = 0; i < nfav; i++) if (favs[i].mode == cfg::CW) { favs[i].f += D; fav = true; }
            for (int i = 0; i < NB_MEM; i++) if (mem_b[i].f > 0 && mem_b[i].mode == cfg::CW) { mem_b[i].f += (float)D; mem = true; }
            if (cfg::R.mode == cfg::CW) { cfg::R.freq_khz += D; plat_nvs_ecrire("reglages", &cfg::R, sizeof cfg::R); }   // at once, before the mark
            if (fav) fav_sauver();
            if (mem) plat_nvs_ecrire("bandes", mem_b, sizeof mem_b);
            fait = 1;
            plat_nvs_ecrire("cw500", &fait, 1);
        }
    }
    opt_appliquer();
    wf::palette(cfg::R.palette);
    aud::reserve_visee(cfg::R.tampon_ms);
    aud::limiteur(cfg::R.limiteur);
    dec::choisir(dec::CW);
    // ESP32-P4: no automatic radio connection at start-up (the Wi-Fi through the C6 and the DMA reserve
    // settle first); the last receiver is kept: "Retry" on the Radio screen starts it again
    if (cfg::R.hote[0] && plat_radio_auto()) kw::connecter(cfg::R.hote, cfg::R.port, cfg::R.mdp, cfg::R.nom, cfg::R.proto, cfg::R.chiffre, cfg::R.chemin);
    else ecran = E_RADIO;
    { uint8_t v = 0; if (plat_nvs_lire("accueil21", &v, 1)) { acc_affiche = !(v & 1); acc_memo = !(v & 2); } }
    if (acc_affiche) { ecran = E_ACCUEIL; acc_t0 = 0; acc_auto = true; }        // ecran d'accueil d'abord
    else {
        cfg::pause_sauvegarde(!acc_memo);
        if (nav_exp) { exp_prof = 0; exp_pile[0].nv = NV_RACINE; ecran = E_EXPLO; if (exp_aides < 3) { exp_aides++; uint8_t v = (uint8_t)exp_aides; plat_nvs_ecrire("exp_aide", &v, 1); exp_t_aide = 1; } }
    }
}

static void bandeau()
{
    char cr[96];
    if (mot::compte_rendu(cr, sizeof cr)) message(cr);
    if (!toast_t0) return;
    uint32_t age = t_ms - toast_t0;
    if (age > 2800) { toast_t0 = 0; return; }
    uint8_t a = age < 2400 ? 255 : (uint8_t)(255 - (age - 2400) * 255 / 400);
    const char *t = tronquer(toast_txt, POLICE_13, W - 30);
    int l = largeur_texte(t, POLICE_13) + 20;
    int yt = ecran == E_EXPLO ? 182 : (ecran == E_ECOUTE ? 112 : (ecran == E_ACCUEIL ? 68 : 160));   // never on the bubbles
    rect_arrondi(CX - l / 2, yt, l, 26, 8, rgb(30, 41, 64), (uint8_t)(a * 240 / 255));
    contour_arrondi(CX - l / 2, yt, l, 26, 8, 1, CYAN, a);
    texte(CX, yt + 5, t, POLICE_13, TXT, a, CENTRE);
}

// ---- ESP32-P4: photo button (JPEG screenshot on the SD card) ----
// at the right edge, half-way up: touch = one screenshot; long press = new session.
// It is drawn after the screenshot: it never appears on the saved images.
// ============================ Memory screen (DMA diagnostics) ===========================
// What the admission checks before each connection: free internal DMA memory and largest block, with the thresholds
// (24576 / 16384, never lowered), the lowest reached, and the history of the last 3 minutes (one measurement per second).
static const int MEM_N = 180;
static PS_TAB(uint32_t, mem_hist, [MEM_N]);
static PS_TAB(uint32_t, mem_hist_b, [MEM_N]);
static int mem_n = 0, mem_i = 0;
static void memoire_tic()
{
    if (sep_modifie && !(tc_appui && tc_z.id == B_SEPAR)) {      // spectrum height saved on release
        sep_modifie = false;
        uint8_t h = (uint8_t)H_SPEC;
        plat_nvs_ecrire("sep7", &h, 1);
    }
    if (t_ms - mem_t < 1000) return;
    mem_t = t_ms;
    PlatMemoire m;
    plat_memoire(&m);
    mem_hist[mem_i] = m.dma_libre;
    mem_hist_b[mem_i] = m.dma_bloc;
    mem_i = (mem_i + 1) % MEM_N;
    if (mem_n < MEM_N) mem_n++;
    if (m.dma_libre < mem_min_raz) mem_min_raz = m.dma_libre;
}
static void fmt_o(char *t, int n, uint32_t v)          // "98 304 o"
{
    if (v >= 1000000) snprintf(t, n, "%u %03u %03u o", (unsigned)(v / 1000000), (unsigned)(v / 1000 % 1000), (unsigned)(v % 1000));
    else if (v >= 1000) snprintf(t, n, "%u %03u o", (unsigned)(v / 1000), (unsigned)(v % 1000));
    else snprintf(t, n, "%u o", (unsigned)v);
}
static void ecran_diag()
{
    rect(0, 0, W, 240, FOND);
    entete("Mémoire (DMA)");
    PlatMemoire m;
    plat_memoire(&m);
    char a[32], b[32], t[128];
    bool ok_l = m.dma_libre >= m.seuil_libre, ok_b = m.dma_bloc >= m.seuil_bloc;
    // large values
    fmt_o(a, sizeof a, m.dma_libre);
    texte(8, 32, "DMA interne libre", POLICE_11, TXT2);
    texte(8, 44, a, POLICE_22, ok_l ? VERT : ROUGE);
    fmt_o(a, sizeof a, m.dma_bloc);
    texte(150, 32, "plus grand bloc", POLICE_11, TXT2);
    texte(150, 44, a, POLICE_22, ok_b ? VERT : ROUGE);
    rect_arrondi(290, 36, 104, 30, 6, ok_l && ok_b ? melange(PAN, VERT, 70) : melange(PAN, ROUGE, 80));
    texte(342, 43, ok_l && ok_b ? "Connexions OK" : "Connexions refusées", POLICE_11, TXT, 255, CENTRE);
    fmt_o(a, sizeof a, m.seuil_libre); fmt_o(b, sizeof b, m.seuil_bloc);
    snprintf(t, sizeof t, "Seuils d'admission (fixes) : %s libres, bloc de %s", a, b);
    texte(8, 70, t, POLICE_11, TXT2);
    texte(8, 84, "3 min : barres = libre · trait blanc = bloc · ambre = seuil", POLICE_11, TXT2);
    // history
    const int gx = 8, gy = 99, gl = W - 16, gh = 52;
    rect_arrondi(gx, gy, gl, gh, 4, PAN);
    uint32_t mx = m.seuil_libre * 2;
    for (int k = 0; k < mem_n; k++) { uint32_t v = mem_hist[(mem_i - mem_n + k + MEM_N) % MEM_N]; if (v > mx) mx = v; }
    mx = mx * 11 / 10;
    int ys = gy + gh - (int)((uint64_t)m.seuil_libre * (gh - 4) / mx) - 2;
    rect(gx + 2, ys, gl - 4, 1, AMBRE, 200);
    for (int k = 0; k < mem_n; k++) {
        int idx = (mem_i - mem_n + k + MEM_N) % MEM_N;
        int x = gx + 2 + (gl - 4) * (MEM_N - mem_n + k) / MEM_N;
        int h = (int)((uint64_t)mem_hist[idx] * (gh - 4) / mx);
        int hb = (int)((uint64_t)mem_hist_b[idx] * (gh - 4) / mx);
        rect(x, gy + gh - 2 - h, 2, h, mem_hist[idx] >= m.seuil_libre ? melange(PAN, CYAN, 160) : ROUGE);
        rect(x, gy + gh - 2 - hb, 2, 1, TXT);
    }
    // details
    int y = 156;
    fmt_o(a, sizeof a, m.dma_min); fmt_o(b, sizeof b, mem_min_raz == 0xFFFFFFFF ? m.dma_libre : mem_min_raz);
    snprintf(t, sizeof t, "DMA le plus bas : %s (démarrage) · %s (remise à zéro)", a, b);
    texte(8, y, t, POLICE_11, TXT); y += 14;
    fmt_o(a, sizeof a, m.int_libre); fmt_o(b, sizeof b, m.int_min);
    snprintf(t, sizeof t, "Interne (toute) : %s libres, le plus bas %s", a, b);
    texte(8, y, t, POLICE_11, TXT); y += 14;
    snprintf(t, sizeof t, "PSRAM : %u Ko libres · grands tableaux en PSRAM : %s", (unsigned)(m.ps_libre / 1024), m.tableaux_psram ? "oui" : "NON");
    texte(8, y, t, POLICE_11, m.tableaux_psram ? TXT : ROUGE); y += 14;
    snprintf(t, sizeof t, "Connexions reportées : %u · allocations ratées : %u", (unsigned)m.refus, (unsigned)m.alloc_echecs);
    if (m.alloc_echecs) { char c[40]; snprintf(c, sizeof c, " (dernière %u o)", (unsigned)m.alloc_taille); strncat(t, c, sizeof t - strlen(t) - 1); }
    texte(8, y, t, POLICE_11, m.refus || m.alloc_echecs ? AMBRE : TXT); y += 14;
    snprintf(t, sizeof t, "Wi-Fi ESP-Hosted, réception en PSRAM : %u, secours %u, échecs %u", (unsigned)m.rx_psram, (unsigned)m.rx_secours, (unsigned)m.rx_echecs);
    texte(8, y, t, POLICE_11, m.rx_echecs ? ROUGE : TXT2); y += 14;
    {   // settings memory (NVS 20 KB); measured once a second
        static uint32_t t_nvs = 0, nu = 0, nd = 0, nt = 0;
        if (!t_nvs || t_ms - t_nvs > 1000) { t_nvs = t_ms ? t_ms : 1; if (!plat_nvs_bilan(&nu, &nd, &nt)) nt = 0; }
        uint32_t ech = plat_nvs_echecs();
        if (nt) snprintf(t, sizeof t, "Réglages (NVS) : %u %% occupée · %u places libres · %u refus",
                         (unsigned)(nu * 100 / nt), (unsigned)nd, (unsigned)ech);
        else snprintf(t, sizeof t, "Mémoire des réglages : bilan impossible");
        texte(8, y, t, POLICE_11, ech || (nt && nd < 126) ? AMBRE : TXT2);
    }
    bouton(W - 112, 3, 106, 20, "Remise à zéro", B_DIAG_RAZ, 0, POLICE_11, Z_APPUI);
}

// ============================ side menus ==========================================
// Layout for 800 x 480:
//  - main menu (three-line icon, top left): go to the other screens;
//  - controls menu (three-dot icon, top right): the controls of the displayed screen.
// The panel slides in from its edge, the list scrolls by finger; touching beside it closes the menu.
static const int TIR_L = 210, TIR_Y0 = 34;
static int TIR_H_LIGNE = 30;                     // 25 for the Radio menu (8 lines without scrolling)
static int tir_ids[40];                 // action of each line (existing button identifier or E_TIR_ECRAN + screen)
static bool tir_garde[40];              // the line keeps the menu open (setting); otherwise it closes
static int tir_n = 0;
static const int B_TIR_ECRAN = 1000;    // + screen

static bool tir_sous = false;           // "Spectrum and waterfall" sub-page of the Radio controls menu
static void tir_ouvrir(int t) { tiroir = (tiroir == t) ? 0 : t; tir_dec = 0; tir_v = 0; tir_sous = false; tir_t0 = t_ms ? t_ms : 1; }


static void tir_ligne(int *y, int x, int l, const char *t, const char *val, int id, bool garde, bool actif = false)
{
    if (tir_n >= 40) return;
    int i = tir_n++;
    tir_ids[i] = id;
    tir_garde[i] = garde;
    if (*y + TIR_H_LIGNE > TIR_Y0 - 4 && *y < 240) {
        bool ap = tc_appui && !tc_glisse && tc_z.id == B_TIR + i;
        rect_arrondi(x + 6, *y + 2, l - 12, TIR_H_LIGNE - 4, 6, ap ? melange(BTN, TXT, 60) : (actif ? melange(BTN, CYAN, 50) : BTN));
        texte(x + 14, *y + TIR_H_LIGNE / 2 - 8, t, POLICE_13, TXT);
        if (val) texte(x + l - 14, *y + TIR_H_LIGNE / 2 - 7, val, POLICE_11, actif ? CYAN : TXT2, 255, DROITE);
        zone(x + 6, *y + 2, l - 12, TIR_H_LIGNE - 4, B_TIR + i, Z_GLISSE);
    }
    *y += TIR_H_LIGNE;
}
static void tir_titre(int *y, int x, const char *t)
{
    if (*y + 18 > TIR_Y0 - 4 && *y < 240) texte(x + 12, *y + 4, t, POLICE_11, TXT2);
    *y += 18;
}

static void favr_dessin(int x0, int l);
static int tir_photo_x = -1;            // photo button in the title of the open menu

// main menu = 8 tiles, in order of use (the other screens: "More" tile)
static void tir_tuiles(int x0, int l)
{
    struct T { const char *nom; int icone; int id; bool actif; };
    const T t[9] = {
        { "Radio", 0, B_TIR_ECRAN + E_RADIO, ecran == E_RADIO },
        { "Radio FM", 8, B_TIR_ECRAN + E_FM, ecran == E_FM || ecran == E_WEBRADIO || fm::actif() || wr::actif() },
        { "Récepteurs", 1, B_TIR_ECRAN + E_RECEPTEURS, false },
        { "Favoris", 3, B_TIR_ECRAN + 900, false },
        { "Stations AM", 11, B_TIR_ECRAN + E_AMS, ecran == E_AMS },
        { "Carte", 9, B_TIR_ECRAN + E_CARTE, false },
        { "Décodeurs", 4, B_TIR_ECRAN + E_DECODEURS, ecran == E_DECODEURS },
        { "Réglages", 6, B_TIR_ECRAN + E_REGLAGES, false },
        { "Plus", 10, B_TIR_ECRAN + E_MENU, ecran == E_MENU },
    };
    tir_n = 0;
    const int g = 4, tl = (l - 3 * g) / 2, th = 31, y0 = 34;   // 9 tiles; the 10th = FR | EN language; + mode
    for (int k = 0; k < 9; k++) {
        int x = x0 + g + (k % 2) * (tl + g), y = y0 + (k / 2) * (th + g);
        int lt = tl;
        int i = tir_n++;
        tir_ids[i] = t[k].id;
        tir_garde[i] = false;
        bool ap = tc_appui && tc_z.id == B_TIR + i;
        rect_arrondi(x, y, lt, th, 8, ap ? melange(BTN, TXT, 60) : (t[k].actif ? melange(BTN, CYAN, 45) : BTN));
        dessin_tuile(t[k].icone, x + 22.0f, y + th / 2.0f - 1);
        const char *sous = nullptr;
        char f[24];
        if (k == 0 && kw::etat() == kw::ACTIF) { fmt_freq_u(f, sizeof f, cfg::R.freq_khz); sous = f; }
        if (k == 1 && fm::actif()) sous = "en écoute";
        else if (k == 1 && wr::actif()) sous = "webradio";
        if (k == 4) sous = "sûres, 24 h/24";
        texte(x + 42, sous ? y + 1 : y + 8, t[k].nom, POLICE_13, TXT);
        if (sous) texte(x + 42, y + 16, sous, POLICE_11, CYAN);
        zone(x, y, lt, th, B_TIR + i);
    }
    // language, in one touch: flag + FR | EN + flag, the active language highlighted
    {
        int x = x0 + g + tl + g, y = y0 + 4 * (th + g), lh = tl / 2;
        rect_arrondi(x, y, tl, th, 8, BTN);
        contour_arrondi(x, y, tl, th, 8, 1, CYAN);
        for (int c = 0; c < 2; c++) {
            bool on = (c == 1) == tr::en();
            int xc = x + c * lh;
            bool ap = tc_appui && tc_z.id == B_LANG_FR + c;
            if (on || ap) rect_arrondi(xc + 3, y + 3, lh - 6, th - 6, 6, ap ? melange(BTN, TXT, 60) : melange(BTN, CYAN, 70));
            int fx = xc + 8, fy = y + 9;
            if (c == 0) {                                // French flag
                rect(fx, fy, 6, 14, rgb(0, 85, 164)); rect(fx + 6, fy, 6, 14, rgb(255, 255, 255)); rect(fx + 12, fy, 6, 14, rgb(239, 65, 53));
            } else {                                     // simplified British flag
                rect(fx, fy, 18, 14, rgb(1, 33, 105));
                trait(fx, fy, fx + 18, fy + 14, 2.0f, rgb(255, 255, 255)); trait(fx + 18, fy, fx, fy + 14, 2.0f, rgb(255, 255, 255));
                rect(fx, fy + 5, 18, 4, rgb(255, 255, 255)); rect(fx + 7, fy, 4, 14, rgb(255, 255, 255));
                rect(fx, fy + 6, 18, 2, rgb(200, 16, 46)); rect(fx + 8, fy, 2, 14, rgb(200, 16, 46));
            }
            texte(fx + 22, y + 8, c == 0 ? "FR" : "EN", POLICE_13, on ? SOMBRE : TXT);
            zone(xc, y, lh, th, B_LANG_FR + c);
        }
    }
    // navigation mode: Classic | Exploration (the active mode highlighted)
    {
        int x = x0 + g, y = y0 + 5 * (th + g), lt = l - 2 * g, lh = lt / 2;
        rect_arrondi(x, y, lt, th, 8, BTN);
        contour_arrondi(x, y, lt, th, 8, 1, AMBRE);
        const char *const N[2] = { tr::en() ? "Classic" : "Classique", "Exploration" };
        for (int c = 0; c < 2; c++) {
            bool on = (c == 1) == nav_exp;
            int xc = x + c * lh;
            bool ap = tc_appui && tc_z.id == B_NAV_CLASSIQUE + c;
            if (on || ap) rect_arrondi(xc + 3, y + 3, lh - 6, th - 6, 6, ap ? melange(BTN, TXT, 60) : melange(BTN, AMBRE, 80));
            float cx = xc + 16.0f, cy = y + th / 2.0f;
            uint16_t ci = on ? SOMBRE : TXT;
            if (c == 0) { for (int i = 0; i < 3; i++) rect(xc + 9, y + 9 + i * 5, 14, 2, ci); }      // lignes : listes
            else { disque(cx, cy, 4, ci); disque(cx + 9, cy - 6, 2.5f, ci); disque(cx + 9, cy + 6, 2.5f, ci); disque(cx - 8, cy + 4, 2.5f, ci);
                   trait(cx, cy, cx + 9, cy - 6, 1, ci); trait(cx, cy, cx + 9, cy + 6, 1, ci); trait(cx, cy, cx - 8, cy + 4, 1, ci); }   // bulles
            tr::brut++;
            texte(xc + 30, y + 8, N[c], POLICE_13, on ? SOMBRE : TXT);
            tr::brut--;
            zone(xc, y, lh, th, B_NAV_CLASSIQUE + c);
        }
    }
}

static void tiroir_dessin()
{
    if (!tiroir) return;
    if (ecran != E_RADIO && ecran != E_FM && ecran != E_WEBRADIO && ecran != E_MENU && ecran != E_DECODEURS && !((ecran == E_EXPLO || ecran == E_ECOUTE) && tiroir == 1)) { tiroir = 0; return; }
    bool gauche = tiroir == 1;
    int l = tiroir == 3 || tiroir == 1 ? 260 : TIR_L;   // main menu as tiles, wider
    float a = (t_ms - tir_t0) / 140.0f;                 // slides in 140 ms
    if (a > 1) a = 1;
    int x0 = gauche ? (int)(-l + l * a) : (int)(W - l * a);
    rect(0, 0, W, 240, NOIR, (uint8_t)(140 * a));
    zone(0, 0, W, 240, B_TIR_FOND, Z_APPUI);          // touch beside: closes
    if (gauche && (ecran == E_RADIO || ecran == E_FM)) icone_menu_c(W - 29, 3);   // the other menu stays within reach
    if (!gauche && (ecran == E_RADIO || ecran == E_FM)) icone_menu_g(3, 3);
    rect(x0, 0, l, 240, PAN);
    rect(gauche ? x0 + l - 1 : x0, 0, 1, 240, gauche ? CYAN : AMBRE);
    zone(x0, 0, l, 240, B_FAVR_FOND);                   // the panel swallows the touches outside the lines
    const char *titre = tiroir == 1 ? "Menu général" : (tiroir == 3 ? "Favoris rapides" : "Commandes");
    texte(x0 + 12, 7, titre, POLICE_16, gauche ? CYAN : AMBRE);
    bool ap = tc_appui && tc_z.id == B_TIR_FERMER;
    int xf = x0 + l - 32;
    rect_arrondi(xf, 4, 26, 22, 5, ap ? melange(BTN, TXT, 60) : BTN);
    trait(xf + 8, 10, xf + 18, 20, 1.6f, TXT);
    trait(xf + 18, 10, xf + 8, 20, 1.6f, TXT);
    zone(xf - 4, 0, 34, 30, B_TIR_FERMER, Z_APPUI);
    rect(x0, 30, l, 1, LIGNE);
    tir_photo_x = xf - 30;                              // photo button in the menu title
    if (tiroir == 3) { favr_dessin(x0, l); return; }
    if (tiroir == 1) { tir_tuiles(x0, l); return; }

    decoupe(x0, TIR_Y0 - 2, x0 + l, 240);
    // scrolling inertia
    if (!tc_appui || tc_z.id < B_TIR || tc_z.id >= B_TIR + 40) { tir_dec += tir_v; tir_v *= 0.88f; if (fabsf(tir_v) < 0.2f) tir_v = 0; }
    int y = TIR_Y0 - (int)tir_dec;
    tir_n = 0;
    char v[32];
    TIR_H_LIGNE = (ecran == E_RADIO && !tir_sous) ? 22 : 30;   // 9 lines (What to hear first) without scrolling
    // short controls menu, in order of use; the display options are in a sub-page
    if (ecran == E_RADIO && tir_sous) {
        tir_ligne(&y, x0, l, "‹ Retour", nullptr, B_TIR_ECRAN + 906, true);
        tir_ligne(&y, x0, l, "Crêtes du spectre", ospec.crete ? "oui" : "non", B_TIR_ECRAN + 901, true, ospec.crete);
        static const char *MOY[5] = { "non", "x2", "x4", "x8", "x16" };
        tir_ligne(&y, x0, l, "Moyenne du spectre", MOY[ospec.moy % 5], B_TIR_ECRAN + 902, true, ospec.moy);
        tir_ligne(&y, x0, l, "Calage sur le pic", ospec.calage ? "oui" : "non", B_TIR_ECRAN + 903, true, ospec.calage);
        static const char *ETQ[4] = { "non", "EiBi", "commu.", "propres" };
        tir_ligne(&y, x0, l, "Noms des stations", ETQ[cfg::R.etiquettes & 3], B_TIR_ECRAN + 904, true, cfg::R.etiquettes);
        tir_ligne(&y, x0, l, "Vue du spectre", VUE_NOMS[ovue.vue], B_VUE, true);
        tir_ligne(&y, x0, l, "Contraste du waterfall", CONTRASTE_NOMS[ovue.contraste], B_TIR_ECRAN + 907, true);
        tir_ligne(&y, x0, l, "Signal sur 2 minutes", nullptr, B_SMETRE, false, sig_affiche);
    } else if (ecran == E_RADIO) {
        tir_ligne(&y, x0, l, "Quoi écouter ›", nullptr, B_TIR_ECRAN + E_QUOI, false);   // direct access (user request)
        tir_ligne(&y, x0, l, "Mode", cfg::nom_mode(cfg::R.mode), B_MODE, true);
        tir_ligne(&y, x0, l, "Réception", RX_NOMS[orx.reception], B_TIR_ECRAN + 908, true, orx.reception != RX_DIRECT);
        tir_ligne(&y, x0, l, "DSP audio", DSP_NOMS[orx.dsp], B_TIR_ECRAN + 909, true, orx.dsp != 0);
        fmt_hz(v, sizeof v, cfg::R.bp[cfg::R.mode]);
        tir_ligne(&y, x0, l, "Bande passante", v, B_BP, false);
        tir_ligne(&y, x0, l, "Audio : AGC, bruit", nullptr, B_AUDIO, false, panneau_audio);
        fmt_hz(v, sizeof v, cfg::PAS_HZ[cfg::R.pas]);
        tir_ligne(&y, x0, l, "Pas d'accord", v, B_PAS, true);
        tir_ligne(&y, x0, l, fav_existe() ? "Retirer des favoris" : "Ajouter aux favoris", nullptr, B_FAV, true, fav_existe());
        tir_ligne(&y, x0, l, "Spectre et waterfall ›", nullptr, B_TIR_ECRAN + 905, true);
    } else if (ecran == E_FM) {
        tir_ligne(&y, x0, l, "Serveurs FM", nullptr, B_FM_SERVEURS, false);
        tir_ligne(&y, x0, l, "Meilleur serveur", nullptr, B_FM_MEILLEUR, false);
        tir_ligne(&y, x0, l, "Stations trouvées", nullptr, B_FM_TROUVEES, false);
        tir_ligne(&y, x0, l, "Webradios", nullptr, B_FM_WEB, false);
        if (fm::actif()) tir_ligne(&y, x0, l, "Arrêter la FM", nullptr, B_FM_ARRET, false);
    } else if (ecran == E_WEBRADIO) {
        tir_ligne(&y, x0, l, "Serveurs FM", nullptr, B_WR_FM, false);
        if (wr::actif()) tir_ligne(&y, x0, l, "Arrêter la webradio", nullptr, B_WR_STOP, false);
    } else {
        tir_ligne(&y, x0, l, "Favoris", nullptr, B_TIR_ECRAN + 900, false);
    }
    int total = y + (int)tir_dec - TIR_Y0;
    int max_dec = total - (240 - TIR_Y0) + 6;
    if (max_dec < 0) max_dec = 0;
    if (tir_dec < 0) { tir_dec = 0; tir_v = 0; }
    if (tir_dec > max_dec) { tir_dec = (float)max_dec; tir_v = 0; }
    if (max_dec > 0) {                                  // scrollbar
        int hb = (240 - TIR_Y0) * (240 - TIR_Y0) / (total + 6);
        int yb = TIR_Y0 + (int)((240 - TIR_Y0 - hb) * tir_dec / max_dec);
        rect_arrondi(gauche ? x0 + l - 5 : x0 + l - 4, yb, 3, hb, 1, TXT2);
    }
    sans_decoupe();
}

// ---- FM presets (NVS "fmpre6"): 6 slots; touch = listen, long press = save the current station
static void fmpre_enregistrer(int k)
{
    fmpre_charger();
    if (k < 0 || k >= NB_FMPRE) return;
    fm::Info i;
    fm::info(&i);
    if (!fm::actif() || i.mhz < 64 || !i.url[0]) { message("Écoute d'abord une station FM"); return; }
    FmPre &p = fmpre[k];
    p.mhz = i.mhz;
    snprintf(p.url, sizeof p.url, "%s", i.url);
    snprintf(p.nom, sizeof p.nom, "%s", i.serveur);
    snprintf(p.ps, sizeof p.ps, "%s", i.ps);
    plat_nvs_ecrire("fmpre6", fmpre, sizeof fmpre);
    char t[64];
    snprintf(t, sizeof t, "Présélection %d : %.1f MHz enregistrée", k + 1, p.mhz);
    message(t);
}
static float fmpre_attente = 0;          // frequency to request once the server is connected
static void fmpre_rappeler(int k)
{
    fmpre_charger();
    if (k < 0 || k >= NB_FMPRE || fmpre[k].mhz <= 0) { message("Case vide : appui long pour y mettre la station écoutée"); return; }
    fm::Info i;
    fm::info(&i);
    if (fm::actif() && !strcmp(i.url, fmpre[k].url)) fm::accorder(fmpre[k].mhz);
    else {
        if (wr::actif()) wr_arreter();
        kw::deconnecter();
        fm::connecter(fmpre[k].url, fmpre[k].nom);
        fmpre_attente = fmpre[k].mhz;
    }
    if (ecran != E_FM) ouvrir(E_FM);
}
static void fmpre_tic()
{
    if (fmpre_attente <= 0) return;
    if (!fm::actif()) { fmpre_attente = 0; return; }
    fm::Info i;
    fm::info(&i);
    if (i.etat == fm::ACTIF && i.mhz_serveur > 0) { fm::accorder(fmpre_attente); fmpre_attente = 0; }
}

// ---- quick favourites: three tabs (SDR, FM, Web), without leaving the screen; touch = listen
// The favourites stay in their original records (SDR favourites "favoris2", web radios "wrfav"): nothing to migrate,
// nothing lost. The FM presets are new ("fmpre6").
static void favr_dessin(int x0, int l)
{
    static const char *ONG[3] = { "SDR", "FM", "Web" };
    int wo = (l - 24) / 3;
    for (int i = 0; i < 3; i++) bouton(x0 + 8 + i * (wo + 4), 36, wo, 22, ONG[i], B_FAVR_ONG + i, favr_ong == i ? 3 : 0, POLICE_13, Z_APPUI);
    decoupe(x0, 62, x0 + l, 240);
    if (!tc_appui || tc_z.id < B_FAVR || tc_z.id >= B_FAVR + 24) { tir_dec += tir_v; tir_v *= 0.88f; if (fabsf(tir_v) < 0.2f) tir_v = 0; }
    int y = 64 - (int)tir_dec, n = 0;
    char t[64], v[24];
    auto ligne = [&](const char *a, const char *b, bool actif) {
        if (n >= 24) return;
        if (y + 30 > 58 && y < 240) {
            bool ap = tc_appui && !tc_glisse && tc_z.id == B_FAVR + n;
            rect_arrondi(x0 + 6, y + 2, l - 12, 26, 6, ap ? melange(BTN, TXT, 60) : (actif ? melange(BTN, CYAN, 50) : BTN));
            texte(x0 + 12, y + 7, tronquer(a, POLICE_13, l - 90), POLICE_13, TXT);
            if (b) texte(x0 + l - 12, y + 8, b, POLICE_11, AMBRE, 255, DROITE);
            zone(x0 + 6, y + 2, l - 12, 26, B_FAVR + n, Z_GLISSE);
        }
        y += 30;
        n++;
    };
    if (favr_ong == 0) {
        for (int i = 0; i < nfav; i++) {
            fmt_freq(v, sizeof v, favs[i].f, 2);
            snprintf(t, sizeof t, "%s", favs[i].nom[0] ? favs[i].nom : favs[i].hote);
            ligne(t, v, fabs(favs[i].f - cfg::R.freq_khz) < 0.005 && !strcmp(favs[i].hote, cfg::R.hote));
        }
        if (!nfav) texte(x0 + l / 2, 80, "Aucun favori SDR", POLICE_13, TXT2, 255, CENTRE);
    } else if (favr_ong == 1) {
        fmpre_charger();
        fm::Info in;
        fm::info(&in);
        for (int i = 0; i < NB_FMPRE; i++) {
            if (fmpre[i].mhz > 0) {
                snprintf(t, sizeof t, "%d · %s", i + 1, fmpre[i].ps[0] ? fmpre[i].ps : fmpre[i].nom);
                snprintf(v, sizeof v, "%.1f", fmpre[i].mhz);
                ligne(t, v, fm::actif() && fabsf(in.mhz - fmpre[i].mhz) < 0.05f);
            } else {
                snprintf(t, sizeof t, "%d · (vide)", i + 1);
                ligne(t, nullptr, false);
            }
        }
    } else {
        int k = wr::nb_favoris();
        for (int i = 0; i < k && i < 24; i++) ligne(wr::favori(i).nom, nullptr, wr::actif() && !strcmp(wr::en_cours().url, wr::favori(i).url));
        if (!k) texte(x0 + l / 2, 80, "Aucune webradio favorite", POLICE_13, TXT2, 255, CENTRE);
    }
    int max_dec = y + (int)tir_dec - 64 - (240 - 64) + 6;
    if (max_dec < 0) max_dec = 0;
    if (tir_dec < 0) { tir_dec = 0; tir_v = 0; }
    if (tir_dec > max_dec) { tir_dec = (float)max_dec; tir_v = 0; }
    sans_decoupe();
}

static void favr_rappeler(int i)
{
    if (favr_ong == 0) { if (i < nfav) { tiroir = 0; ouvrir_favori(i); } return; }
    if (favr_ong == 1) { tiroir = 0; fmpre_rappeler(i); return; }
    if (i < wr::nb_favoris()) {
        tiroir = 0;
        if (fm::actif()) fm::deconnecter();
        kw::deconnecter();
        wr::jouer(wr::favori(i));
        ouvrir(E_WEBRADIO);
    }
}

static void tiroir_action(int i)
{
    if (i < 0 || i >= tir_n) return;
    int id = tir_ids[i];
    if (!tir_garde[i]) tiroir = 0;
    if (id >= B_TIR_ECRAN) {
        int e = id - B_TIR_ECRAN;
        if (e == 900) { tir_ouvrir(3); return; }
        if (e == 901) { ospec.crete = !ospec.crete; ospec_sauver(); return; }
        if (e == 902) { ospec.moy = (uint8_t)((ospec.moy + 1) % 5); ospec_sauver(); return; }
        if (e == 903) { ospec.calage = !ospec.calage; ospec_sauver(); return; }
        if (e == 904) { cfg::R.etiquettes = (uint8_t)((cfg::R.etiquettes + 1) & 3); cfg::marquer(); kw::regler_etiquettes(); return; }
        if (e == 907) { ovue.contraste = (uint8_t)((ovue.contraste + 1) % 3); ovue_sauver(); wf::contraste(CONTRASTE_DB[ovue.contraste]); return; }
        if (e == 908) { rx_suivant(); return; }
        if (e == 909) { dsp_suivant(); return; }
        if (e == 905 || e == 906) { tir_sous = e == 905; tir_dec = 0; tir_v = 0; return; }
        panneau_audio = false;
        if (e == E_RADIO && nav_exp) exp_radio_complet = true;   // the Radio tile opens the full screen
        if (e == E_WEBRADIO) { ouvrir(E_WEBRADIO); return; }
        ouvrir(e);
        return;
    }
    Zone z = { 0, 0, 1, 1, (int16_t)id, 0, 0, 240 };
    if (id == B_BP) { if (ecran == E_RADIO) bp_popup_jusqua = t_ms + 5000; return; }
    if (id == B_SMETRE) { if (ecran == E_RADIO) sig_affiche = !sig_affiche; return; }
    if (id == B_SCAN_BAS || id == B_SCAN_HAUT) { scan_appui(id == B_SCAN_HAUT ? 1 : -1); return; }
    action(z, 0, 0);
}

static void bouton_photo()
{
    int ses = 0, n = 0;
    bool occ = false;
    plat_capture_etat(&ses, &n, &occ);
    static int n_vu = -1, ses_vue = -1;
    if (n_vu >= 0 && (n != n_vu || ses != ses_vue) && n > 0) {
        char t[64];
        snprintf(t, sizeof t, "Copie d'écran %d enregistrée (session S%04d)", n, ses);
        message(t);
    }
    n_vu = n; ses_vue = ses;
    if (!plat_capture_bouton()) return;
    // window open on top of the screen (bandwidth, audio panel, signal graph): no button,
    // it would hide the end of a slider (screenshot still possible from the web page or the serial monitor)
    // side menu open: the button moves into the menu title (the screenshot shows the menu)
    if (!tiroir && (bp_popup_jusqua || panneau_audio || sig_affiche)) return;
    // on all screens. Radio: on the waterfall (original place). Elsewhere: in the header, just after the
    // title or the tabs, where there is no control (placed at the same spot on all
    // screens, it would hide a menu tile, a settings switch or a list line)
    int x, y, l, h;
    if (tiroir && tir_photo_x >= 0) { x = tir_photo_x; y = 4; l = 26; h = 22; }
    else if (ecran == E_RADIO) { x = 262; y = Y_BOUT + 2; l = 26; h = 22; }       // bottom bar, after "View"
    else if (photo_x >= 0) { x = photo_x; y = 3; l = PHOTO_L; h = 20; }
    else return;
    bool ap = tc_appui && tc_z.id == B_PHOTO;
    rect_arrondi(x, y, l, h, 7, ap ? melange(PAN, TXT, 80) : rgb(10, 16, 30), 205);
    contour_arrondi(x, y, l, h, 7, 1, occ ? AMBRE : LIGNE, 230);
    uint16_t c = occ ? AMBRE : TXT;
    const int dy = (h - 24) / 2;                        // centred icon (20-pixel button in the header)
    contour_arrondi(x + 4, y + dy + 8, 16, 11, 2, 1.4f, c);   // body
    rect(x + 9, y + dy + 5, 6, 3, c);                         // viewfinder
    anneau(x + 12, y + dy + 13.5f, 3.2f, 1.3f, c);            // lens
    if (tiroir) zone(x - 2, 0, l + 4, 30, B_PHOTO, Z_LONG);
    else if (ecran == E_RADIO) zone(x - 3, y - 2, l + 6, h + 4, B_PHOTO, Z_LONG);
    else zone(x - 2, 0, l + 4, 26, B_PHOTO, Z_LONG);          // header: its whole height, without overflowing onto the tabs
}

void image(uint32_t ms)
{
    t_ms = ms;
    ordres_web();
    bp_am_tic();
    scan_tic();
    fs_tic();
    fmpre_tic();                                     // frequency of a preset once connected
    memoire_tic();                                   // DMA memory history
    {   // a write refused by the settings memory shows on the screen
        static uint32_t vus = 0;
        uint32_t e = plat_nvs_echecs();
        if (e != vus) { vus = e; message("Mémoire pleine : réglage non enregistré"); }
    }
    loupe_audio_tic();                               // fine analysis of the sound ("Magnifier" view)
    fb_tic();
    canaux_tic();
    quoi_tic();
    qr_tic();
    mr_tic();
    squelch_tic();
    cw_tic();
    ft8_tic();
    wr_tic();
    sb_tic();
    if (t_opt3 && t_ms - t_opt3 > 2000) { t_opt3 = 0; opt3_sauver(); }
    reprise_tic();
    mem_tic();
    journal_tic();
    signal_tic();
    am_auto_tic();
    nuit_tic();
    molette_bouton();
    bool cw_radio = cw_bandeau_visible();
    if (cw_radio && dec::choisi() != dec::CW) dec::choisir(dec::CW);   // CW listening: the Morse decoder
    dec::actif((ecran == E_ECOUTE && exp_dec_on) || ecran == E_DECODEURS || (t_dec_web && t_ms - t_dec_web < 5000) || cw_radio || (carte_ft8 && ecran == E_CARTE && dec::choisi() == dec::FT8));
    {   // FT8: recorded while it is watched (screen, map or web page); distances from the receiver listened to
        bool f = dec::choisi() == dec::FT8 && kw::etat() == kw::ACTIF && ((ecran == E_ECOUTE && exp_dec_on) || ecran == E_DECODEURS || (t_dec_web && t_ms - t_dec_web < 5000) || (carte_ft8 && ecran == E_CARTE));
        f8::actif(f);
        static uint32_t t_pos = 0;
        if (f && t_ms - t_pos > 5000) { t_pos = t_ms; q_contexte(); f8::position(q_ctx.lat, q_ctx.lon); }
    }
    if (++s_ips_n >= 20) {                           // frames per second (shown in Menu > WiFi)
        s_ips = s_ips_n * 1000.0f / (ms - s_ips_t + 1);
        s_ips_t = ms;
        s_ips_n = 0;
    }
    nz = 0;
    ncur = 0;
    photo_x = -1;
    if (nuit_actif) { ecran_nuit(); goto fin_image; }
    if (sai_etape == 2) goto saisie_seule;           // clavier plein ecran : rien a dessiner dessous (frappe fluide)
    switch (ecran) {
    case E_RADIO: ecran_radio(); break;
    case E_MENU: ecran_menu(); break;
    case E_RECEPTEURS: ecran_recepteurs(); premier_liste = (int)(liste_dec / H_LIGNE); break;
    case E_FREQ: ecran_freq(); break;
    case E_DECODEURS: ecran_decodeurs(); break;
    case E_REGLAGES: ecran_reglages(); break;
    case E_FAVORIS: ecran_favoris(); break;
    case E_WIFI: ecran_wifi(); break;
    case E_FM: ecran_fm(); break;
    case E_FM_LISTE: ecran_fm_liste(); premier_liste = (int)(liste_dec / H_LIGNE); break;
    case E_WEBRADIO: ecran_webradio(); break;
    case E_CANAUX: ecran_canaux(); premier_liste = (int)(liste_dec / H_LIGNE); break;
    case E_FM_TROUVEES: ecran_fm_trouvees(); premier_liste = (int)(liste_dec / 30); break;
    case E_QUOI: ecran_quoi(); premier_liste = (int)(liste_dec / H_LIGNE); break;
    case E_CARTE: ecran_carte(); break;
    case E_DIAG: ecran_diag(); break;
    case E_AMS: ecran_ams(); break;
    case E_NOTES: ecran_notes(); break;
    case E_EXPLO: ecran_explo(); break;
    case E_ECOUTE: ecran_ecoute(); break;
    case E_ACCUEIL: ecran_accueil(); break;
    }
    nav_dessin();
    tiroir_dessin();                                 // side menus on top of the screen
saisie_seule:
    sai_dessin();                                    // rename a favourite (on top of the menus)
    bandeau();                                       // messages above the menus (photo confirmation)
    moniteur_dessin();                               // last, on top of everything
fin_image:
    plat_capture_cadre(fb);                          // screenshot requested: the image as it is, without the photo button
    if (!nuit_actif) bouton_photo();
    nav_apres_image();
    memcpy(zs_prec, zs, sizeof(Zone) * nz);
    nz_prec = nz;
    cfg::sauver();
}

}  // namespace ui

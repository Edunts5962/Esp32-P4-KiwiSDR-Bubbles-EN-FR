// kiwi.cpp - KiwiSDR protocol: commands, messages, sound, waterfall
#include "kiwi.h"
#include "audio.h"
#include "nr.h"
#include "cascade.h"
#include "reglages.h"
#include "iq_local.h"
#include "plateforme.h"
#include "serveurs.h"
#include "fmliste.h"
#include "garde_adpcm.h"
#include "ft8.h"
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

namespace kw {

// ------------------------------------------------------------------ ADPCM
static const int16_t PAS[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
    50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230,
    253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
    1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327,
    3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487,
    12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767 };
static const int8_t AJUST[16] = { -1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8 };

int16_t Adpcm::un(uint8_t code)
{
    int pas = PAS[index];
    index += AJUST[code & 15];
    if (index < 0) index = 0;
    if (index > 88) index = 88;
    int diff = pas >> 3;
    if (code & 1) diff += pas >> 2;
    if (code & 2) diff += pas >> 1;
    if (code & 4) diff += pas;
    if (code & 8) diff = -diff;
    int s = prec + diff;
    if (s > 32767) s = 32767;
    if (s < -32768) s = -32768;
    prec = s;
    return (int16_t)s;
}

// ------------------------------------------------------------------ state
static volatile Etat s_etat = ARRET;
static char s_msg[64] = "Aucun récepteur";
static char s_hote[64] = "", s_nom[48] = "", s_mdp[24] = "";
static uint16_t s_port = 8073;
static bool s_chiffre = false;                  // https (wss) after a redirection from the kiwisdr.com proxy
static int s_proto = cfg::KIWI;                 // KiwiSDR or OpenWebRX
static char s_base[48] = "/";                   // base path of the address (OpenWebRX)
static int s_echecs = 0;                         // failed connection attempts (sound)
static const int MAX_ESSAIS = 3;
static int s_redirections = 0;
static volatile uint32_t s_gen = 0;
static uint32_t s_horodatage = 1;
static bool s_voulu = false;
static bool s_ouvert[2] = { false, false };

static volatile float s_rssi = -127;
static volatile bool s_ovfl = false;
static float s_bw_max = 30000.0f;              // kHz
static float s_foff = 0;                       // kHz
static volatile float s_wf_cf = 7074, s_wf_span = 234.375f;
static int s_limite = 0;
static Adpcm s_adpcm;
// resynchronisation of the compressed sound (like the official KiwiSDR web client)
static GardeAdpcm s_garde;
static int s_comp_prec = -1;                    // last packet compressed (1) or not (0), -1: none
static bool s_att_restart = false;              // "SET reinit" sent: waiting for a packet marked RESTART
static bool s_bascule = false;                  // second attempt: compression turned off then back on
static uint32_t s_t_reinit = 0;
static uint32_t s_resynchros = 0;
static const uint8_t SND_COMPRESSE = 0x10, SND_RESTART = 0x20;
static bool s_compresse = true;
static uint32_t s_octets = 0, s_debit = 0, s_t_debit = 0;
static uint32_t s_t_vie[2] = { 0, 0 };
static uint32_t s_t_ouvert = 0;
static uint32_t s_t_connexion = 0;
static bool s_snd_pret = false, s_wf_pret = false;

// ---- OpenWebRX ----
static int s_ow_etape = 0;                      // 0 handshake, 1 waiting for the configuration, 2 listening
static double s_ow_cf = 0, s_ow_sr = 0;         // centre and width of the band (Hz)
static int s_ow_fft = 0;                        // spectrum points
static bool s_ow_fft_adpcm = false, s_ow_son_adpcm = false;
static double s_ow_f_depart = 0;                // proposed start frequency (Hz)
static char s_ow_m_depart[12] = "";
static char s_ow_profil[64] = "";               // current "sdr|profile"
static Profil *s_prof = nullptr;                // MAX_PROFILS (PSRAM)
static int s_nprof = 0;
static volatile uint32_t s_vprof = 0;
static int s_ow_fs = 0;                         // received sound rate (12,000 or 48,000)
static uint32_t s_ow_trames = 0;
static float *s_bande_db = nullptr;             // NB_BANDE points (PSRAM)
struct Plage { char id[64]; double a, b; };
static PS_TAB(Plage, s_plages, [MAX_PROFILS]);             // ranges of the bands already visited (this receiver)
static int s_nplages = 0;
static float s_rx_lat = 999, s_rx_lon = 999;
struct PlageNom { char nom[48]; double a, b; };
static PS_TAB(PlageNom, s_pnom, [MAX_PROFILS]);            // ranges read in status.json, by full name "sdr profile"
static int s_npnom = 0;
static volatile uint32_t s_vplages = 0;
static volatile bool s_statut_demande = false;
static volatile bool s_pause_mkr = false;
static volatile int s_bande_n = 0;
static volatile uint32_t s_bande_compte = 0;
struct AdpcmSync { int phase = 0, sync = 0, compte = 0, k = 0; uint8_t tampon[8]; Adpcm a, b; };
static AdpcmSync s_ow_dec;

// requests from the interface (applied in tic, network side)
// FT8 in progress (Decoders screen): raw sound for the decoder
static bool s_ft8 = false;
static bool ft8_brut() { return s_ft8; }

static volatile bool d_mod = false, d_wf = false, d_agc = false, d_comp = false, d_bruit = false, d_mkr = false;
static volatile bool s_force = false;          // band measurement: forced view
static volatile float s_force_cf = 0;
static volatile int s_force_zoom = 0;
static int s_wf_zoom = 0;
static uint32_t s_t_mkr = 0;
static uint32_t s_t_mod = 0, s_t_wf = 0;

// queue of the messages to send, per channel
static const int NF = 40, LF = 160;
static char (*s_file)[NF][LF] = nullptr;      // [2][NF][LF] on the heap (PSRAM): 13 KB less in internal memory
static int s_tete[2] = { 0, 0 }, s_queue[2] = { 0, 0 };

static void envoyer(int c, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void envoyer(int c, const char *fmt, ...)
{
    int suiv = (s_queue[c] + 1) % NF;
    if (suiv == s_tete[c] || !s_file) return; // queue full: message lost (should not happen)
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s_file[c][s_queue[c]], LF, fmt, ap);
    va_end(ap);
    s_queue[c] = suiv;
}

static void vider_files()
{
    s_tete[0] = s_queue[0] = s_tete[1] = s_queue[1] = 0;
}

// ------------------------------------------------------------------ connection log
static PS_TAB(LigneJ, s_j, [MAX_J]);
static volatile int s_nj = 0;
static uint32_t s_t_j = 0, s_t_actif = 0, s_t_wf1 = 0;
static bool s_son1 = false;
static volatile int s_jverrou = 0;
static void jv(bool p)
{
    if (p) { while (__atomic_exchange_n(&s_jverrou, 1, __ATOMIC_ACQUIRE)) { } }
    else __atomic_store_n(&s_jverrou, 0, __ATOMIC_RELEASE);
}
static void j_raz()
{
    jv(true);
    s_nj = 0;
    jv(false);
    s_t_j = plat_ms();
    s_t_actif = s_t_wf1 = 0;
    s_son1 = false;
}
// the last "in progress" line takes the given state
static void j_conclure(uint8_t e)
{
    jv(true);
    for (int i = s_nj - 1; i >= 0; i--)
        if (s_j[i].e == J_COURS) { s_j[i].e = e; break; }
    jv(false);
}
static void j_ajout(uint8_t e, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void j_ajout(uint8_t e, const char *fmt, ...)
{
    char t[56];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(t, sizeof t, fmt, ap);
    va_end(ap);
    jv(true);
    if (s_nj > 0 && !strcmp(s_j[s_nj - 1].t, t)) { s_j[s_nj - 1].e = e; jv(false); return; }   // no duplicate
    if (s_nj == MAX_J) { memmove(s_j, s_j + 1, sizeof(LigneJ) * (MAX_J - 1)); s_nj = MAX_J - 1; }
    snprintf(s_j[s_nj].t, sizeof s_j[0].t, "%s", t);
    s_j[s_nj].e = e;
    s_nj = s_nj + 1;
    jv(false);
}

int journal(LigneJ *dst, int nmax)
{
    jv(true);
    int n = s_nj < nmax ? s_nj : nmax;
    memcpy(dst, s_j + (s_nj - n), sizeof(LigneJ) * n);
    jv(false);
    return n;
}

static void etat_msg(Etat e, const char *m);

void echec_ouverture(int c, const char *raison)
{
    if (!s_voulu) return;
    j_conclure(J_ECHEC);
    if (c == SND) s_echecs++;
    int essai = s_echecs < 1 ? 1 : s_echecs;
    char base[56];
    snprintf(base, sizeof base, "%s : %s", c == SND ? "Son" : "Waterfall", raison);
    // the same error already displayed: its attempt number is updated instead of adding a line
    jv(true);
    bool vu = false;
    for (int i = 0; i < s_nj && !vu; i++)
        if (!strncmp(s_j[i].t, base, strlen(base) < 40 ? strlen(base) : 40)) {
            snprintf(s_j[i].t, sizeof s_j[0].t, "%.40s (essai %d/%d)", base, essai, MAX_ESSAIS);
            s_j[i].e = J_ECHEC;
            vu = true;
        }
    jv(false);
    if (!vu) j_ajout(J_ECHEC, "%.40s (essai %d/%d)", base, essai, MAX_ESSAIS);
    if (c == SND && s_echecs >= MAX_ESSAIS) {
        etat_msg(PANNE, "Récepteur injoignable (hors ligne ?)");
        s_voulu = false;
        s_gen = s_gen + 1;
    }
}

bool rediriger(const char *url)
{
    if (!s_voulu || s_redirections >= 3) return false;
    char h[64], base[64];
    uint16_t p = 0;
    bool tls = false;
    if (!fml::analyser_url(url, h, sizeof h, &p, &tls, base, sizeof base)) return false;
    if (s_proto == cfg::OWRX) {                         // "https://host/path/ws/" -> base path "/path/"
        size_t lb = strlen(base);
        if (lb >= 3 && !strcmp(base + lb - 3, "ws/")) base[lb - 3] = 0;
        if (!strcmp(h, s_hote) && p == s_port && tls == s_chiffre && !strcmp(base, s_base)) return false;
        snprintf(s_base, sizeof s_base, "%s", base[0] == '/' ? base : "/");
    } else if (!strcmp(h, s_hote) && p == s_port && tls == s_chiffre) return false;
    s_redirections++;
    snprintf(s_hote, sizeof s_hote, "%s", h);
    s_port = p;
    s_chiffre = tls;
    s_echecs = 0;
    j_conclure(J_ECHEC);
    j_ajout(J_OK, "Redirigé vers %s%s:%u", tls ? "https://" : "", h, (unsigned)p);
    j_ajout(J_COURS, "Connexion à %s:%u", h, (unsigned)p);
    s_gen = s_gen + 1;                                   // the platform reopens both channels
    return true;
}

static void etat_msg(Etat e, const char *m)
{
    if (e == OCCUPE || e == REFUS || e == PANNE || e == PERDU) { j_conclure(J_ECHEC); j_ajout(J_ECHEC, "%s", m); }
    if (e == ACTIF && !s_t_actif) s_t_actif = plat_ms();
    s_etat = e;
    snprintf(s_msg, sizeof s_msg, "%s", m);
}

void init()
{
    s_etat = ARRET;
    if (!s_file) s_file = (char (*)[NF][LF])calloc(2, sizeof(char[NF][LF]));
}

Etat etat() { return s_etat; }
int protocole() { return s_proto; }
const char *message() { return s_msg; }
const char *nom() { return s_nom[0] ? s_nom : s_hote; }
const char *hote() { return s_hote; }
uint16_t port() { return s_port; }
float rssi_dbm() { return s_rssi; }
// REAL geometry of the displayed lines (read in the header of each KiwiSDR line), no longer the
// requested one: the server applies a new centre with a delay (network + one or two lines). Before, the
// board shifted the image and the scale as soon as requested: the lines still on their way were placed at the wrong
// place (staircase lines, cursor never in front of the line). Scale, cursor, touch and measurements use
// these values, so always the same as the image.
static volatile float s_aff_cf = -1, s_aff_span = -1;
static volatile bool s_xbin_ko = false;          // inconsistent header on this server: back to the requested geometry
static int s_xbin_vus = 0, s_xbin_bons = 0;
// maximum zoom announced by the server ("zoom_max", 14 most often): unit of x_bin and allowed zoom
static volatile int s_zoom_max = 14;
static bool geo_reelle() { return s_proto == cfg::KIWI && !s_xbin_ko && s_aff_span > 0; }
float cascade_centre_khz() { return geo_reelle() ? s_aff_cf : s_wf_cf; }
float cascade_largeur_khz() { return geo_reelle() ? s_aff_span : s_wf_span; }
bool cascade_geometrie_reelle() { return geo_reelle(); }
void cascade_demandee(float *cf, int *zoom) { *cf = s_wf_cf; *zoom = s_wf_zoom; }   // (simulator)
static volatile bool s_recentrer = false;         // next computation: window centred on the frequency
void cascade_recentrer() { s_recentrer = true; d_wf = true; }
float bande_max_khz() { return s_bw_max + s_foff; }
float bande_min_khz() { return s_foff; }
uint32_t debit_octets() { return s_debit; }
int limite_minutes() { return s_limite; }
bool surcharge_adc() { return s_ovfl; }
uint32_t generation() { return s_gen; }

static int s_canal = -1, s_nb_cascades = -1;       // announced by the KiwiSDR (W/F channel)

bool journal_visible()
{
    if (!s_nj) return false;
    uint32_t ms = plat_ms();
    if (s_etat == ARRET) return false;
    if (s_etat == ACTIF) {
        if (s_t_wf1 && ms - s_t_wf1 > 1200) return false;                  // the waterfall arrives: show it
        if (s_t_actif && ms - s_t_actif > 10000) return false;             // at most 10 s after the connection
        if (s_canal >= 0 && s_nb_cascades >= 0 && s_canal >= s_nb_cascades && s_t_actif && ms - s_t_actif > 3000)
            return false;                                                   // the "no waterfall" message takes over
    }
    return true;                                                            // connection in progress or failure
}

bool sans_cascade() { return s_etat == ACTIF && s_canal >= 0 && s_nb_cascades >= 0 && s_canal >= s_nb_cascades; }
int canal_rx() { return s_canal; }
int canaux_cascade() { return s_nb_cascades; }

void connecter(const char *hote, uint16_t port, const char *mdp, const char *nom, int proto, bool chiffre, const char *chemin)
{
    s_proto = proto == cfg::OWRX ? cfg::OWRX : cfg::KIWI;
    snprintf(s_base, sizeof s_base, "%s", chemin && chemin[0] == '/' ? chemin : "/");
    s_ow_etape = 0;
    s_ow_cf = s_ow_sr = 0;
    s_ow_profil[0] = 0;
    s_nprof = 0;
    s_nplages = 0;
    s_npnom = 0;
    s_statut_demande = false;
    s_vplages = s_vplages + 1;
    s_rx_lat = s_rx_lon = 999;
    s_force = false;
    s_aff_cf = s_aff_span = -1;                         // new geometry to read in the lines
    s_xbin_ko = false; s_xbin_vus = s_xbin_bons = 0; s_zoom_max = 14;
    s_recentrer = true;
    s_vprof = s_vprof + 1;
    if (s_proto == cfg::KIWI) { s_foff = 0; s_bw_max = 30000.0f; }
    s_redirections = 0;
    s_canal = s_nb_cascades = -1;
    s_chiffre = chiffre;
    s_echecs = 0;
    j_raz();
    j_ajout(J_COURS, "Connexion à %s:%u", hote, (unsigned)port);
    snprintf(s_hote, sizeof s_hote, "%s", hote);
    snprintf(s_nom, sizeof s_nom, "%s", nom ? nom : "");
    snprintf(s_mdp, sizeof s_mdp, "%s", mdp ? mdp : "");
    s_port = port ? port : (s_proto == cfg::OWRX ? (chiffre ? 443 : 80) : 8073);
    s_horodatage = 1000000u + plat_ms() / 10;  // same number for SND and W/F
    s_voulu = true;
    etat_msg(CONNEXION, "Connexion…");
    s_t_connexion = plat_ms();
    s_gen = s_gen + 1;
}

bool relancer(const char *raison)
{
    if (!s_voulu || !s_hote[0]) return false;
    s_horodatage = 1000000u + plat_ms() / 10;          // new SND + W/F pair (the old one may still be busy)
    s_echecs = 0;
    s_canal = s_nb_cascades = -1;
    j_raz();
    j_ajout(J_COURS, "Reconnexion (%s)", raison ? raison : "liaison perdue");
    etat_msg(CONNEXION, "Reconnexion…");
    s_t_connexion = plat_ms();
    s_gen = s_gen + 1;                                  // the platform closes and reopens both channels
    return true;
}

void deconnecter()
{
    s_voulu = false;
    etat_msg(ARRET, "Déconnecté");
    s_gen = s_gen + 1;
}

void regler() { d_mod = true; }
void regler_cascade() { d_wf = true; }
static volatile bool s_wf_lent = false;           // DMA guard: slowest waterfall (fewer packets received)
void cascade_lente(bool oui) { if (s_wf_lent != oui) { s_wf_lent = oui; d_wf = true; } }
bool cascade_lente() { return s_wf_lent; }
void cascade_forcer(float centre_khz, int zoom) { s_force_cf = centre_khz; s_force_zoom = zoom < 0 ? 0 : (zoom > s_zoom_max ? s_zoom_max : zoom); s_force = true; d_wf = true; }
void cascade_liberer() { if (s_force) { s_force = false; d_wf = true; } }
bool cascade_forcee() { return s_force; }
void regler_agc() { d_agc = true; }
void regler_compression() { d_comp = true; }
// UNCOMPRESSED sound by default (like the KiwiSDR web client in high quality); compressed sound
// (4 times less data) only comes back if chosen, or while the DMA guard reports a low reserve.
static volatile bool s_comp_secours = false;
void son_compresse_secours(bool oui) { if (s_comp_secours != oui) { s_comp_secours = oui; d_comp = true; } }
bool son_compresse_secours() { return s_comp_secours; }
static bool comp_voulue() { return cfg::R.adpcm != 0 || s_comp_secours; }
bool son_compresse() { return s_compresse; }
int zoom_max() { return s_zoom_max; }
void regler_bruit() { d_bruit = true; }
static volatile int s_nb_auto = 0;
void anti_parasites_auto(int n) { if (s_nb_auto != n) { s_nb_auto = n; d_bruit = true; } }
void regler_etiquettes() { d_mkr = true; }

// ------------------------------------------------------------------ labels
static PS_TAB(Marqueur, s_mkr, [MAX_MARQUEURS]);
static int s_nmkr = 0;
static volatile uint32_t s_vmkr = 0;
static volatile int s_occupe_mkr = 0;
static void verrou_mkr(bool pris)
{
    if (pris) { while (__atomic_exchange_n(&s_occupe_mkr, 1, __ATOMIC_ACQUIRE)) { } }
    else __atomic_store_n(&s_occupe_mkr, 0, __ATOMIC_RELEASE);
}

int marqueurs(Marqueur *dst, int nmax)
{
    verrou_mkr(true);
    int n = s_nmkr < nmax ? s_nmkr : nmax;
    memcpy(dst, s_mkr, n * sizeof(Marqueur));
    verrou_mkr(false);
    return n;
}
uint32_t version_marqueurs() { return s_vmkr; }

static void cmd_marqueurs()
{
    if (!cfg::R.etiquettes) {
        verrou_mkr(true); s_nmkr = 0; verrou_mkr(false);
        s_vmkr = s_vmkr + 1;
        return;
    }
    static const int DB[4] = { 0, 1, 2, 0 };            // 1 EiBi, 2 community, 3 owner's list
    float a = s_wf_cf - s_wf_span / 2 - s_foff, b = s_wf_cf + s_wf_span / 2 - s_foff;
    // filter_tod=1: only the stations on the air at this time (EiBi)
    envoyer(WF, "SET MARKER db=%d min=%.3f max=%.3f zoom=%d width=1024 eibi_types_mask=0xffffffff filter_tod=1 anti_clutter=0",
            DB[cfg::R.etiquettes & 3], a < 0 ? 0 : a, b, (int)cfg::R.zoom);
}

// "mkr=[{"t":4},{"g":12,"f":7074.000,...,"fl":2,...,"i":"FT8%20...",...},...]"
static void lire_marqueurs(const char *v)
{
    static PS_TAB(Marqueur, tmp, [MAX_MARQUEURS]);
    int n = 0;
    const char *p = v;
    while (n < MAX_MARQUEURS && (p = strchr(p, '{')) != nullptr) {
        const char *fin = strchr(p, '}');
        if (!fin) break;
        const char *f = strstr(p, "\"f\":");
        const char *fl = strstr(p, "\"fl\":");
        const char *id = strstr(p, "\"i\":\"");
        if (f && f < fin && id && id < fin) {
            Marqueur &m = tmp[n];
            m.khz = (float)atof(f + 4) + s_foff;
            int drap = (fl && fl < fin) ? atoi(fl + 5) : 0;
            // KiwiSDR modes: AM AMN USB LSB CW CWN NBFM IQ DRM USN LSN SAM SAU SAL SAS QAM NNFM
            static const uint8_t M[17] = { cfg::AM, cfg::AM, cfg::USB, cfg::LSB, cfg::CW, cfg::CW, cfg::FM, cfg::USB, cfg::AM,
                                           cfg::USB, cfg::LSB, cfg::AM, cfg::AM, cfg::AM, cfg::AM, cfg::AM, cfg::FM };
            int im = (drap & 0xF) | ((drap & 0x40000) ? 0x10 : 0);
            m.mode = im < 17 ? M[im] : cfg::AM;
            const char *s = id + 5;
            int k = 0;
            while (s < fin && *s != '"' && k < (int)sizeof m.nom - 1) {
                if (*s == '%' && s + 2 < fin) {
                    char h[3] = { s[1], s[2], 0 };
                    char c = (char)strtol(h, nullptr, 16);
                    m.nom[k++] = (c == '\n' || c == '\r') ? ' ' : c;
                    s += 3;
                } else {
                    m.nom[k++] = *s++;
                }
            }
            while (k > 0 && ((uint8_t)m.nom[k - 1] & 0xC0) == 0xC0) k--;   // no cut character
            m.nom[k] = 0;
            if (k) n++;
        }
        p = fin + 1;
    }
    verrou_mkr(true);
    memcpy(s_mkr, tmp, n * sizeof(Marqueur));
    s_nmkr = n;
    verrou_mkr(false);
    s_vmkr = s_vmkr + 1;
}

// ------------------------------------------------------------------ EiBi search
static volatile int s_eb_etat = EIBI_RIEN;
static char s_eb_mots[6][24];
static int s_eb_nm = 0;
static float s_eb_pos = 0, s_eb_pas = 1000, s_eb_pas_envoye = 1000, s_eb_fin = 30000;
static bool s_eb_attente = false;
static uint32_t s_eb_t = 0;
static int s_eb_echecs = 0;
static Eibi *s_eb_res = nullptr;               // MAX_EIBI results on the heap (PSRAM)
static int s_eb_n = 0;
static const char *s_eb_err = "";

static uint8_t mode_marqueur(int drap)
{
    // KiwiSDR modes: AM AMN USB LSB CW CWN NBFM IQ DRM USN LSN SAM SAU SAL SAS QAM NNFM
    static const uint8_t M[17] = { cfg::AM, cfg::AM, cfg::USB, cfg::LSB, cfg::CW, cfg::CW, cfg::FM, cfg::USB, cfg::AM,
                                   cfg::USB, cfg::LSB, cfg::AM, cfg::AM, cfg::AM, cfg::AM, cfg::AM, cfg::FM };
    int im = (drap & 0xF) | ((drap & 0x40000) ? 0x10 : 0);
    return im < 17 ? M[im] : cfg::AM;
}

// copies a JSON field "key":"encoded%20text" in clear
static void champ_url(const char *p, const char *fin, const char *cle, char *dst, size_t n)
{
    dst[0] = 0;
    const char *d = strstr(p, cle);
    if (!d || d > fin) return;
    const char *s = d + strlen(cle);
    size_t k = 0;
    while (s < fin && *s != '"' && k + 1 < n) {
        if (*s == '%' && s + 2 < fin) {
            char h[3] = { s[1], s[2], 0 };
            char c = (char)strtol(h, nullptr, 16);
            dst[k++] = (c == '\n' || c == '\r') ? ' ' : c;
            s += 3;
        } else {
            dst[k++] = *s++;
        }
    }
    while (k > 0 && ((uint8_t)dst[k - 1] & 0xC0) == 0xC0) k--;
    dst[k] = 0;
}

bool eibi_chercher(const char *texte)
{
    if (!s_wf_pret || s_proto == cfg::OWRX) return false;
    if (!s_eb_res) s_eb_res = (Eibi *)calloc(MAX_EIBI, sizeof(Eibi));
    if (!s_eb_res) return false;
    char plie[96];
    srv::plier(texte ? texte : "", plie, sizeof plie);
    int nm = 0;
    char *ctx = nullptr;
    for (char *p = strtok_r(plie, " ,;", &ctx); p && nm < 6; p = strtok_r(nullptr, " ,;", &ctx))
        snprintf(s_eb_mots[nm++], sizeof s_eb_mots[0], "%s", p);
    verrou_mkr(true);
    s_eb_nm = nm;
    s_eb_n = 0;
    verrou_mkr(false);
    s_eb_pos = bande_min_khz() < 0 ? 0 : bande_min_khz();
    s_eb_fin = bande_max_khz();
    s_eb_pas = 1000;
    s_eb_attente = false;
    s_eb_echecs = 0;
    s_eb_err = "";
    s_eb_etat = nm ? EIBI_COURS : EIBI_RIEN;
    return true;
}

int eibi_etat(int *avance, const char **err)
{
    if (avance) {
        float t = s_eb_fin > 0 ? s_eb_pos / s_eb_fin : 1;
        *avance = s_eb_etat == EIBI_FINI ? 100 : (int)(100 * (t > 1 ? 1 : t));
    }
    if (err) *err = s_eb_err;
    return s_eb_etat;
}

int eibi_resultats(Eibi *dst, int nmax)
{
    verrou_mkr(true);
    int n = s_eb_n < nmax ? s_eb_n : nmax;
    if (s_eb_res) memcpy(dst, s_eb_res, n * sizeof(Eibi));
    else n = 0;
    verrou_mkr(false);
    return n;
}

static void lire_eibi(const char *v)
{
    const char *p = v;
    while ((p = strchr(p, '{')) != nullptr) {
        const char *fin = strchr(p, '}');
        if (!fin) break;
        const char *f = strstr(p, "\"f\":");
        if (f && f < fin) {
            Eibi e;
            e.khz = (float)atof(f + 4) + s_foff;
            const char *fl = strstr(p, "\"fl\":");
            e.mode = mode_marqueur((fl && fl < fin) ? atoi(fl + 5) : 0);
            champ_url(p, fin, "\"i\":\"", e.nom, sizeof e.nom);
            champ_url(p, fin, "\"n\":\"", e.note, sizeof e.note);
            char brut[100], t[100];
            snprintf(brut, sizeof brut, "%s %s", e.nom, e.note);
            srv::plier(brut, t, sizeof t);
            bool ok = e.nom[0] != 0;
            for (int k = 0; k < s_eb_nm && ok; k++) ok = strstr(t, s_eb_mots[k]) != nullptr;
            if (ok && s_eb_res) {
                verrou_mkr(true);
                bool double_ = false;
                for (int k = 0; k < s_eb_n && !double_; k++)
                    double_ = fabsf(s_eb_res[k].khz - e.khz) < 0.05f && !strcmp(s_eb_res[k].nom, e.nom);
                if (!double_ && s_eb_n < MAX_EIBI) s_eb_res[s_eb_n++] = e;
                verrou_mkr(false);
            }
        }
        p = fin + 1;
    }
    // next slice: narrower if the answer was big, wider if it was small
    size_t l = strlen(v);
    if (l > 30000 && s_eb_pas > 125) s_eb_pas /= 2;
    else if (l < 6000 && s_eb_pas < 4000) s_eb_pas *= 2;
}

static void eibi_avancer(uint32_t ms)
{
    if (s_eb_etat != EIBI_COURS) return;
    if (!s_wf_pret) {
        s_eb_etat = EIBI_ERREUR;
        s_eb_err = "Connexion au récepteur perdue";
        return;
    }
    if (s_eb_attente) {
        if (ms - s_eb_t > 5000) {                       // no answer: next slice
            s_eb_attente = false;
            if (++s_eb_echecs >= 3) {
                s_eb_etat = EIBI_ERREUR;
                s_eb_err = "Le récepteur ne répond pas aux demandes de noms de stations";
                d_mkr = true;
                return;
            }
            s_eb_pos += s_eb_pas_envoye;
        } else {
            return;
        }
    }
    if (s_eb_pos >= s_eb_fin) {
        s_eb_etat = EIBI_FINI;
        d_mkr = true;                                   // puts back the labels of the screen
        return;
    }
    if (ms - s_t_mkr < 300) return;                     // lets a label request in progress go through
    float a = s_eb_pos - s_foff, b = s_eb_pos + s_eb_pas - s_foff;
    envoyer(WF, "SET MARKER db=1 min=%.3f max=%.3f zoom=14 width=1024 eibi_types_mask=0xffffffff filter_tod=1 anti_clutter=0",
            a < 0 ? 0 : a, b);
    s_eb_pas_envoye = s_eb_pas;
    s_eb_attente = true;
    s_eb_t = ms;
    s_t_mkr = ms;
}

int chemins(char *ch0, char *ch1, size_t n)
{
    if (s_proto == cfg::OWRX) {
        snprintf(ch0, n, "%sws/", s_base);
        ch1[0] = 0;
        return 1;
    }
    snprintf(ch0, n, "/%lu/SND", (unsigned long)s_horodatage);
    snprintf(ch1, n, "/%lu/W/F", (unsigned long)s_horodatage);
    return 2;
}

bool cible(char *hote, size_t nh, uint16_t *port, uint32_t *horo, bool *chiffre)
{
    if (!s_voulu || !s_hote[0]) return false;
    snprintf(hote, nh, "%s", s_hote);
    *port = s_port;
    *chiffre = s_chiffre || s_port == 443;
    *horo = s_horodatage;
    return true;
}

// ------------------------------------------------------------------ commands
static void cmd_auth(int c)
{
    envoyer(c, "SET auth t=kiwi p=%s", s_mdp[0] ? s_mdp : "");
}

static volatile int s_sam = 0;
void am_synchrone(int b) { b = b < 0 ? 0 : (b > 3 ? 3 : b); if (s_sam != b) { s_sam = b; d_mod = true; } }
bool am_synchrone() { return s_sam != 0; }
int am_bande() { return s_sam; }
// IQ Expert (demodulation on the board). Requested by the interface; active when the IQ packets arrive.
static volatile bool s_iq_voulu = false;
static volatile uint32_t s_iq_t = 0;               // last IQ packet received (ms)
static iql::Demod s_iq;
static bool iq_mode_ok(int m) { return m == cfg::AM || m == cfg::LSB || m == cfg::USB || m == cfg::CW; }
static volatile int s_nr_local = 0;              // "DX" DSP profile: noise reduction on the board
static volatile bool s_nr_vider = false;
void nr_local(int n) { if (n != s_nr_local) { s_nr_local = n; s_nr_vider = true; } }   // emptied in the network task
int nr_local() { return s_nr_local; }
void iq_expert(bool oui) { if (s_iq_voulu != oui) { s_iq_voulu = oui; d_mod = true; } }
bool iq_expert_voulu() { return s_iq_voulu; }
bool iq_expert_actif() { return s_iq_voulu && s_iq_t && plat_ms() - s_iq_t < 1500; }
float iq_accroche() { return s_iq.accroche(); }
float iq_ecart_hz() { return s_iq.ecart_hz(); }
static volatile int s_agc_seuil = -100, s_gain_man = 50;
void agc_niveaux(int seuil, int gain)
{
    seuil = seuil < -130 ? -130 : (seuil > -60 ? -60 : seuil);
    gain = gain < 0 ? 0 : (gain > 120 ? 120 : gain);
    if (seuil != s_agc_seuil || gain != s_gain_man) { s_agc_seuil = seuil; s_gain_man = gain; d_agc = true; }
}
int agc_seuil() { return s_agc_seuil; }
int gain_manuel() { return s_gain_man; }

static void ow_mod();
static volatile uint32_t s_nb_mod = 0;           // number of "SET mod" sent (sound log)
uint32_t mod_envoyes() { return s_nb_mod; }
// last "SET mod" command sent. The same command is not sent again (each sending made
// the DX DSP re-learn the noise and the guard re-learn the level). A simple frequency move (continuous tuning,
// drag, knob) no longer resets anything; a change of mode, filter or a jump > 3 kHz does.
static char s_dernier_mod[96] = "";
static long long s_mod_cle = -1;                   // mode, filter, sync, IQ of the last command
static int s_mod_mode = -1;
static double s_mod_f = -1;
static volatile bool s_agc_am_lent = false;      // Smart RX: slow AGC with hang in AM
void agc_am_lent(bool oui) { if (s_agc_am_lent != oui) { s_agc_am_lent = oui; d_agc = true; } }
static void cmd_mod()
{
    if (s_proto == cfg::OWRX) { s_nb_mod = s_nb_mod + 1; s_garde.raz(); ow_mod(); return; }
    int bas, haut, m = cfg::R.mode;
    cfg::bande_passante(m, cfg::R.bp[m], &bas, &haut);
    double f = cfg::R.freq_khz - s_foff;       // the protocol wants the "baseband" frequency
    if (m == cfg::CW) f -= cfg::NOTE_CW / 1000.0;   // CW: the displayed station is heard at 500 Hz
    if (f < 0) f = 0;
    if (ft8_brut() && m == cfg::USB) { bas = 100; haut = 3100; }   // FT8: 100 to 3100 Hz (bottom of the band not cut)
    const char *nom = cfg::nom_mode_kiwi(m);
    bool iq = s_iq_voulu && s_proto == cfg::KIWI && iq_mode_ok(m);
    if (iq) {
        // IQ Expert. The server filters (a single sideband in upper/lower synchronous AM), the board demodulates.
        if (m == cfg::AM && s_sam == 2 && bas < -500) bas = -500;
        if (m == cfg::AM && s_sam == 3 && haut > 500) haut = 500;
        nom = "iq";
    } else if (m == cfg::AM && s_sam) {
        static const char *SAM[4] = { "am", "sam", "sau", "sal" };
        nom = SAM[s_sam];
        // a single sideband: the other side is almost closed (the carrier stays in the filter for the phase loop)
        if (s_sam == 2 && bas < -500) bas = -500;
        if (s_sam == 3 && haut > 500) haut = 500;
    }
    char l[96];
    snprintf(l, sizeof l, "SET mod=%s low_cut=%d high_cut=%d freq=%.3f", nom, bas, haut, f);
    if (!strcmp(l, s_dernier_mod)) return;              // nothing changed: nothing to send
    // key: mode, sync, IQ, low and high of the filter (low and high limited to +-30 kHz, 1 Hz step)
    long long cle = ((((long long)m * 4 + (m == cfg::AM ? s_sam : 0)) * 2 + (iq ? 1 : 0)) * 60001LL + (bas + 30000)) * 60001LL + (haut + 30000);
    bool saut = s_mod_cle != cle || s_mod_f < 0 || fabs(f - s_mod_f) > 3.0;
    if (saut) {
        s_garde.raz();                                 // sound level to re-learn
        if (s_nr_local) nr::raz();                     // DX: the noise is re-learnt
    }
    if (m != s_mod_mode) d_agc = true;                 // other mode: the AGC follows (slow in AM Smart RX)
    s_mod_mode = m;
    s_mod_cle = cle;
    s_mod_f = f;
    snprintf(s_dernier_mod, sizeof s_dernier_mod, "%s", l);
    s_nb_mod = s_nb_mod + 1;
    envoyer(SND, "%s", l);
}

static void cmd_agc()
{
    s_garde.raz();                                     // sound level to re-learn
    static const int DECAY[4] = { 1000, 2000, 1000, 300 };   // off / slow / medium / fast
    static const int HANG[4] = { 0, 1, 0, 0 };
    int a = cfg::R.agc & 3;
    if (a && s_agc_am_lent && cfg::R.mode == cfg::AM) a = 1;   // AM in Smart RX: slow + hang (fading)
    if (ft8_brut()) {                                  // FT8: slow AGC without hang (constant-envelope signals)
        envoyer(SND, "SET agc=1 hang=0 thresh=%d slope=6 decay=3000 manGain=%d", s_agc_seuil, s_gain_man);
        return;
    }
    envoyer(SND, "SET agc=%d hang=%d thresh=%d slope=6 decay=%d manGain=%d", a ? 1 : 0, HANG[a], s_agc_seuil, DECAY[a], s_gain_man);
}

// KiwiSDR processing (same commands as its web interface)
static void cmd_bruit()
{
    int nr = cfg::R.nr, notch = cfg::R.notch;
    if (ft8_brut()) nr = notch = 0;                    // FT8: neither noise reduction nor auto-notch (they erase weak signals)
    // the spectral method (strong) cannot filter whistles: with the auto-notch we stay in LMS
    int algo = (nr == 2 && !notch) ? 3 : ((nr || notch) ? 1 : 0);
    envoyer(SND, "SET nr algo=%d", algo);
    if (algo == 1) {                                   // wdsp LMS, KiwiSDR default values
        for (int t = 0; t < 2; t++) {
            envoyer(SND, "SET nr type=%d param=0 pval=64", t);
            envoyer(SND, "SET nr type=%d param=1 pval=16", t);
            envoyer(SND, "SET nr type=%d param=2 pval=0.00008", t);
            envoyer(SND, "SET nr type=%d param=3 pval=0.125", t);
        }
        envoyer(SND, "SET nr type=0 en=%d", nr ? 1 : 0);
        envoyer(SND, "SET nr type=1 en=%d", notch ? 1 : 0);
    } else if (algo == 3) {                            // spectral: gain 0 dB, alpha 0.95, active SNR 30 dB
        envoyer(SND, "SET nr type=0 param=0 pval=1");
        envoyer(SND, "SET nr type=0 param=1 pval=0.95");
        envoyer(SND, "SET nr type=0 param=2 pval=1000");
        envoyer(SND, "SET nr type=0 en=1");
        envoyer(SND, "SET nr type=1 en=0");
    }
    int nbv = cfg::R.nb ? cfg::R.nb : s_nb_auto;
    if (ft8_brut()) nbv = 0;                           // FT8: no noise blanker        // AM auto sets the noise blanker to low
    if (nbv) {                                         // noise blanker: low / medium / high (gate in us, threshold: lower = more cuts)
        static const int PORTE[4] = { 0, 100, 100, 200 }, SEUIL[4] = { 0, 70, 50, 30 };
        int n = nbv > 3 ? 2 : nbv;
        envoyer(SND, "SET nb algo=1");
        envoyer(SND, "SET nb type=0 param=0 pval=%d", PORTE[n]);
        envoyer(SND, "SET nb type=0 param=1 pval=%d", SEUIL[n]);
        envoyer(SND, "SET nb type=0 en=1");
    } else {
        envoyer(SND, "SET nb algo=0");
    }
}

static void calc_cascade()
{
    int z = s_force ? s_force_zoom : cfg::R.zoom;
    if (s_proto == cfg::OWRX) {                        // zoom done by the board: at least 256 spectrum points on the screen
        int zmax = 0;
        while (s_ow_fft >> (zmax + 1) >= 256) zmax++;
        if (z > zmax) z = zmax;
    } else if (z > s_zoom_max) z = s_zoom_max;         // not further than the server
    float span = s_bw_max / (float)(1 << z);
    float cf = s_force ? s_force_cf : (float)cfg::R.freq_khz;
    // FIXED window during tuning (like the KiwiSDR web page): as long as the frequency stays in the middle 70 %,
    // only the cursor moves; the image no longer slides at each step. Re-centred if the frequency nears an
    // edge, if the zoom changes, or on request (drag the waterfall by finger, new station).
    if (!s_force && !s_recentrer && z == s_wf_zoom && s_wf_span > 0 && fabsf(span - s_wf_span) < 1e-4f * span &&
        fabsf((float)cfg::R.freq_khz - s_wf_cf) < 0.35f * span)
        cf = s_wf_cf;
    s_wf_zoom = z;
    // the waterfall does not go outside the receiver band
    if (cf - span / 2 < s_foff) cf = s_foff + span / 2;
    if (cf + span / 2 > s_foff + s_bw_max) cf = s_foff + s_bw_max - span / 2;
    s_wf_span = span;
    s_wf_cf = cf;
}

static void cmd_cascade()
{
    calc_cascade();
    s_recentrer = false;
    if (s_proto == cfg::OWRX) return;
    envoyer(WF, "SET zoom=%d cf=%.3f", s_wf_zoom, s_wf_cf - s_foff);
}

static void params_snd()
{
    envoyer(SND, "SET squelch=0 max=0");
    envoyer(SND, "SET genattn=0");
    envoyer(SND, "SET gen=0 mix=-1");
    envoyer(SND, "SET ident_user=KiwiP4");
    s_dernier_mod[0] = 0; s_mod_cle = -1; s_mod_f = -1; s_mod_mode = -1;   // new session: send everything again
    cmd_mod();
    cmd_agc();
    s_compresse = comp_voulue();
    envoyer(SND, "SET compression=%d", s_compresse ? 1 : 0);
    cmd_bruit();
    envoyer(SND, "SET keepalive");
    s_snd_pret = true;
}

static void params_wf()
{
    cmd_cascade();
    cmd_marqueurs();
    s_t_mkr = plat_ms();
    envoyer(WF, "SET maxdb=-10 mindb=-110");
    envoyer(WF, "SET wf_speed=%d", (int)(cfg::R.wf_vitesse < 1 ? 1 : (cfg::R.wf_vitesse > 4 ? 4 : cfg::R.wf_vitesse)));
    envoyer(WF, "SET wf_comp=0");
    envoyer(WF, "SET interp=13");
    envoyer(WF, "SET keepalive");
    s_wf_pret = true;
}

// ------------------------------------------------------------------ network events
static void ow_ouvert();
void ouvert(int c)
{
    if (c < 0 || c > 1) return;
    if (s_proto == cfg::OWRX) { s_ouvert[c] = true; s_echecs = 0; ow_ouvert(); return; }
    s_ouvert[c] = true;
    if (c == SND) s_echecs = 0;
    jv(true);                                           // "Connecting to ...": succeeded
    for (int i = 0; i < s_nj; i++)
        if (s_j[i].e == J_COURS && !strncmp(s_j[i].t, "Connexion à", 12)) s_j[i].e = J_OK;
    jv(false);
    j_ajout(J_OK, "%s : canal ouvert", c == SND ? "Son" : "Waterfall");
    if (c == SND) j_ajout(J_COURS, "Attente de l'accès…");
    if (c == SND) {
        s_adpcm = Adpcm();
        s_garde.raz();
        s_comp_prec = -1;
        s_att_restart = s_bascule = false;
        s_t_reinit = 0;
        s_snd_pret = false;
        aud::vider();
        s_rssi = -127;
        etat_msg(ATTENTE, "Ouverture de la session…");
        s_t_ouvert = plat_ms();
    } else {
        s_wf_pret = false;
        wf::effacer();
        s_aff_cf = s_aff_span = -1;
    }
    cmd_auth(c);
    s_t_vie[c] = plat_ms();
}

void ferme(int c)
{
    if (c < 0 || c > 1) return;
    bool etait = s_ouvert[c];
    s_ouvert[c] = false;
    if (c == SND) s_snd_pret = false;
    if (c == WF) s_wf_pret = false;
    if (etait && s_voulu && (s_etat == ACTIF || s_etat == ATTENTE))
        etat_msg(PERDU, "Connexion perdue");
}

static void decoder_url(char *s)
{
    char *o = s;
    for (char *p = s; *p; p++) {
        if (*p == '%' && p[1] && p[2]) {
            char h[3] = { p[1], p[2], 0 };
            *o++ = (char)strtol(h, nullptr, 16);
            p += 2;
        } else {
            *o++ = *p;
        }
    }
    *o = 0;
}

static void param(int c, const char *n, char *v)
{
    if (v) decoder_url(v);
    // log of the KiwiSDR messages (except the big configuration blocks)
    if (strncmp(n, "load_", 5) && strcmp(n, "extint_list_json") && strncmp(n, "last_community", 14))
        plat_journal(c ? "W/F" : "SND", n, v);
    if (!strcmp(n, "too_busy")) {
        etat_msg(OCCUPE, "Récepteur plein, réessaie plus tard");
        s_voulu = false; s_gen = s_gen + 1;
    } else if (!strcmp(n, "badp")) {
        int code = v ? atoi(v) : 1;
        if (code == 0) return;                 // badp=0: password accepted
        if (code == 1) etat_msg(REFUS, "Mot de passe refusé ou places réservées");
        else if (code == 5) etat_msg(REFUS, "Une seule connexion par adresse");
        else if (code == 6) etat_msg(REFUS, "Mise à jour en cours, réessaie dans 1 min");
        else etat_msg(REFUS, "Accès refusé par le récepteur");
        s_voulu = false; s_gen = s_gen + 1;
    } else if (!strcmp(n, "down")) {
        etat_msg(PANNE, "Récepteur en maintenance");
        s_voulu = false; s_gen = s_gen + 1;
    } else if (!strcmp(n, "redirect")) {
        // the receiver is full (or has moved) and points to another receiver: go there (3 times at most)
        char url[160] = "", h[64];
        uint16_t p = 0;
        if (v) { snprintf(url, sizeof url, "%s", v); decoder_url(url); }
        if (url[0] && s_redirections < 3 && srv::analyser_adresse(url, h, sizeof h, &p) &&
            (strcmp(h, s_hote) || p != s_port)) {
            s_redirections++;
            char nom[sizeof s_nom], mdp[sizeof s_mdp];
            snprintf(nom, sizeof nom, "%s", s_nom);
            snprintf(mdp, sizeof mdp, "%s", s_mdp);
            int r = s_redirections;
            connecter(h, p, mdp, nom);
            s_redirections = r;
            char m[64];
            snprintf(m, sizeof m, "Redirigé vers %s:%u…", h, (unsigned)p);
            etat_msg(CONNEXION, m);
            j_ajout(J_OK, "Récepteur plein : redirection n°%d", r);
        } else {
            etat_msg(PANNE, "Récepteur plein (redirection impossible)");
            s_voulu = false; s_gen = s_gen + 1;
        }
    } else if (!strncmp(n, "kick", 4) || !strcmp(n, "inactivity_kick") || !strcmp(n, "session_timeout")) {
        etat_msg(PERDU, "Session terminée par le récepteur");
        s_voulu = false; s_gen = s_gen + 1;
    } else if (!strcmp(n, "inactivity_timeout") && v) {
        s_limite = atoi(v);
    } else if (!strcmp(n, "audio_rate") && v && c == SND) {
        envoyer(SND, "SET AR OK in=%d out=%d", atoi(v), aud::FS_SORTIE);
    } else if (!strcmp(n, "sample_rate") && v && c == SND) {
        aud::debit_entree((float)atof(v));
        params_snd();
        jv(true);                                       // "Waiting for access..." becomes "Access granted"
        bool remplace = false;
        for (int i = s_nj - 1; i >= 0 && !remplace; i--)
            if (!strcmp(s_j[i].t, "Attente de l'accès…")) {
                snprintf(s_j[i].t, sizeof s_j[0].t, "Accès accepté, son à %.0f Hz", atof(v));
                s_j[i].e = J_OK;
                remplace = true;
            }
        jv(false);
        if (!remplace) j_ajout(J_OK, "Accès accepté, son à %.0f Hz", atof(v));
        j_ajout(J_COURS, "Attente du son…");
        etat_msg(ACTIF, "En écoute");
    } else if (!strcmp(n, "rx_chan") && v && c == WF) {
        s_canal = atoi(v);
    } else if (!strcmp(n, "wf_chans") && v && c == WF) {
        s_nb_cascades = atoi(v);
    } else if (!strcmp(n, "wf_setup") && c == WF) {
        params_wf();
        if (s_canal >= 0 && s_nb_cascades >= 0) {
            if (s_canal >= s_nb_cascades) j_ajout(J_ECHEC, "Canal %d : pas de waterfall (réservé 1 à %d)", s_canal + 1, s_nb_cascades);
            else { j_ajout(J_OK, "Canal %d : waterfall disponible", s_canal + 1); j_ajout(J_COURS, "Attente du waterfall…"); }
        }
    } else if (!strcmp(n, "zoom_max") && v) {
        int zm = atoi(v);
        if (zm >= 8 && zm <= 20 && zm != s_zoom_max) { s_zoom_max = zm; s_xbin_vus = s_xbin_bons = 0; s_xbin_ko = false; d_wf = true; }
    } else if (!strcmp(n, "bandwidth") && v) {
        float b = (float)atof(v) / 1000.0f;
        if (b > 1000 && b < 70000) s_bw_max = b;
    } else if (!strcmp(n, "freq_offset") && v) {
        s_foff = (float)atof(v);
    } else if (!strcmp(n, "audio_adpcm_state") && v && c == SND) {
        s_adpcm.index = atoi(v);
        const char *k = strchr(v, ',');
        s_adpcm.prec = k ? atoi(k + 1) : 0;
        if (s_adpcm.index < 0 || s_adpcm.index > 88) s_adpcm.index = 0;
    }
}

static void msg(int c, const uint8_t *d, size_t n)
{
    // "MSG" + 1 byte + "name=value name=value ..."
    // big enough for the EiBi search answers (PSRAM on the board)
    static char *buf = nullptr;
    static size_t taille = 0;
    if (!buf) {
        taille = 65536;
        buf = (char *)malloc(taille);
        if (!buf) { taille = 12288; buf = (char *)malloc(taille); }
        if (!buf) return;
    }
    if (n <= 4) return;
    size_t l = n - 4;
    if (l >= taille) l = taille - 1;
    memcpy(buf, d + 4, l);
    buf[l] = 0;
    char *p = buf;
    while (*p) {
        while (*p == ' ') p++;
        if (!*p) break;
        char *fin = strchr(p, ' ');
        if (fin) *fin = 0;
        char *eg = strchr(p, '=');
        char *v = nullptr;
        if (eg) { *eg = 0; v = eg + 1; }
        if (!strcmp(p, "mkr") && v) {                  // raw JSON (names already %xx encoded)
            if (s_eb_attente && s_eb_etat == EIBI_COURS) {
                lire_eibi(v);
                s_eb_attente = false;
                s_eb_echecs = 0;
                s_eb_pos += s_eb_pas_envoye;
            } else {
                lire_marqueurs(v);
            }
        }
        else param(c, p, v);
        if (!fin) break;
        p = fin + 1;
    }
}

// monitor counters (totals, read by another task: a slightly old value does no harm)
static volatile uint32_t s_tot_son = 0, s_t_son = 0, s_tot_wf = 0;
void diag_flux(uint32_t *paquets_son, uint32_t *t_dernier_son_ms, uint32_t *trames_cascade)
{
    *paquets_son = s_tot_son;
    *t_dernier_son_ms = s_t_son;
    *trames_cascade = s_tot_wf;
}

static void son(const uint8_t *d, size_t n)
{
    // "SND" + flags(1) + sequence(4, little-endian) + S-meter(2, big-endian) + data
    if (n < 10) return;
    s_tot_son = s_tot_son + 1;
    s_t_son = plat_ms();
    uint8_t drapeaux = d[3];
    uint16_t sm = (uint16_t)(d[8] << 8 | d[9]);
    s_rssi = 0.1f * sm - 127.0f;
    s_ovfl = (drapeaux & 0x02) != 0;
    const uint8_t *p = d + 10;
    size_t l = n - 10;
    if (drapeaux & 0x08) {                     // IQ (IQ Expert): demodulated on the board
        static int16_t *iqo = nullptr;
        if (!iqo) iqo = (int16_t *)plat_malloc_ps(4096 * sizeof(int16_t));
        if (!iqo || !s_iq_voulu) return;
        s_iq.regler(cfg::R.mode, aud::debit());
        int k = s_iq.decoder(d, n, iqo, 4096);
        if (s_nr_vider) { s_nr_vider = false; nr::vider(); }
        if (k > 0 && s_nr_local && !s_ft8) { nr::niveau(s_nr_local); nr::traiter(iqo, k); }
        if (k > 0) { s_iq_t = plat_ms() | 1; aud::pousser(iqo, k); }
        if (!s_son1 && k > 0) s_son1 = true;
        return;
    }
    // a KiwiSDR packet carries 2048 samples (1024 compressed bytes). The old limit
    // (2046) skipped the last byte of each compressed packet: the decoder kept shifting, hence
    // the silences. Room for 4096 samples, and the whole packet is decoded.
    static const int CAP = 4096;
    static int16_t *ech = nullptr;                    // 8 KB in PSRAM
    if (!ech) ech = (int16_t *)plat_malloc_ps(CAP * sizeof(int16_t));
    if (!ech) return;
    {   // diagnostics: size of the first packet, and missing packets (sequence number)
        static bool vu = false;
        static uint32_t seq_prec = 0, manquants = 0;
        uint32_t seq = (uint32_t)d[4] | (uint32_t)d[5] << 8 | (uint32_t)d[6] << 16 | (uint32_t)d[7] << 24;
        if (!vu) {
            vu = true;
            char m[48];
            snprintf(m, sizeof m, "%u octets, %s", (unsigned)l, (drapeaux & SND_COMPRESSE) ? "compresse" : "brut");
            plat_journal("SND", "paquet", m);
        } else if (seq != seq_prec + 1 && seq > seq_prec) {
            manquants += seq - seq_prec - 1;
            char m[48];
            snprintf(m, sizeof m, "%u paquet(s) manquant(s), %u en tout", (unsigned)(seq - seq_prec - 1), (unsigned)manquants);
            plat_journal("SND", "sequence", m);
            if ((drapeaux & SND_COMPRESSE) && !s_att_restart) {   // compressed sound: a lost packet shifts the decoder
                envoyer(SND, "SET reinit");
                s_att_restart = true;
                s_bascule = false;
                s_t_reinit = plat_ms();
            }
        }
        seq_prec = seq;
    }
    // the decoder starts from zero at the same time as the server encoder
    bool comp = (drapeaux & SND_COMPRESSE) != 0;
    if (drapeaux & SND_RESTART) {              // the server reset its encoder ("SET reinit")
        s_adpcm = Adpcm();
        s_garde.raz();
        if (s_att_restart) { s_att_restart = false; plat_journal("SND", "resynchro", "son compresse recale (RESTART)"); }
    }
    if (s_comp_prec >= 0 && (int)comp != s_comp_prec) {   // switch compressed <-> uncompressed: encoder reset
        s_adpcm = Adpcm();
        s_garde.raz();
        if (comp && s_att_restart && s_bascule) { s_att_restart = s_bascule = false; plat_journal("SND", "resynchro", "son compresse recale (compression coupee puis remise)"); }
    }
    s_comp_prec = comp ? 1 : 0;
    if (drapeaux & 0x05) s_garde.raz();        // new frequency / mode (0x04) or filter (0x01): level to re-learn
    int k = 0;
    if (comp) {                                // compressed: 2 samples per byte
        for (size_t i = 0; i < l && k + 2 <= CAP; i++) {
            ech[k++] = s_adpcm.un(p[i] & 0x0F);
            ech[k++] = s_adpcm.un(p[i] >> 4);
        }
        uint32_t t = plat_ms();
        if (s_att_restart) {
            // while waiting for the realignment: silence (the decoded sound is wrong)
            memset(ech, 0, k * sizeof(int16_t));
            if (t - s_t_reinit > 3000) {
                if (!s_bascule) {              // no RESTART (old server?): compression turned off then back on
                    envoyer(SND, "SET compression=0");
                    envoyer(SND, "SET compression=1");
                    s_bascule = true;
                    s_t_reinit = t;
                    plat_journal("SND", "resynchro", "pas de RESTART : compression coupee puis remise");
                } else {
                    s_att_restart = s_bascule = false;
                    plat_journal("SND", "resynchro", "echec : decocher Audio compresse");
                }
            }
        } else {
            int alerte = s_garde.ajouter(ech, k, s_rssi);
            if (alerte && (!s_t_reinit || t - s_t_reinit > 10000)) {
                envoyer(SND, "SET reinit");
                s_att_restart = true;
                s_bascule = false;
                s_t_reinit = t;
                s_resynchros++;
                char m[64];
                snprintf(m, sizeof m, "%s moy %.0f eff %.0f sat %.0f%% : reinit n%u",
                         alerte == 1 ? "continu" : "faible", s_garde.moyenne, s_garde.efficace,
                         100.0f * s_garde.part_sat, (unsigned)s_resynchros);
                plat_journal("SND", "resynchro", m);
                memset(ech, 0, k * sizeof(int16_t));
                aud::vider();                   // the wrong sound already in the buffer is not played
            }
        }
    } else {
        for (size_t i = 0; i + 1 < l && k < CAP; i += 2) ech[k++] = (int16_t)(p[i] << 8 | p[i + 1]);
    }
    if (s_nr_vider) { s_nr_vider = false; nr::vider(); }
    if (k > 0 && s_nr_local && !s_ft8) { nr::niveau(s_nr_local); nr::traiter(ech, k); }   // not during FT8   // "DX" DSP
    aud::pousser(ech, k);
    if (!s_son1 && k > 0) {
        s_son1 = true;
        jv(true);                                       // "Waiting for sound..." -> received
        for (int i = s_nj - 1; i >= 0; i--)
            if (!strcmp(s_j[i].t, "Attente du son…")) { snprintf(s_j[i].t, sizeof s_j[0].t, "Son reçu"); s_j[i].e = J_OK; break; }
        jv(false);
    }
}

static uint32_t s_diag_wf = 0, s_diag_wf_n = 0, s_diag_autre = 0;
static uint8_t s_diag_debut[8];

void diag_cascade(uint32_t *trames, uint32_t *taille, uint32_t *autres, uint8_t *debut8)
{
    *trames = s_diag_wf;
    *taille = s_diag_wf_n;
    *autres = s_diag_autre;
    memcpy(debut8, s_diag_debut, 8);
    s_diag_wf = 0;
    s_diag_autre = 0;
}

static void cascade(const uint8_t *d, size_t n)
{
    // "W/F" + 1 byte + x_bin(4) + zoom_flags(4) + sequence(4) + data
    s_diag_wf++;
    s_tot_wf = s_tot_wf + 1;
    s_diag_wf_n = (uint32_t)n;
    if (n < 16 + 256) return;
    if (!s_t_wf1) {
        s_t_wf1 = plat_ms();
        jv(true);
        for (int i = s_nj - 1; i >= 0; i--)
            if (!strcmp(s_j[i].t, "Attente du waterfall…")) { snprintf(s_j[i].t, sizeof s_j[0].t, "Waterfall reçu"); s_j[i].e = J_OK; break; }
        jv(false);
    }
    // where does this line start? x_bin = first point, counted in points of the maximum zoom (14: 1024 << 14 points
    // for the whole band of the receiver), zoom in the low 16 bits of the flags. The image is shifted (or cleared if the
    // zoom changes) AT THE MOMENT the first line at the new position arrives, in the same task as the writing.
    uint32_t xb = (uint32_t)d[4] | ((uint32_t)d[5] << 8) | ((uint32_t)d[6] << 16) | ((uint32_t)d[7] << 24);
    uint32_t fz = (uint32_t)d[8] | ((uint32_t)d[9] << 8) | ((uint32_t)d[10] << 16) | ((uint32_t)d[11] << 24);
    int z = (int)(fz & 0xffff);
    const int zm = s_zoom_max;
    bool ok = !s_xbin_ko && z >= 0 && z <= zm;
    float span = ok ? s_bw_max / (float)(1 << z) : 0;
    float cf = ok ? (float)((double)xb * s_bw_max / (1024.0 * (double)(1u << zm))) + s_foff + span / 2 : 0;
    if (ok && (cf < s_foff - span || cf > s_foff + s_bw_max + span)) ok = false;
    // check: when the request is stable, the line must land at the requested place (otherwise this server speaks differently)
    if (ok && s_xbin_vus < 400) {
        s_xbin_vus++;
        if (z == s_wf_zoom && fabsf(cf - s_wf_cf) < span * 0.02f) s_xbin_bons++;
        if (s_xbin_vus == 60 && s_xbin_bons == 0) {
            s_xbin_ko = true; ok = false;
            plat_journal("WF", "entete", "position des lignes incoherente : geometrie demandee");
        }
        if (s_xbin_vus <= 3) {
            char m[80];
            snprintf(m, sizeof m, "zoom %d debut %.3f kHz (demande zoom %d centre %.3f)", z, cf - span / 2, s_wf_zoom, s_wf_cf);
            plat_journal("WF", "ligne", m);
        }
    }
    if (ok) {
        if (s_aff_span <= 0 || fabsf(span - s_aff_span) > 1e-4f * span) {
            wf::effacer();                                  // other zoom: the old lines no longer match
            s_aff_cf = cf; s_aff_span = span;
        } else if (fabsf(cf - s_aff_cf) > 1e-6f) {
            int px = (int)lroundf((s_aff_cf - cf) * wf::L / span);
            if (px) wf::decaler(px);
            s_aff_cf = cf;
        }
    }
    wf::ligne(d + 16, (int)(n - 16));
}

static void ow_recu(const uint8_t *d, size_t n);
void recu(int c, const uint8_t *d, size_t n)
{
    s_octets += n;
    if (s_proto == cfg::OWRX) { if (c == SND) ow_recu(d, n); return; }
    if (n < 3) return;
    if (!memcmp(d, "MSG", 3)) msg(c, d, n);
    else if (!memcmp(d, "SND", 3)) son(d, n);
    else if (!memcmp(d, "W/F", 3)) cascade(d, n);
    else if (c == WF) { s_diag_autre++; memcpy(s_diag_debut, d, n < 8 ? n : 8); }
}

bool sortant(int c, char *buf, size_t n)
{
    if (c < 0 || c > 1 || !s_file || s_tete[c] == s_queue[c]) return false;
    snprintf(buf, n, "%s", s_file[c][s_tete[c]]);
    s_tete[c] = (s_tete[c] + 1) % NF;
    return true;
}

void tic(uint32_t ms)
{
    if (f8::actif() != s_ft8) {                        // entering/leaving FT8: filter, AGC and server processing follow
        s_ft8 = f8::actif();
        d_mod = d_agc = d_bruit = true;
    }
    if (!s_voulu) {
        vider_files();
        if (d_mod || d_wf) { d_mod = false; d_wf = false; calc_cascade(); }   // the display follows anyway
        return;
    }
    // settings requested by the interface (at most 8 per second)
    if (d_mod && s_snd_pret && ms - s_t_mod > 48) {   // up to 20 settings per second (finger tuning)
        d_mod = false;
        s_t_mod = ms;
        cmd_mod();
        if (!d_wf) {
            // the waterfall follows the frequency (same centre as the interface)
            float ancien = s_wf_cf;
            calc_cascade();
            if (fabsf(s_wf_cf - ancien) > 0.0005f) d_wf = true;
            s_wf_cf = ancien;
        }
    }
    if (d_wf && s_wf_pret && ms - s_t_wf > 150) {
        d_wf = false;
        s_t_wf = ms;
        cmd_cascade();
        if (s_proto == cfg::KIWI) envoyer(WF, "SET wf_speed=%d", s_force ? 4 : (s_wf_lent ? 1 : (int)cfg::R.wf_vitesse));
        d_mkr = true;
    } else if (d_wf && !s_wf_pret) {
        calc_cascade();
    }
    if (s_proto == cfg::OWRX) {
        // OpenWebRX: no AGC, no labels, no keepalive to manage here
        d_agc = d_bruit = d_comp = d_mkr = false;
        if (ms - s_t_debit >= 1000) { s_debit = s_octets * 1000 / (ms - s_t_debit + 1); s_octets = 0; s_t_debit = ms; }
        if (s_etat == CONNEXION && ms - s_t_connexion > 20000) etat_msg(PERDU, "Récepteur injoignable, nouvel essai…");
        if (s_etat == ATTENTE && s_ouvert[SND] && ms - s_t_ouvert > 15000 && s_ow_etape < 2)
            etat_msg(PERDU, "Pas de réponse du récepteur");
        return;
    }
    if (d_agc && s_snd_pret) { d_agc = false; cmd_agc(); }
    if (d_bruit && s_snd_pret) { d_bruit = false; cmd_bruit(); }
    // labels: after a change (at most 1 per second) and every 2 minutes (EiBi schedules)
    eibi_avancer(ms);
    if (!s_pause_mkr && s_eb_etat != EIBI_COURS && s_wf_pret && ((d_mkr && ms - s_t_mkr > 1000) || ms - s_t_mkr > 120000)) {
        d_mkr = false;
        s_t_mkr = ms;
        cmd_marqueurs();
    }
    if (d_comp && s_snd_pret) {
        d_comp = false;
        bool c_avant = s_compresse;
        s_compresse = comp_voulue();
        if (c_avant != s_compresse) plat_journal("SND", "compression", s_compresse ? (s_comp_secours ? "son compresse (DMA basse)" : "son compresse (choisi)") : "son brut (non compresse)");
        envoyer(SND, "SET compression=%d", s_compresse ? 1 : 0);
        // the decoder is no longer reset here (if the server was already compressed, it
        // does not reset its encoder: offset). The change of packet type resets it, and
        // when re-enabling, "SET reinit" realigns both sides on the RESTART packet.
        if (s_compresse) {
            envoyer(SND, "SET reinit");
            s_att_restart = true;
            s_bascule = false;
            s_t_reinit = ms;
        }
    }
    for (int c = 0; c < 2; c++) {
        if (s_ouvert[c] && ms - s_t_vie[c] > 2000) {
            s_t_vie[c] = ms;
            envoyer(c, "SET keepalive");
        }
    }
    if (ms - s_t_debit >= 1000) {
        s_debit = s_octets * 1000 / (ms - s_t_debit + 1);
        s_octets = 0;
        s_t_debit = ms;
    }
    // the receiver does not answer at all (the library retries by itself)
    if (s_etat == CONNEXION && ms - s_t_connexion > 20000) etat_msg(PERDU, "Récepteur injoignable, nouvel essai…");
    // the SND session never answered: say so
    if (s_etat == ATTENTE && s_ouvert[SND] && ms - s_t_ouvert > 15000 && !s_snd_pret)
        etat_msg(PERDU, "Pas de réponse du récepteur");
}

// =================================================================== OpenWebRX
// Protocol (source code of OpenWebRX and OpenWebRX+, identical): a single WebSocket "<base>ws/".
//  -> "SERVER DE CLIENT client=openwebrx.js type=receiver"   <- "CLIENT DE SERVER server=openwebrx ..."
//  -> {"type":"connectionproperties","params":{"output_rate":12000,"hd_output_rate":48000}}
//  <- {"type":"config","value":{"center_freq":..., "samp_rate":..., "fft_size":..., "start_freq":..., ...}}
//  -> {"type":"dspcontrol","params":{"offset_freq":..., "mod":"nfm", "low_cut":..., "high_cut":...}}
//  -> {"type":"dspcontrol","action":"start"}
//  <- binary: 1 = spectrum, 2 = sound (12 kHz), 4 = HD sound (48 kHz, wide FM), 6 = HD stereo sound
//  <- {"type":"smeter","value":linear power}, {"type":"profiles","value":[{"id":"sdr|profile","name":...}]}
//  -> {"type":"selectprofile","params":{"profile":"sdr|profile"}}
// Python JSON has spaces after ':' and ',': tolerant reading.

static const char *ow_cle(const char *j, const char *cle)
{
    char motif[40];
    snprintf(motif, sizeof motif, "\"%s\"", cle);
    const char *p = strstr(j, motif);
    if (!p) return nullptr;
    p += strlen(motif);
    while (*p == ' ') p++;
    if (*p != ':') return nullptr;
    p++;
    while (*p == ' ') p++;
    return p;
}

static bool ow_nombre(const char *j, const char *cle, double *v)
{
    const char *p = ow_cle(j, cle);
    if (!p || !((*p >= '0' && *p <= '9') || *p == '-' || *p == '.')) return false;
    *v = atof(p);
    return true;
}

// decoded JSON string (\" \\ \uXXXX -> UTF-8); false if missing
static bool ow_lire_chaine(const char *p, char *dst, size_t n)
{
    if (!p || *p != '"') return false;
    p++;
    size_t k = 0;
    while (*p && *p != '"') {
        uint32_t c = (uint8_t)*p++;
        if (c == '\\' && *p) {
            char e = *p++;
            if (e == 'u') {
                char h[5] = { 0 };
                for (int i = 0; i < 4 && *p; i++) h[i] = *p++;
                c = (uint32_t)strtol(h, nullptr, 16);
            } else c = e == 'n' ? ' ' : (e == 't' ? ' ' : (uint8_t)e);
            char u[4];
            int lu = 0;
            if (c < 0x80) u[lu++] = (char)c;
            else if (c < 0x800) { u[lu++] = (char)(0xC0 | (c >> 6)); u[lu++] = (char)(0x80 | (c & 63)); }
            else { u[lu++] = (char)(0xE0 | (c >> 12)); u[lu++] = (char)(0x80 | ((c >> 6) & 63)); u[lu++] = (char)(0x80 | (c & 63)); }
            if (k + lu < n) { memcpy(dst + k, u, lu); k += lu; }
        } else if (k + 1 < n) {
            dst[k++] = (char)c;
        }
    }
    dst[k] = 0;
    return true;
}

static bool ow_chaine(const char *j, const char *cle, char *dst, size_t n) { return ow_lire_chaine(ow_cle(j, cle), dst, n); }

static const char *ow_nom_mode(int m)
{
    static const char *N[] = { "am", "lsb", "usb", "cw", "nfm", "wfm" };
    return (m >= 0 && m < cfg::NB_MODES) ? N[m] : "am";
}

static int ow_mode_de(const char *m)
{
    if (!strcmp(m, "lsb")) return cfg::LSB;
    if (!strcmp(m, "usb")) return cfg::USB;
    if (!strcmp(m, "cw")) return cfg::CW;
    if (!strcmp(m, "nfm") || !strncmp(m, "dmr", 3) || !strcmp(m, "ysf") || !strcmp(m, "dstar") || !strcmp(m, "nxdn")) return cfg::FM;
    if (!strcmp(m, "wfm") || !strcmp(m, "bcfm")) return cfg::WFM;
    return cfg::AM;
}

static void ow_bande()
{
    // the band (profile) behaves like the coverage of a KiwiSDR with an offset
    s_foff = (float)((s_ow_cf - s_ow_sr / 2) / 1000.0);
    s_bw_max = (float)(s_ow_sr / 1000.0);
}

static void ow_mod()
{
    if (s_ow_etape < 2) return;
    int bas, haut, m = cfg::R.mode;
    cfg::bande_passante_ecran(m, cfg::R.bp[m], &bas, &haut);   // OpenWebRX: filter around the carrier (centred CW)
    long off = lround(cfg::R.freq_khz * 1000.0 - s_ow_cf);
    nr::raz();                                           // other frequency or other mode: the local noise is re-learnt
    envoyer(SND, "{\"type\":\"dspcontrol\",\"params\":{\"offset_freq\":%ld,\"mod\":\"%s\",\"low_cut\":%d,\"high_cut\":%d,\"squelch_level\":-150}}",
            off, ow_nom_mode(m), bas, haut);
}

static void ow_ouvert()
{
    s_ow_etape = 0;
    s_ow_dec = AdpcmSync();
    s_ow_fs = 0;
    s_snd_pret = s_wf_pret = false;
    aud::vider();
    nr::vider();
    wf::effacer();
    s_rssi = -127;
    jv(true);
    for (int i = 0; i < s_nj; i++)
        if (s_j[i].e == J_COURS && !strncmp(s_j[i].t, "Connexion à", 12)) s_j[i].e = J_OK;
    jv(false);
    j_ajout(J_OK, "OpenWebRX : canal ouvert");
    j_ajout(J_COURS, "Attente de l'accès…");
    etat_msg(ATTENTE, "Ouverture de la session…");
    s_t_ouvert = plat_ms();
    envoyer(SND, "SERVER DE CLIENT client=openwebrx.js type=receiver");
    envoyer(SND, "{\"type\":\"connectionproperties\",\"params\":{\"output_rate\":12000,\"hd_output_rate\":48000}}");
}

static bool ow_dans_bande(double khz)
{
    return khz >= (s_ow_cf - s_ow_sr / 2) / 1000.0 && khz <= (s_ow_cf + s_ow_sr / 2) / 1000.0;
}

static void ow_config(const char *j)
{
    double v;
    bool bande = false;
    if (ow_nombre(j, "center_freq", &v)) { s_ow_cf = v; bande = true; }
    if (ow_nombre(j, "samp_rate", &v) && v > 0) { s_ow_sr = v; bande = true; }
    if (ow_nombre(j, "fft_size", &v) && v >= 64) s_ow_fft = (int)v;
    if (ow_nombre(j, "start_freq", &v)) s_ow_f_depart = v;
    char t[64];
    if (ow_chaine(j, "start_mod", t, sizeof t)) snprintf(s_ow_m_depart, sizeof s_ow_m_depart, "%s", t);
    if (ow_chaine(j, "fft_compression", t, sizeof t)) s_ow_fft_adpcm = !strcmp(t, "adpcm");
    if (ow_chaine(j, "audio_compression", t, sizeof t)) s_ow_son_adpcm = !strcmp(t, "adpcm");
    char sdr[32] = "", pr[32] = "";
    bool a = ow_chaine(j, "sdr_id", sdr, sizeof sdr), b = ow_chaine(j, "profile_id", pr, sizeof pr);
    if (a || b) {
        char ancien[64];
        snprintf(ancien, sizeof ancien, "%s", s_ow_profil);
        char *barre = strchr(ancien, '|');
        if (!a && barre) { *barre = 0; snprintf(sdr, sizeof sdr, "%s", ancien); }
        if (!b && barre) snprintf(pr, sizeof pr, "%s", barre + 1);
        snprintf(s_ow_profil, sizeof s_ow_profil, "%s|%s", sdr, pr);
        s_vprof = s_vprof + 1;
    }
    if (!bande || s_ow_sr <= 0 || s_ow_cf <= 0) return;
    ow_bande();
    // frequency outside the band: take the one proposed by the receiver
    if (!ow_dans_bande(cfg::R.freq_khz)) {
        double f = s_ow_f_depart > 0 && ow_dans_bande(s_ow_f_depart / 1000.0) ? s_ow_f_depart / 1000.0 : s_ow_cf / 1000.0;
        cfg::R.freq_khz = f;
        if (s_ow_m_depart[0]) {
            cfg::R.mode = (uint8_t)ow_mode_de(s_ow_m_depart);
            cfg::R.pas = (uint8_t)cfg::pas_par_defaut(cfg::R.mode, f);
        }
        cfg::marquer();
    }
    if (s_ow_profil[0]) {                              // remember the range of this band
        int i = 0;
        while (i < s_nplages && strcmp(s_plages[i].id, s_ow_profil)) i++;
        if (i < MAX_PROFILS) {
            snprintf(s_plages[i].id, sizeof s_plages[i].id, "%s", s_ow_profil);
            s_plages[i].a = (s_ow_cf - s_ow_sr / 2) / 1000.0;
            s_plages[i].b = (s_ow_cf + s_ow_sr / 2) / 1000.0;
            if (i == s_nplages) s_nplages++;
            s_vplages = s_vplages + 1;
        }
    }
    calc_cascade();
    wf::effacer();
    s_bande_n = 0;                                      // new band: spectrum to receive
    if (s_ow_etape < 2) {
        s_ow_etape = 2;
        s_statut_demande = true;                        // ranges of all the bands (status.json)
        s_snd_pret = s_wf_pret = true;
        ow_mod();
        envoyer(SND, "{\"type\":\"dspcontrol\",\"action\":\"start\"}");
        jv(true);
        for (int i = s_nj - 1; i >= 0; i--)
            if (!strcmp(s_j[i].t, "Attente de l'accès…")) { s_j[i].e = J_OK; snprintf(s_j[i].t, sizeof s_j[0].t, "Accès accepté"); break; }
        jv(false);
        j_ajout(J_OK, "Bande %.3f à %.3f MHz", (s_ow_cf - s_ow_sr / 2) / 1e6, (s_ow_cf + s_ow_sr / 2) / 1e6);
        j_ajout(J_COURS, "Attente du son…");
        etat_msg(ACTIF, "En écoute");
        // band chosen last time on this receiver
        if (cfg::R.profil[0] && strcmp(cfg::R.profil, s_ow_profil))
            envoyer(SND, "{\"type\":\"selectprofile\",\"params\":{\"profile\":\"%s\"}}", cfg::R.profil);
    } else {
        ow_mod();                                       // band change: offset recomputed
    }
}

static void ow_profils(const char *j)
{
    if (!s_prof) s_prof = (Profil *)plat_malloc_ps(sizeof(Profil) * MAX_PROFILS);
    if (!s_prof) return;
    const char *p = ow_cle(j, "value");
    int n = 0;
    while (p && n < MAX_PROFILS) {
        const char *o = strchr(p, '{');
        if (!o) break;
        const char *f = strchr(o, '}');
        if (!f) break;
        // copy of the object so as not to read the keys of the next object
        char obj[256];
        size_t l = (size_t)(f - o + 1);
        if (l >= sizeof obj) l = sizeof obj - 1;
        memcpy(obj, o, l);
        obj[l] = 0;
        Profil pr;
        if (ow_chaine(obj, "id", pr.id, sizeof pr.id) && ow_chaine(obj, "name", pr.nom, sizeof pr.nom)) {
            verrou_mkr(true);
            s_prof[n++] = pr;
            verrou_mkr(false);
        }
        p = f + 1;
    }
    verrou_mkr(true);
    s_nprof = n;
    verrou_mkr(false);
    s_vprof = s_vprof + 1;
}

static void ow_position(const char *j)
{
    const char *g = ow_cle(j, "receiver_gps");
    if (!g || *g != '{') return;
    double la, lo;
    if (ow_nombre(g, "lat", &la) && ow_nombre(g, "lon", &lo) && !(la == 47.0 && lo == 19.0) && (la != 0 || lo != 0)) {
        s_rx_lat = (float)la;                          // (47, 19): OpenWebRX default value, not set
        s_rx_lon = (float)lo;
    }
}

static void ow_texte(const char *j)
{
    if (!strncmp(j, "CLIENT DE SERVER", 16)) {
        j_ajout(J_OK, "Serveur OpenWebRX%s", strstr(j, "version=") ? "" : "");
        s_ow_etape = 1;
        return;
    }
    char type[24];
    if (!ow_chaine(j, "type", type, sizeof type)) return;
    if (!strcmp(type, "config")) { ow_position(j); ow_config(j); }
    else if (!strcmp(type, "smeter")) {
        double v;
        if (ow_nombre(j, "value", &v)) s_rssi = v > 1e-20 ? (float)(10.0 * log10(v)) : -127.0f;
    } else if (!strcmp(type, "profiles")) ow_profils(j);
    else if (!strcmp(type, "backoff")) {
        etat_msg(OCCUPE, "Récepteur plein, réessaie plus tard");
        s_voulu = false; s_gen = s_gen + 1;
    } else if (!strcmp(type, "sdr_error")) {
        char m[64] = "Erreur du récepteur";
        ow_chaine(j, "value", m, sizeof m);
        if (strstr(m, "No SDR")) snprintf(m, sizeof m, "Aucune clé SDR disponible");
        etat_msg(PANNE, m);
        s_voulu = false; s_gen = s_gen + 1;
    } else if (!strcmp(type, "receiver_details")) {
        ow_position(j);
        char nom[48];
        if (!s_nom[0] && ow_chaine(j, "receiver_name", nom, sizeof nom)) snprintf(s_nom, sizeof s_nom, "%s", nom);
    }
}

// compressed sound with "SYNC" synchronisation words + encoder state, every 1000 bytes
static int ow_adpcm(const uint8_t *p, size_t l, int16_t *o, int nmax, bool stereo)
{
    AdpcmSync &d = s_ow_dec;
    int k = 0;
    const int lsync = stereo ? 8 : 4;
    for (size_t i = 0; i < l && k < nmax - 2; i++) {
        uint8_t c = p[i];
        switch (d.phase) {
        case 0:
            if (c != (uint8_t)"SYNC"[d.sync++]) d.sync = (c == 'S') ? 1 : 0;
            if (d.sync == 4) { d.k = 0; d.phase = 1; }
            break;
        case 1:
            d.tampon[d.k++] = c;
            if (d.k == lsync) {
                d.a.index = (int16_t)(d.tampon[0] | d.tampon[1] << 8);
                d.a.prec = (int16_t)(d.tampon[2] | d.tampon[3] << 8);
                if (stereo) { d.b.index = (int16_t)(d.tampon[4] | d.tampon[5] << 8); d.b.prec = (int16_t)(d.tampon[6] | d.tampon[7] << 8); }
                if (d.a.index < 0 || d.a.index > 88) d.a.index = 0;
                if (d.b.index < 0 || d.b.index > 88) d.b.index = 0;
                d.compte = 1000;
                d.phase = 2;
            }
            break;
        default:
            if (!stereo) {
                o[k++] = d.a.un(c & 0x0F);
                o[k++] = d.a.un(c >> 4);
            } else if (i + 1 < l) {                  // left then right: keep the average
                int16_t g0 = d.a.un(c & 0x0F), g1 = d.a.un(c >> 4);
                uint8_t c2 = p[++i];
                int16_t d0 = d.b.un(c2 & 0x0F), d1 = d.b.un(c2 >> 4);
                o[k++] = (int16_t)((g0 + d0) / 2);
                o[k++] = (int16_t)((g1 + d1) / 2);
            }
            if (d.compte-- == 0) { d.sync = 0; d.phase = 0; }
            break;
        }
    }
    return k;
}

static void ow_son(const uint8_t *p, size_t l, int fs, bool stereo)
{
    s_tot_son = s_tot_son + 1;
    s_t_son = plat_ms();
    if (fs != s_ow_fs) {                                 // switch wide FM <-> other modes
        s_ow_fs = fs;
        s_ow_dec = AdpcmSync();
        aud::vider();
        aud::debit_entree((float)fs);
    }
    static int16_t *ech = nullptr;
    if (!ech) ech = (int16_t *)plat_malloc_ps(8192 * sizeof(int16_t));
    if (!ech) return;
    int k = 0;
    if (s_ow_son_adpcm) k = ow_adpcm(p, l, ech, 8192, stereo);
    else if (!stereo) for (size_t i = 0; i + 1 < l && k < 8192; i += 2) ech[k++] = (int16_t)(p[i] | p[i + 1] << 8);
    else for (size_t i = 0; i + 3 < l && k < 8192; i += 4) ech[k++] = (int16_t)(((int16_t)(p[i] | p[i + 1] << 8) + (int16_t)(p[i + 2] | p[i + 3] << 8)) / 2);
    if (k <= 0) return;
    // OpenWebRX has no noise reduction: the board does it (not in wide FM, already clean and at 48 kHz)
    nr::niveau(fs < 24000 && !s_ft8 ? cfg::R.nr : 0);   // not during FT8
    nr::traiter(ech, k);
    aud::pousser(ech, k);
    if (!s_son1) {
        s_son1 = true;
        jv(true);
        for (int i = s_nj - 1; i >= 0; i--)
            if (!strcmp(s_j[i].t, "Attente du son…")) { snprintf(s_j[i].t, sizeof s_j[0].t, "Son reçu"); s_j[i].e = J_OK; break; }
        jv(false);
    }
}

// spectrum (dB) -> 1024 points of the displayed part (board zoom), in the format of the KiwiSDR lines
static void ow_spectre(const uint8_t *p, size_t l)
{
    if (s_ow_sr <= 0) return;
    static float *db = nullptr;
    static uint8_t *ligne = nullptr;
    const int NMAX = 65536;
    if (!db) db = (float *)plat_malloc_ps(NMAX * sizeof(float));
    if (!ligne) ligne = (uint8_t *)plat_malloc_ps(1024);
    if (!db || !ligne) return;
    int n = 0;
    if (s_ow_fft_adpcm) {
        Adpcm a;                                         // encoder reset at each spectrum
        const int PAD = 10;                              // COMPRESS_FFT_PAD_N
        int k = 0;
        for (size_t i = 0; i < l; i++) {
            for (int h = 0; h < 2; h++) {
                int16_t v = a.un(h ? p[i] >> 4 : p[i] & 0x0F);
                if (k++ >= PAD && n < NMAX) db[n++] = v / 100.0f;
            }
        }
    } else {
        for (size_t i = 0; i + 3 < l && n < NMAX; i += 4) { float f; memcpy(&f, p + i, 4); db[n++] = f; }
    }
    if (n < 64) return;
    // the whole band, reduced to NB_BANDE points (autoscan)
    if (!s_bande_db) s_bande_db = (float *)plat_malloc_ps(NB_BANDE * sizeof(float));
    if (s_bande_db) {
        for (int k = 0; k < NB_BANDE; k++) {
            int b0 = (int)((long)k * n / NB_BANDE), b1 = (int)((long)(k + 1) * n / NB_BANDE);
            if (b1 <= b0) b1 = b0 + 1;
            float m = -200;
            for (int b = b0; b < b1 && b < n; b++) if (db[b] > m) m = db[b];
            s_bande_db[k] = m;
        }
        s_bande_n = NB_BANDE;
        s_bande_compte = s_bande_compte + 1;
    }
    // waterfall speed: keep one line out of 6, 3, 2 or all
    static const int GARDE[5] = { 3, 6, 3, 2, 1 };
    int g = GARDE[cfg::R.wf_vitesse <= 4 ? cfg::R.wf_vitesse : 2];
    if (++s_ow_trames % g) return;
    double debut = (s_ow_cf - s_ow_sr / 2) / 1000.0;              // kHz of the first point
    double kpp = s_ow_sr / 1000.0 / n;                             // kHz per point
    double a0 = s_wf_cf - s_wf_span / 2;
    for (int k = 0; k < 1024; k++) {
        double f0 = a0 + s_wf_span * k / 1024.0, f1 = a0 + s_wf_span * (k + 1) / 1024.0;
        int b0 = (int)floor((f0 - debut) / kpp), b1 = (int)floor((f1 - debut) / kpp);
        if (b1 <= b0) b1 = b0 + 1;
        float m = -200;
        for (int b = b0; b < b1; b++) if (b >= 0 && b < n && db[b] > m) m = db[b];
        int v = (int)lroundf(m + 268.0f);                          // same scale as the KiwiSDR (dB + 268)
        ligne[k] = (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
    }
    if (!s_t_wf1) {
        s_t_wf1 = plat_ms();
        jv(true);
        for (int i = s_nj - 1; i >= 0; i--)
            if (!strcmp(s_j[i].t, "Attente du waterfall…")) { snprintf(s_j[i].t, sizeof s_j[0].t, "Waterfall reçu"); s_j[i].e = J_OK; break; }
        jv(false);
    }
    s_diag_wf++;
    s_tot_wf = s_tot_wf + 1;
    s_diag_wf_n = (uint32_t)l;
    wf::ligne(ligne, 1024);
}

static void ow_recu(const uint8_t *d, size_t n)
{
    if (n == 0) return;
    if (d[0] == '{' || d[0] == 'C') {                  // text (JSON or handshake)
        static char *buf = nullptr;
        static const size_t T = 65536;
        if (!buf) buf = (char *)malloc(T);
        if (!buf) return;
        size_t l = n < T - 1 ? n : T - 1;
        memcpy(buf, d, l);
        buf[l] = 0;
        ow_texte(buf);
        return;
    }
    switch (d[0]) {
    case 1: ow_spectre(d + 1, n - 1); break;
    case 2: ow_son(d + 1, n - 1, 12000, false); break;
    case 4: ow_son(d + 1, n - 1, 48000, false); break;
    case 6: ow_son(d + 1, n - 1, 48000, true); break;
    default: s_diag_autre++; memcpy(s_diag_debut, d, n < 8 ? n : 8); break;
    }
}

int profils(Profil *dst, int nmax)
{
    verrou_mkr(true);
    int n = s_nprof < nmax ? s_nprof : nmax;
    if (s_prof) memcpy(dst, s_prof, n * sizeof(Profil));
    else n = 0;
    verrou_mkr(false);
    return n;
}

int profil_courant()
{
    for (int i = 0; i < s_nprof; i++) if (s_prof && !strcmp(s_prof[i].id, s_ow_profil)) return i;
    return -1;
}

const char *nom_profil()
{
    int i = profil_courant();
    return i >= 0 ? s_prof[i].nom : "";
}

uint32_t version_profils() { return s_vprof; }

bool plage_profil(const char *id, double *a, double *b)
{
    for (int i = 0; i < s_nplages; i++)
        if (!strcmp(s_plages[i].id, id)) { *a = s_plages[i].a; *b = s_plages[i].b; return true; }
    // otherwise from status.json: the displayed name of a band is "SDR name + space + profile name"
    bool ok = false;
    verrou_mkr(true);
    for (int i = 0; i < s_nprof && s_prof && !ok; i++) {
        if (strcmp(s_prof[i].id, id)) continue;
        for (int k = 0; k < s_npnom; k++)
            if (!strncmp(s_pnom[k].nom, s_prof[i].nom, sizeof s_prof[i].nom - 1)) { *a = s_pnom[k].a; *b = s_pnom[k].b; ok = true; break; }
    }
    verrou_mkr(false);
    return ok;
}

uint32_t version_plages() { return s_vplages + s_vprof; }
void pause_etiquettes(bool pause) { if (s_pause_mkr && !pause) d_mkr = true; s_pause_mkr = pause; }

bool statut_a_demander(char *url, size_t n)
{
    if (!s_statut_demande || s_proto != cfg::OWRX || !s_voulu) return false;
    s_statut_demande = false;
    bool defaut = s_port == (s_chiffre ? 443 : 80);
    if (defaut) snprintf(url, n, "%s://%s%sstatus.json", s_chiffre ? "https" : "http", s_hote, s_base);
    else snprintf(url, n, "%s://%s:%u%sstatus.json", s_chiffre ? "https" : "http", s_hote, (unsigned)s_port, s_base);
    return true;
}

// {"receiver": {..., "gps": {"lat": .., "lon": ..}}, "sdrs": [{"name": "RTL", "type": .., "profiles":
//   [{"name": "2m", "center_freq": 145000000, "sample_rate": 2400000}, ...]}, ...]}
int statut_json(const char *j)
{
    const char *g = ow_cle(j, "gps");
    if (g && *g == '{' && s_rx_lat == 999) {
        double la, lo;
        if (ow_nombre(g, "lat", &la) && ow_nombre(g, "lon", &lo) && !(la == 47.0 && lo == 19.0) && (la != 0 || lo != 0)) { s_rx_lat = (float)la; s_rx_lon = (float)lo; }
    }
    const char *p = ow_cle(j, "sdrs");
    if (!p || *p != '[') return 0;
    PlageNom lu[MAX_PROFILS];
    int n = 0;
    p++;
    while (n < MAX_PROFILS) {
        const char *o = strchr(p, '{');
        if (!o) break;
        char sdr[40] = "";
        ow_chaine(o, "name", sdr, sizeof sdr);
        const char *pr = ow_cle(o, "profiles");
        if (!pr || *pr != '[') break;
        const char *q = pr + 1;
        while (n < MAX_PROFILS) {
            const char *ob = strchr(q, '{'), *fin = strchr(q, ']');
            if (!ob || (fin && fin < ob)) { q = fin ? fin + 1 : q + strlen(q); break; }
            const char *f = strchr(ob, '}');
            if (!f) { q = ob + strlen(ob); break; }
            char obj[256];
            size_t l = (size_t)(f - ob + 1);
            if (l >= sizeof obj) l = sizeof obj - 1;
            memcpy(obj, ob, l);
            obj[l] = 0;
            char nom[40] = "";
            double cf = 0, sr = 0;
            if (ow_chaine(obj, "name", nom, sizeof nom) && ow_nombre(obj, "center_freq", &cf) && ow_nombre(obj, "sample_rate", &sr) && sr > 0) {
                snprintf(lu[n].nom, sizeof lu[n].nom, "%s %s", sdr, nom);
                lu[n].nom[sizeof s_prof[0].nom - 1] = 0;         // same length as the name received through the WebSocket
                lu[n].a = (cf - sr / 2) / 1000.0;
                lu[n].b = (cf + sr / 2) / 1000.0;
                n++;
            }
            q = f + 1;
        }
        const char *suite = strchr(q, '}');                      // end of the SDR object
        if (!suite) break;
        p = suite + 1;
    }
    verrou_mkr(true);
    memcpy(s_pnom, lu, sizeof(PlageNom) * n);
    s_npnom = n;
    verrou_mkr(false);
    s_vplages = s_vplages + 1;
    return n;
}

bool position_recepteur(float *lat, float *lon)
{
    if (s_proto != cfg::OWRX || s_rx_lat == 999) return false;
    *lat = s_rx_lat;
    *lon = s_rx_lon;
    return true;
}

int spectre_bande(const float **db, uint32_t *compte)
{
    if (db) *db = s_bande_db;
    if (compte) *compte = s_bande_compte;
    return (s_proto == cfg::OWRX && s_ow_etape >= 2) ? s_bande_n : 0;
}

void choisir_profil(const char *id)
{
    if (s_proto != cfg::OWRX || !id || !id[0]) return;
    snprintf(cfg::R.profil, sizeof cfg::R.profil, "%s", id);
    cfg::marquer();
    if (s_ow_etape >= 2) envoyer(SND, "{\"type\":\"selectprofile\",\"params\":{\"profile\":\"%s\"}}", id);
}

}  // namespace kw

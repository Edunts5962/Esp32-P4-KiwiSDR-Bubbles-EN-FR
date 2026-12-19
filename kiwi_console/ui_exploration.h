// ui_exploration.h - "Exploration" navigation mode (bubbles), next to the Classic mode
// Included only once in interface.cpp (it uses its drawing tools, its lists and its listening functions).
//
//  - E_EXPLO screen: a bubble in the centre (the open branch) and its bubbles around it. Levels: Listen (root) >
//    Shortwave ("Quoi écouter" bands) > a broadcast band (directory stations); VHF/UHF;
//    safe AM; Favourites; Decoder (turn on / off). The receiver map is the Map screen (dots by
//    listeners, the most followed pulse).
//  - Gestures: touch a branch = open it; touch a station = choose it (bottom of the screen); double touch =
//    listen to it; two fingers held on a bubble = its details card, which disappears on release.
//  - Colours (measured on the receiver waterfall, never guessed): green good reception, orange weak,
//    red nothing received, grey no measurement possible (no receiver, out of coverage, not yet measured).
//  - E_ECOUTE light listening: name, frequency, mini waterfall (drag = tune), - / +, volume; "More
//    settings" opens the full Radio screen.
//  - Back: arrow at the top left, parent bubble on the left, Classic button, tile of the main menu.
// Memory: everything in PSRAM (PS_TAB); the background is redrawn (gradient + ellipses), the animation is limited to
// the ring of the bubble being listened to (8 steps per second: few screen bands sent).

enum { NV_RACINE = 0, NV_HF, NV_VHF, NV_BANDE, NV_AMS, NV_FAV, NV_DEC, NV_RECENTS };
enum { T_BRANCHE = 0, T_SUGG, T_STATION, T_AMS, T_FAV, T_DEC, T_ECRAN, T_RECENT, T_SURPRISE };
enum { C_GRIS = 0, C_ROUGE, C_ORANGE, C_VERT, C_NEUTRE };
enum { SRC_AUCUNE = 0, SRC_KIWI, SRC_OWRX };
enum {
    B_EXP_BULLE = 2000,            // + bulle (0..11)
    B_EXP_CENTRE = 2020, B_EXP_PARENT, B_EXP_CLASSIQUE, B_EXP_BAS, B_EXP_MESURER, B_EXP_ECOUTER,
    B_EXP_MOINS, B_EXP_PLUS, B_EXP_PLUSREG, B_EXP_PAS, B_EXP_MODE, B_EXP_AIDE,
    B_EXP_ACCUEIL, B_EXP_VOL, B_EXP_VOLC, B_EXP_VOLM, B_EXP_VOLP,
};
enum { B_NAV_CLASSIQUE = 966, B_NAV_EXPLO = 967 };   // tile of the main menu

static bool exp_dec_on = false;            // decoder turned on from the bubbles (also decodes on the light listening screen)

struct Bulle {
    char nom[40];
    char sous[40];
    uint8_t type, src;
    int8_t coul;
    int ref;                   // level to open, index of station, favourite, decoder, screen
    double f, a, b;            // frequence (T_STATION), plage (branche « bande »)
    uint8_t mode;
    float poids;               // 0..1 : taille
    int8_t badge;              // number in the badge (-1: none)
    bool ecoute;
    float x, y, r;
};
static const int EXP_MAX = 10;
static PS_TAB(Bulle, exp_b, [EXP_MAX]);
static PS_TAB(quoi::Sugg, exp_sg, [EXP_MAX]);   // the suggestion of each T_SUGG bubble
static int exp_n = 0;
struct ExpNiv { int8_t nv; double a, b; char nom[24]; };
static PS_TAB(ExpNiv, exp_pile, [5]);
static int exp_prof = 0;                   // niveau ouvert = exp_pile[exp_prof]
static int exp_sel = -1;                   // bulle choisie (un toucher)
static uint32_t exp_t_sel = 0, exp_t_constr = 0, exp_t_aide = 0;
static int exp_peek = -1;                  // bubble under the two fingers
static bool exp_peek_on = false;
static int exp_aides = 0;                  // NVS "exp_aide": gesture reminder the first 3 times
static char exp_nom_ecoute[48] = "";       // station chosen in the bubbles (for the light listening)
// band measurement (stations): the waterfall is placed on the band long enough to see the stations
static bool exp_force = false;
static uint32_t exp_force_t = 0, exp_force_n0 = 0;
static float CX_EXP = 204;                 // shifts the time of a slide (bubble pages)
static const float CY_EXP = 106;
// slide a bubble page, volume, central bubble in rhythm with the sound, recent stations
static float exp_ox = 0;                   // horizontal shift during the gesture
static uint32_t exp_anim_t0 = 0;           // arrival of a new page
static int exp_anim_dir = 0;               // -1: comes from the right (going in); +1: from the left (going back)
static bool exp_vol_on = false;            // volume slider open (bubbles)
static uint32_t exp_t_vol = 0;
static int exp_vc_x = 0, exp_vc_l = 1;     // volume slider on the screen (for the finger)
static float exp_niv_son = 0;              // smoothed sound level (central bubble)
static uint32_t exp_t_ecoute = 0;          // listening started from the bubbles: saved in the recents after 4 s
static const int EXP_NREC = 8;
static PS_TAB(Favori, exp_rec, [EXP_NREC]);   // NVS "recents21" (meme format qu'un favori)
static int exp_nrec = -1;                  // -1: not yet read
static bool exp_rec_change = false;
static uint32_t exp_t_rec_ecrit = 0;

static void ouvrir(int e);
static void exp_construire();

// ---------------------------------------------------------------- measurements
// background noise of the waterfall (25th percentile), recomputed when new lines arrive
static float exp_bruit()
{
    static float b = 0;
    static uint32_t n = 0xFFFFFFFF, t = 0;
    static PS_TAB(float, tmp, [wf::L]);
    if (wf::compteur() == n || (t_ms - t < 300 && n != 0xFFFFFFFF)) return b;
    n = wf::compteur();
    t = t_ms;
    memcpy(tmp, wf::spectre(), sizeof(float) * wf::L);
    std::nth_element(tmp, tmp + wf::L / 4, tmp + wf::L);
    b = tmp[wf::L / 4];
    return b;
}
// dB above the noise around f (kHz); -1: not measurable (no waterfall, outside the view)
static float exp_mesure_f(double f, float larg_khz)
{
    if (kw::etat() != kw::ACTIF || kw::sans_cascade() || wf::compteur() < 3) return -1;
    if (exp_force && (t_ms - exp_force_t < 600 || wf::compteur() - exp_force_n0 < 4)) return -1;   // new view not there yet
    if (kw::cascade_forcee() && !exp_force) return -1;                                           // another measurement in progress
    float kpp = khz_par_px();
    if (kpp <= 0) return -1;
    double f0 = kw::cascade_centre_khz() - kw::cascade_largeur_khz() / 2;
    int i = (int)((f - f0) / kpp);
    if (i < 2 || i > wf::L - 3) return -1;
    int d = (int)(larg_khz / 2 / kpp);
    if (d < 1) d = 1;
    if (d > 40) d = 40;
    const float *s = wf::spectre();
    float m = -200;
    for (int k = i - d; k <= i + d; k++) if (k >= 0 && k < wf::L && s[k] > m) m = s[k];
    float v = m - exp_bruit();
    return v < 0 ? 0 : v;
}
static int8_t exp_couleur_db(float db) { return db < 0 ? C_GRIS : (db >= 15 ? C_VERT : (db >= 6 ? C_ORANGE : C_ROUGE)); }
static int8_t exp_couleur_ecoute()
{
    if (kw::etat() != kw::ACTIF) return C_GRIS;
    int sb = signal_bruit();
    if (sb < 0) return C_NEUTRE;
    return sb >= 15 ? C_VERT : (sb >= 6 ? C_ORANGE : C_ROUGE);
}
static uint16_t exp_rgb(int8_t c)
{
    switch (c) {
    case C_VERT: return rgb(34, 197, 94);
    case C_ORANGE: return rgb(245, 158, 11);
    case C_ROUGE: return rgb(239, 68, 68);
    case C_NEUTRE: return rgb(56, 189, 248);
    default: return rgb(112, 122, 140);
    }
}
static int exp_source() { return kw::etat() == kw::ARRET ? SRC_AUCUNE : (cfg::R.proto == cfg::OWRX ? SRC_OWRX : SRC_KIWI); }
static bool exp_kiwi_actif() { return kw::etat() == kw::ACTIF && cfg::R.proto == cfg::KIWI; }

static void exp_liberer_vue()
{
    if (!exp_force) return;
    exp_force = false;
    kw::cascade_liberer();
    wf::effacer();
    span_aff = -1;
}
static void exp_poser_vue(double a, double b)
{
    if (!exp_kiwi_actif() || kw::sans_cascade() || qm_phase) return;
    float bw = kw::bande_max_khz() - kw::bande_min_khz();
    if (bw <= 0) bw = 30000;
    float besoin = (float)(b - a) * 1.15f;
    int z = 0;
    while (z < 14 && bw / (float)(1 << (z + 1)) >= besoin) z++;
    kw::cascade_forcer((float)((a + b) / 2), z);
    exp_force = true;
    exp_force_t = t_ms;
    exp_force_n0 = wf::compteur();
}

// ---------------------------------------------------------------- niveaux
static Bulle &exp_ajout(const char *nom, const char *sous, uint8_t type, int ref, float poids, int8_t coul, uint8_t src)
{
    Bulle &b = exp_b[exp_n < EXP_MAX ? exp_n++ : EXP_MAX - 1];
    memset(&b, 0, sizeof b);
    snprintf(b.nom, sizeof b.nom, "%s", nom);
    snprintf(b.sous, sizeof b.sous, "%s", sous ? sous : "");
    b.type = type; b.ref = ref; b.poids = poids; b.coul = coul; b.src = src; b.badge = -1;
    return b;
}
static const char *exp_titre(int nv)
{
    switch (nv) {
    case NV_HF: return "Ondes courtes";
    case NV_VHF: return "VHF / UHF";
    case NV_AMS: return "AM sûres";
    case NV_FAV: return "Favoris";
    case NV_DEC: return "Décodeur";
    case NV_RECENTS: return "Récents";
    case NV_BANDE: return exp_pile[exp_prof].nom;
    default: return "Écouter";
    }
}
static void exp_ouvrir_niv(int nv, double a = 0, double b = 0, const char *nom = "")
{
    if (exp_prof >= 4) return;
    exp_liberer_vue();
    exp_prof++;
    exp_pile[exp_prof].nv = (int8_t)nv;
    exp_pile[exp_prof].a = a; exp_pile[exp_prof].b = b;
    snprintf(exp_pile[exp_prof].nom, sizeof exp_pile[exp_prof].nom, "%s", nom);
    exp_sel = -1;
    if (nv == NV_BANDE) exp_poser_vue(a, b);
    if ((nv == NV_HF || nv == NV_VHF) && !qm_phase) { q_cat = nv == NV_HF ? quoi::OC : quoi::VHF; }
    exp_t_constr = 0;
    exp_construire();
    exp_anim_t0 = t_ms ? t_ms : 1; exp_anim_dir = -1;      // the page comes from the right
}
static void exp_retour_niv()
{
    exp_liberer_vue();
    if (exp_prof > 0) exp_prof--;
    exp_sel = -1;
    exp_t_constr = 0;
    exp_construire();
    exp_anim_t0 = t_ms ? t_ms : 1; exp_anim_dir = 1;       // the page comes back from the left
}
// bubbles home (home button), wherever you are
static void exp_accueil()
{
    exp_liberer_vue();
    exp_prof = 0;
    exp_pile[0].nv = NV_RACINE;
    exp_sel = -1;
    exp_t_constr = 0;
    exp_construire();
    exp_anim_t0 = t_ms ? t_ms : 1; exp_anim_dir = 1;
    aller(E_EXPLO);
}

// ---- recent stations (8, same format as a favourite; NVS written at most every 2 min)
static void exp_rec_lire()
{
    if (exp_nrec >= 0) return;
    exp_nrec = 0;
    size_t n = plat_nvs_taille("recents21");
    if (n && n % sizeof(Favori) == 0 && n <= sizeof(Favori) * EXP_NREC && plat_nvs_lire("recents21", &exp_rec[0], n)) exp_nrec = (int)(n / sizeof(Favori));
    for (int i = 0; i < exp_nrec; i++) { exp_rec[i].hote[63] = 0; exp_rec[i].nom[47] = 0; exp_rec[i].mdp[23] = 0; exp_rec[i].chemin[47] = 0; if (exp_rec[i].mode >= cfg::NB_MODES) exp_rec[i].mode = cfg::AM; }
}
static void exp_rec_ajouter()
{
    exp_rec_lire();
    if (!cfg::R.hote[0]) return;
    Favori f;
    memset(&f, 0, sizeof f);
    f.f = cfg::R.freq_khz;
    f.mode = cfg::R.mode;
    f.bp = cfg::R.mode == cfg::WFM ? 0 : cfg::R.bp[cfg::R.mode];
    f.port = cfg::R.port;
    f.libre = (uint8_t)((cfg::R.proto == cfg::OWRX ? 1 : 0) | (cfg::R.chiffre ? 2 : 0));
    snprintf(f.hote, sizeof f.hote, "%s", cfg::R.hote);
    snprintf(f.nom, sizeof f.nom, "%s", exp_nom_ecoute[0] ? exp_nom_ecoute : cfg::R.nom);
    snprintf(f.mdp, sizeof f.mdp, "%s", cfg::R.proto == cfg::OWRX ? "" : cfg::R.mdp);
    snprintf(f.chemin, sizeof f.chemin, "%s", cfg::R.proto == cfg::OWRX ? cfg::R.chemin : "");
    int k = 0;
    while (k < exp_nrec && !(fabs(exp_rec[k].f - f.f) < 1.0 && !strcmp(exp_rec[k].hote, f.hote))) k++;
    if (k == exp_nrec) { if (exp_nrec < EXP_NREC) exp_nrec++; k = exp_nrec - 1; }
    for (int i = k; i > 0; i--) exp_rec[i] = exp_rec[i - 1];
    exp_rec[0] = f;
    exp_rec_change = true;
}
static bool exp_fav_attente = false;       // long press: add to favourites once the listening has started
static uint32_t exp_t_fav = 0;
static void exp_rec_tic()
{
    if (exp_t_ecoute && kw::etat() == kw::ACTIF && t_ms - exp_t_ecoute > 4000) { exp_rec_ajouter(); exp_t_ecoute = 0; }
    if (exp_t_ecoute && t_ms - exp_t_ecoute > 30000) exp_t_ecoute = 0;
    if (exp_rec_change && (!exp_t_rec_ecrit || t_ms - exp_t_rec_ecrit > 120000)) {
        exp_rec_change = false;
        exp_t_rec_ecrit = t_ms ? t_ms : 1;
        plat_nvs_ecrire("recents21", &exp_rec[0], sizeof(Favori) * exp_nrec);
    }
    if (exp_fav_attente && kw::etat() == kw::ACTIF && t_ms - exp_t_fav > 1500) {
        exp_fav_attente = false;
        int n0 = nfav;
        fav_ajouter();
        if (nfav > n0) sai_ouvrir_fav(nfav - 1);
    }
    if (exp_fav_attente && t_ms - exp_t_fav > 30000) exp_fav_attente = false;
}
// a favourite or a recent: readable name (given name, otherwise the frequency) and 2nd line (frequency, or the receiver place)
static void exp_nom_fav(const Favori &f, char *nom, size_t ln, char *sous, size_t ls)
{
    char fr[24];
    if (f.f >= 30000) snprintf(fr, sizeof fr, "%.3f MHz", f.f / 1000.0);
    else if (fabs(f.f - round(f.f)) < 0.05) snprintf(fr, sizeof fr, "%.0f kHz", f.f);
    else snprintf(fr, sizeof fr, "%.1f kHz", f.f);
    bool serveur = !f.nom[0] || strstr(f.nom, "SDR") || strchr(f.nom, '|') || !strcmp(f.nom, f.hote) || strlen(f.nom) > 24;
    if (!serveur) { snprintf(nom, ln, "%s", f.nom); snprintf(sous, ls, "%s", fr); return; }
    snprintf(nom, ln, "%s", fr);
    const char *p = strrchr(f.nom, '|');
    const char *q = p ? p + 1 : (f.nom[0] ? f.nom : f.hote);
    while (*q == ' ') q++;
    snprintf(sous, ls, "%s", q);
    char *t = strstr(sous, " - "); if (t && t > sous) *t = 0;        // "Evergem - Belgium": the town
    t = strchr(sous, ','); if (t && t > sous) *t = 0;
    if (!p && !strcmp(q, f.hote)) { t = strchr(sous, '.'); if (t && t > sous) *t = 0; }
}

// a "Quoi écouter" suggestion: its colour from the band measurement (15 min) or the current listening
static int8_t exp_couleur_sugg(const quoi::Sugg &s, int *sig)
{
    *sig = -1;
    if (kw::etat() == kw::ACTIF && cfg::R.freq_khz >= s.a - 0.5 && cfg::R.freq_khz <= s.b + 0.5) return exp_couleur_ecoute();
    if (q_mes_valide())
        for (int k = 0; k < nq_mes; k++)
            if (q_mes[k].a == s.a && q_mes[k].b == s.b) {
                *sig = q_mes[k].sig;
                if (s.a == s.b) return q_mes[k].sig > 0 ? C_VERT : C_ROUGE;
                return q_mes[k].sig >= 4 ? C_VERT : (q_mes[k].sig > 0 ? C_ORANGE : C_ROUGE);
            }
    if (s.a == s.b) { float db = exp_mesure_f(s.f, 3); if (db >= 0) return exp_couleur_db(db); }
    return C_GRIS;
}
static int exp_stations_dans(double a, double b, int *idx, int nmax)
{
    int n = 0;
    for (int i = 0; i < sta::nb() && n < nmax; i++) {
        const sta::Station *s = sta::station(i);
        if (s->khz < a || s->khz > b) continue;
        bool deja = false;
        for (int k = 0; k < n && !deja; k++) deja = fabsf(sta::station(idx[k])->khz - s->khz) < 1.0f;
        if (!deja) idx[n++] = i;
    }
    return n;
}

static void exp_niv_racine()
{
    char s[40];
    // Ondes courtes : KiwiSDR, 0 a 30 MHz
    {
        int8_t c = C_GRIS;
        if (exp_source() == SRC_KIWI && kw::etat() == kw::ACTIF) c = exp_couleur_ecoute();
        else if (q_mes_valide()) { int mx = 0; for (int k = 0; k < nq_mes; k++) if (q_mes[k].sig > mx) mx = q_mes[k].sig; c = mx >= 4 ? C_VERT : (mx > 0 ? C_ORANGE : C_ROUGE); }
        snprintf(s, sizeof s, "0–30 MHz");
        Bulle &b = exp_ajout("Ondes courtes", s, T_BRANCHE, NV_HF, 1.0f, c, SRC_KIWI);
        b.ecoute = exp_source() == SRC_KIWI && cfg::R.freq_khz < 30000;
    }
    {
        int8_t c = exp_source() == SRC_OWRX ? exp_couleur_ecoute() : C_GRIS;
        Bulle &b = exp_ajout("VHF / UHF", "> 30 MHz", T_BRANCHE, NV_VHF, 0.6f, c, SRC_OWRX);
        b.ecoute = exp_source() == SRC_OWRX;
    }
    {
        int on = 0;
        for (int i = 0; i < ams::nb(); i++) on += ams::a_lantenne(ams::station(i), plat_epoch());
        snprintf(s, sizeof s, "%d à l'antenne", on);
        exp_ajout("AM sûres", s, T_BRANCHE, NV_AMS, 0.55f, C_NEUTRE, SRC_KIWI);
    }
    {
        snprintf(s, sizeof s, "%d", nfav);
        exp_ajout("Favoris", s, T_BRANCHE, NV_FAV, 0.45f, C_NEUTRE, SRC_AUCUNE);
    }
    {
        exp_rec_lire();
        snprintf(s, sizeof s, "%d", exp_nrec);
        exp_ajout("Récents", s, T_BRANCHE, NV_RECENTS, 0.45f, exp_nrec ? C_NEUTRE : C_GRIS, SRC_AUCUNE);
    }
    exp_ajout("Surprise", "au hasard", T_SURPRISE, 0, 0.5f, C_NEUTRE, SRC_KIWI);
    {
        snprintf(s, sizeof s, "carte · %d", srv::nb_publics() + srv::nb_perso());
        exp_ajout("Récepteurs", s, T_ECRAN, E_CARTE, 0.8f, C_NEUTRE, SRC_AUCUNE);
    }
    {
        static const char *const D[dec::NB] = { "CW", "RTTY", "FAX", "FT8" };
        exp_ajout("Décodeur", exp_dec_on ? D[dec::choisi() % dec::NB] : "arrêt", T_BRANCHE, NV_DEC, 0.4f, exp_dec_on ? C_NEUTRE : C_GRIS, SRC_AUCUNE);
    }
}

static void exp_niv_quoi(int cat)
{
    static quoi::Sugg *tmp = (quoi::Sugg *)plat_malloc_ps(sizeof(quoi::Sugg) * quoi::MAX_SUGG);
    if (!tmp) return;
    q_contexte();
    int n = quoi::proposer(q_ctx, cat, tmp, quoi::MAX_SUGG);
    if (cat == quoi::VHF) n += quoi::proposer(q_ctx, quoi::UHF, tmp + n, quoi::MAX_SUGG - n);
    // order: measurement (signals) then estimate (level); the first 8 are kept
    int ord[quoi::MAX_SUGG], sigs[quoi::MAX_SUGG];
    int8_t cs[quoi::MAX_SUGG];
    for (int i = 0; i < n; i++) { ord[i] = i; cs[i] = exp_couleur_sugg(tmp[i], &sigs[i]); }
    for (int i = 1; i < n; i++) {
        int k = ord[i], j = i - 1;
        auto cle = [&](int q) { return (cs[q] == C_GRIS ? 0 : 100) + (sigs[q] > 0 ? sigs[q] * 10 : 0) + tmp[q].niveau; };
        while (j >= 0 && cle(ord[j]) < cle(k)) { ord[j + 1] = ord[j]; j--; }
        ord[j + 1] = k;
    }
    int garde = n < 8 ? n : 8;
    // displayed in frequency order (so you find your bearings)
    for (int i = 1; i < garde; i++) { int k = ord[i], j = i - 1; while (j >= 0 && tmp[ord[j]].a > tmp[k].a) { ord[j + 1] = ord[j]; j--; } ord[j + 1] = k; }
    for (int q = 0; q < garde; q++) {
        int i = ord[q];
        const quoi::Sugg &sg = tmp[i];
        char nom[40], sous[40];
        snprintf(nom, sizeof nom, "%s", sg.nom);
        char *p = strstr(nom, " · ");
        if (p) { *p = 0; snprintf(sous, sizeof sous, "%s", p + strlen(" · ")); } else snprintf(sous, sizeof sous, "%s", sg.etat);
        int idx[2];
        bool bande = sg.genre == quoi::RADIODIF && sg.a < sg.b && exp_stations_dans(sg.a, sg.b, idx, 2) >= 2;
        Bulle &b = exp_ajout(nom, sous, bande ? T_BRANCHE : T_SUGG, bande ? NV_BANDE : 0, sg.niveau / 5.0f, cs[i], cat == quoi::OC ? SRC_KIWI : SRC_OWRX);
        b.a = sg.a; b.b = sg.b; b.f = sg.f; b.mode = sg.mode;
        b.ecoute = kw::etat() == kw::ACTIF && cfg::R.freq_khz >= sg.a - 0.5 && cfg::R.freq_khz <= sg.b + 0.5;
        if (sigs[i] > 0) b.badge = (int8_t)(sigs[i] > 99 ? 99 : sigs[i]);
        exp_sg[exp_n - 1] = sg;
    }
}

static void exp_niv_bande()
{
    const ExpNiv &nv = exp_pile[exp_prof];
    int idx[EXP_MAX];
    int n = exp_stations_dans(nv.a, nv.b, idx, 9);
    for (int q = 0; q < n; q++) {
        const sta::Station *s = sta::station(idx[q]);
        char f[24], nm[40];
        if (fabsf(s->khz - roundf(s->khz)) < 0.05f) snprintf(f, sizeof f, "%.0f kHz", s->khz); else fmt_freq_u(f, sizeof f, s->khz);
        snprintf(nm, sizeof nm, "%s", s->nom);
        { char *p = strstr(nm, " ("); if (p && p > nm) *p = 0; }
        float db = exp_mesure_f(s->khz, 5);
        bool ici = kw::etat() == kw::ACTIF && fabs(cfg::R.freq_khz - s->khz) < 1.0;
        Bulle &b = exp_ajout(nm, f, T_STATION, idx[q], db < 0 ? 0.3f : (db > 30 ? 1.0f : 0.3f + db / 43), ici ? exp_couleur_ecoute() : exp_couleur_db(db), SRC_KIWI);
        b.f = s->khz; b.mode = s->mode; b.ecoute = ici;
    }
}

static void exp_niv_ams()
{
    uint32_t ep = plat_epoch();
    int pris = 0;
    for (int pass = 0; pass < 2 && pris < 8; pass++)
        for (int i = 0; i < ams::nb() && pris < 8; i++) {
            const ams::Station &st = ams::station(i);
            bool on = ams::a_lantenne(st, ep);
            if ((pass == 0) != on) continue;
            char f[24], nm[40];
            snprintf(f, sizeof f, "%.0f kHz", (double)st.khz);
            snprintf(nm, sizeof nm, "%s", st.nom);
            { char *p = strstr(nm, " · "); if (p && p > nm) *p = 0; }
            bool ici = kw::etat() == kw::ACTIF && fabs(cfg::R.freq_khz - st.khz) < 1.0;
            float db = exp_mesure_f(st.khz, 8);
            int8_t c = !on ? C_GRIS : (ici ? exp_couleur_ecoute() : (db >= 0 ? exp_couleur_db(db) : C_NEUTRE));
            Bulle &b = exp_ajout(nm, on ? f : "hors antenne", T_AMS, i, on ? 0.6f : 0.25f, c, SRC_KIWI);
            b.f = st.khz; b.mode = cfg::AM; b.ecoute = ici;
            pris++;
        }
    exp_ajout("Toutes ›", "liste complète", T_ECRAN, E_AMS, 0.15f, C_NEUTRE, SRC_AUCUNE);
}

static void exp_niv_fav()
{
    for (int i = 0; i < nfav && i < 8; i++) {
        const Favori &fv = favs[i];
        char f[40], nm[48];
        exp_nom_fav(fv, nm, sizeof nm, f, sizeof f);
        bool ici = kw::etat() == kw::ACTIF && fabs(cfg::R.freq_khz - fv.f) < 0.01 && !strcmp(fv.hote, cfg::R.hote);
        float db = !strcmp(fv.hote, cfg::R.hote) ? exp_mesure_f(fv.f, 4) : -1;
        Bulle &b = exp_ajout(nm, f, T_FAV, i, 0.5f, ici ? exp_couleur_ecoute() : (db >= 0 ? exp_couleur_db(db) : C_NEUTRE), (fv.libre & 1) ? SRC_OWRX : SRC_KIWI);
        b.f = fv.f; b.mode = fv.mode; b.ecoute = ici;
    }
    if (!nfav) exp_ajout("Aucun favori", "étoile de l'écran Radio", T_ECRAN, E_FAVORIS, 0.3f, C_GRIS, SRC_AUCUNE);
    else exp_ajout("Tous ›", "liste", T_ECRAN, E_FAVORIS, 0.15f, C_NEUTRE, SRC_AUCUNE);
}

static void exp_niv_recents()
{
    exp_rec_lire();
    for (int i = 0; i < exp_nrec; i++) {
        const Favori &fv = exp_rec[i];
        char f[40], nm[48];
        exp_nom_fav(fv, nm, sizeof nm, f, sizeof f);
        bool ici = kw::etat() == kw::ACTIF && fabs(cfg::R.freq_khz - fv.f) < 0.5 && !strcmp(fv.hote, cfg::R.hote);
        Bulle &b = exp_ajout(nm, f, T_RECENT, i, 0.6f - i * 0.05f, ici ? exp_couleur_ecoute() : C_NEUTRE, (fv.libre & 1) ? SRC_OWRX : SRC_KIWI);
        b.f = fv.f; b.mode = fv.mode; b.ecoute = ici;
    }
    if (!exp_nrec) exp_ajout("Aucune écoute", "pas encore", T_ECRAN, -1, 0.3f, C_GRIS, SRC_AUCUNE);
}

static void exp_niv_dec()
{
    static const char *const N[dec::NB] = { "CW", "RTTY", "FAX", "FT8" };
    static const char *const S[dec::NB] = { "morse", "télétype", "images météo", "messages 15 s" };
    Bulle &a = exp_ajout("Arrêt", "pas de décodage", T_DEC, -1, 0.35f, exp_dec_on ? C_GRIS : C_NEUTRE, SRC_AUCUNE);
    a.ecoute = !exp_dec_on;
    for (int i = 0; i < dec::NB; i++) {
        bool on = exp_dec_on && dec::choisi() == i;
        Bulle &b = exp_ajout(N[i], S[i], T_DEC, i, on ? 0.7f : 0.4f, on ? C_VERT : C_NEUTRE, SRC_AUCUNE);
        b.ecoute = on;
    }
    exp_ajout("Grand écran ›", "mode Classique", T_ECRAN, E_DECODEURS, 0.15f, C_NEUTRE, SRC_AUCUNE);
}

// positions: at equal distance along an ellipse around the centre (on the left: the parent bubble)
static void exp_placer()
{
    if (!exp_n) return;
    const float rx = 148, ry = 52;
    bool sous = exp_prof > 0;
    // root: flat hexagon (no bubble at the very top or bottom: room for the header and the legend)
    const float as = exp_n >= 8 ? 2.6f : (exp_n >= 6 ? 2.45f : 2.25f);   // few bubbles: not stuck to the left
    const float ar = -1.5708f + 3.1416f / exp_n;        // root: no bubble at the very top or bottom
    const float a0 = sous ? -as : ar, a1 = sous ? as : ar + 6.2832f;
    const int NS = 240;
    static PS_TAB(float, cum, [NS + 1]);
    cum[0] = 0;
    float px = CX_EXP + rx * cosf(a0), py = CY_EXP + ry * sinf(a0);
    for (int k = 1; k <= NS; k++) {
        float a = a0 + (a1 - a0) * k / NS, x = CX_EXP + rx * cosf(a), y = CY_EXP + ry * sinf(a);
        cum[k] = cum[k - 1] + hypotf(x - px, y - py);
        px = x; py = y;
    }
    for (int i = 0; i < exp_n; i++) {
        float cible = sous ? (exp_n == 1 ? cum[NS] / 2 : cum[NS] * i / (exp_n - 1)) : cum[NS] * i / exp_n;
        int k = 0;
        while (k < NS && cum[k] < cible) k++;
        float a = a0 + (a1 - a0) * k / NS;
        Bulle &b = exp_b[i];
        b.x = CX_EXP + rx * cosf(a);
        b.y = CY_EXP + ry * sinf(a);
        float base = exp_n <= 6 ? 33 : (exp_n <= 8 ? 29 : 26);
        b.r = base * (0.9f + 0.1f * (b.poids < 0 ? 0 : (b.poids > 1 ? 1 : b.poids)));
    }
}

static void exp_construire()
{
    if (exp_t_constr && t_ms - exp_t_constr < 1000) return;
    exp_t_constr = t_ms ? t_ms : 1;
    exp_n = 0;
    switch (exp_pile[exp_prof].nv) {
    case NV_HF: exp_niv_quoi(quoi::OC); break;
    case NV_VHF: exp_niv_quoi(quoi::VHF); break;
    case NV_BANDE: exp_niv_bande(); break;
    case NV_AMS: exp_niv_ams(); break;
    case NV_FAV: exp_niv_fav(); break;
    case NV_DEC: exp_niv_dec(); break;
    case NV_RECENTS: exp_niv_recents(); break;
    default: exp_niv_racine(); break;
    }
    exp_placer();
    if (exp_sel >= exp_n) exp_sel = -1;
}

// ---------------------------------------------------------------- actions
static void exp_surprise();
static void exp_ecouter_b(const Bulle &b, const quoi::Sugg *sg)
{
    exp_liberer_vue();
    snprintf(exp_nom_ecoute, sizeof exp_nom_ecoute, "%s", b.nom);
    exp_radio_complet = false;
    exp_t_ecoute = t_ms ? t_ms : 1;                    // will go into the recents
    switch (b.type) {
    case T_SURPRISE: exp_surprise(); return;
    case T_RECENT: if (b.ref >= 0 && b.ref < exp_nrec) { Favori f = exp_rec[b.ref]; ouvrir_fav(f); } return;
    case T_SUGG: {
        if (!sg) return;
        quoi::Sugg s = *sg;
        if (s.genre == quoi::RADIO_FM) { message("Radio FM : mode Classique"); return; }
        int d = q_ecoutable(s);
        if (kw::etat() != kw::ACTIF || !d) { q_rediriger(s, s.f); return; }
        if (cfg::R.proto == cfg::OWRX) { regler_canal(s.f, s.mode); aller(E_RADIO); return; }
        q_regler_kiwi(s, s.f);
        aller(E_RADIO);
        return;
    }
    case T_STATION: {
        quoi::Sugg s;
        memset(&s, 0, sizeof s);
        snprintf(s.nom, sizeof s.nom, "%s", b.nom);
        s.a = s.b = s.f = b.f; s.mode = b.mode; s.cat = quoi::OC; s.genre = quoi::RADIODIF; s.larg = 9;
        if (!exp_kiwi_actif()) { q_rediriger(s, s.f); return; }
        if (sc_sens) scan_arreter();
        cfg::R.mode = b.mode;
        cfg::R.pas = (uint8_t)cfg::pas_par_defaut(b.mode, b.f);
        appliquer_zoom_mode();
        accorder(b.f);
        aller(E_RADIO);
        return;
    }
    case T_AMS: ams_ecouter(b.ref); return;
    case T_FAV: ouvrir_favori(b.ref); return;
    default: exp_t_ecoute = 0; return;
    }
}
static void exp_ecouter(int i)
{
    if (i < 0 || i >= exp_n) return;
    exp_ecouter_b(exp_b[i], exp_b[i].type == T_SUGG ? &exp_sg[i] : nullptr);
}
// Surprise: a station of the most active broadcast band (band measurement), otherwise a
// safe AM station on the air, picked at random
static uint32_t exp_hasard()
{
    static uint32_t g = 0;
    g = g * 1664525u + 1013904223u + t_ms;
    return g >> 8;
}
static void exp_surprise()
{
    Bulle b;
    memset(&b, 0, sizeof b);
    if (q_mes_valide() && exp_kiwi_actif()) {
        static quoi::Sugg *tmp = (quoi::Sugg *)plat_malloc_ps(sizeof(quoi::Sugg) * quoi::MAX_SUGG);
        if (tmp) {
            q_contexte();
            int n = quoi::proposer(q_ctx, quoi::OC, tmp, quoi::MAX_SUGG), best = -1, bs = 0;
            int idx[9];
            for (int i = 0; i < n; i++) {
                if (tmp[i].genre != quoi::RADIODIF || tmp[i].a >= tmp[i].b) continue;
                for (int k = 0; k < nq_mes; k++)
                    if (q_mes[k].a == tmp[i].a && q_mes[k].b == tmp[i].b && q_mes[k].sig > bs && exp_stations_dans(tmp[i].a, tmp[i].b, idx, 9) > 0) { bs = q_mes[k].sig; best = i; }
            }
            if (best >= 0) {
                int m = exp_stations_dans(tmp[best].a, tmp[best].b, idx, 9);
                const sta::Station *st = sta::station(idx[exp_hasard() % m]);
                snprintf(b.nom, sizeof b.nom, "%s", st->nom);
                char *p = strstr(b.nom, " ("); if (p && p > b.nom) *p = 0;
                b.type = T_STATION; b.f = st->khz; b.mode = st->mode;
                message("Surprise : la bande la plus active en ce moment");
                exp_ecouter_b(b, nullptr);
                return;
            }
        }
    }
    uint32_t ep = plat_epoch();
    int on[32], n = 0;
    for (int i = 0; i < ams::nb() && n < 32; i++) if (ams::a_lantenne(ams::station(i), ep)) on[n++] = i;
    if (!n) { message("Surprise : rien à l'antenne pour l'instant"); return; }
    int i = on[exp_hasard() % n];
    snprintf(b.nom, sizeof b.nom, "%s", ams::station(i).nom);
    char *p = strstr(b.nom, " · "); if (p && p > b.nom) *p = 0;
    b.type = T_AMS; b.ref = i;
    message("Surprise : une station sûre à l'antenne");
    exp_ecouter_b(b, nullptr);
}

static void exp_toucher_bulle(int i)
{
    if (i < 0 || i >= exp_n) return;
    Bulle &b = exp_b[i];
    if (b.type == T_BRANCHE) { exp_ouvrir_niv(b.ref, b.a, b.b, b.nom); return; }
    if (b.type == T_ECRAN) { if (b.ref >= 0) ouvrir(b.ref); return; }
    if (b.type == T_SURPRISE) { exp_sel = -1; exp_ecouter(i); return; }
    if (b.type == T_DEC) {
        if (b.ref < 0) { exp_dec_on = false; message("Décodeur arrêté"); }
        else { choisir_decodeur(b.ref); exp_dec_on = true; message("Décodeur allumé : texte sur l'écran d'écoute"); }
        exp_t_constr = 0;
        exp_construire();
        return;
    }
    // a station: one touch chooses it, two quick touches listen to it
    if (exp_sel == i && t_ms - exp_t_sel < 450) { exp_sel = -1; exp_ecouter(i); return; }
    exp_sel = i;
    exp_t_sel = t_ms;
}

// navigation mode
static void nav_choisir(bool exp)
{
    nav_exp = exp;
    uint8_t v = exp ? 2 : 1;
    plat_nvs_ecrire("nav20", &v, 1);
    exp_liberer_vue();
    exp_radio_complet = false;
    if (exp) {
        exp_prof = 0;
        exp_pile[0].nv = NV_RACINE;
        exp_sel = -1;
        exp_t_constr = 0;
        exp_construire();
        aller(E_EXPLO);
        if (exp_aides < 3) { exp_aides++; uint8_t v = (uint8_t)exp_aides; plat_nvs_ecrire("exp_aide", &v, 1); exp_t_aide = t_ms ? t_ms : 1; }
    } else {
        aller(E_RADIO);
        message("Mode Classique");
    }
}

// two fingers held on the bubbles screen: the card of the nearest bubble, as long as they stay down
static bool exp_peek_tic(bool appui, int x, int y)
{
    if (!exp_peek_on) {
        if (!(d2_present && appui && ecran == E_EXPLO)) return false;
        float mx = (x + d2_x) / 2.0f, my = (y + d2_y) / 2.0f, mieux = 1e9f;
        exp_peek = -1;
        for (int i = 0; i < exp_n; i++) {
            float d = hypotf(exp_b[i].x - mx, exp_b[i].y - my);
            if (d < mieux && d < exp_b[i].r + 60) { mieux = d; exp_peek = i; }
        }
        exp_peek_on = true;
        return true;
    }
    if (!appui) { exp_peek_on = false; exp_peek = -1; }
    return true;
}

// ---- long press on a bubble: station -> favourite (with Rename?); favourite -> rename it
static bool exp_appui_long(int id)
{
    if (ecran != E_EXPLO || id < B_EXP_BULLE || id >= B_EXP_BULLE + EXP_MAX) return false;
    int i = id - B_EXP_BULLE;
    if (i >= exp_n) return true;
    const Bulle &b = exp_b[i];
    if (b.type == T_FAV) { sai_ouvrir_fav(b.ref); return true; }
    bool station = b.type == T_STATION || b.type == T_AMS || b.type == T_RECENT || (b.type == T_SUGG && exp_sg[i].a == exp_sg[i].b);
    if (!station) { message("Appui long : sur une station, pour l'ajouter aux favoris"); return true; }
    exp_sel = -1;
    exp_ecouter(i);
    exp_fav_attente = true;
    exp_t_fav = t_ms;
    message("Ajout aux favoris dès que l'écoute commence");
    return true;
}

// ---- volume (slider shared by the bubbles and the light listening)
static void exp_vol_regler(int v)
{
    v = v < 0 ? 0 : (v > 100 ? 100 : v);
    if (v != cfg::R.volume) { cfg::R.volume = (uint8_t)v; plat_volume(v); cfg::marquer(); }
    exp_t_vol = t_ms ? t_ms : 1;
}
static void exp_vol_x(int x) { exp_vol_regler((x - exp_vc_x) * 100 / (exp_vc_l > 1 ? exp_vc_l : 1)); }
static void exp_curseur_vol(int x, int y, int l, int h)
{
    bool am = tc_appui && tc_z.id == B_EXP_VOLM, ap = tc_appui && tc_z.id == B_EXP_VOLP;
    rect_arrondi(x, y, 30, h, 5, am ? melange(BTN, TXT, 60) : BTN);
    texte(x + 15, y + (h - hauteur(POLICE_16)) / 2, "−", POLICE_16, TXT, 255, CENTRE);
    zone(x, y - 3, 30, h + 6, B_EXP_VOLM, Z_APPUI);
    int xp = x + l - 30;
    rect_arrondi(xp, y, 30, h, 5, ap ? melange(BTN, TXT, 60) : BTN);
    texte(xp + 15, y + (h - hauteur(POLICE_16)) / 2, "+", POLICE_16, TXT, 255, CENTRE);
    zone(xp, y - 3, 30, h + 6, B_EXP_VOLP, Z_APPUI);
    char v[8];
    snprintf(v, sizeof v, "%d %%", cfg::R.volume);
    int lv = 44;
    texte(xp - 6, y + (h - hauteur(POLICE_13)) / 2, v, POLICE_13, TXT, 255, DROITE);
    icone_hp(x + 38, y + h / 2 - 6, TXT2, cfg::R.volume == 0);
    int xa = x + 58, la = xp - lv - 8 - xa;
    exp_vc_x = xa; exp_vc_l = la;
    int yc = y + h / 2;
    rect_arrondi(xa, yc - 3, la, 6, 3, LIGNE);
    int lr = la * cfg::R.volume / 100;
    rect_arrondi(xa, yc - 3, lr + 1, 6, 3, CYAN);
    disque(xa + lr, yc, 8, TXT);
    disque(xa + lr, yc, 5, CYAN);
    zone(xa - 10, y - 4, la + 20, h + 8, B_EXP_VOLC, Z_GLISSE | Z_APPUI);
}
// home (Home button of the bubbles)
static void exp_bouton_accueil(int x)
{
    bool ap = tc_appui && tc_z.id == B_EXP_ACCUEIL;
    rect_arrondi(x, 3, 28, 20, 4, ap ? melange(BTN, TXT, 60) : BTN);
    float cx = x + 14.0f;
    triangle(cx - 8, 12.5f, cx, 6, cx + 8, 12.5f, TXT);
    rect((int)cx - 6, 12, 12, 8, TXT);
    rect((int)cx - 2, 15, 4, 5, BTN);
    zone(x - 2, 0, 32, 26, B_EXP_ACCUEIL);
}

// ---- swipe left = go into a bubble; right = go back (bubbles), or back to the bubbles (listening)
static bool exp_geste_libre()               // the finger is not on a sliding control
{
    int id = tc_z.id;
    return !(id == B_VOL_BORD || id == B_EXP_VOLC || id == B_CASCADE || exp_peek_on);
}
static bool exp_glisser_fin()
{
    if (ecran != E_EXPLO && ecran != E_ECOUTE) return false;
    if (!exp_geste_libre()) return false;
    int dx = tc_x - tc_x0, dy = tc_y - tc_y0;
    if (abs(dx) < 50 || abs(dx) < 2 * abs(dy)) return false;
    if (ecran == E_ECOUTE) {
        if (dx > 0) { aller(E_EXPLO); exp_t_constr = 0; exp_anim_t0 = t_ms ? t_ms : 1; exp_anim_dir = 1; }
        return true;
    }
    if (dx > 0) { if (exp_prof > 0) exp_retour_niv(); return true; }
    int i = tc_z.id - B_EXP_BULLE;
    if (i >= 0 && i < exp_n) {
        const Bulle &b = exp_b[i];
        if (b.type == T_BRANCHE || b.type == T_ECRAN || b.type == T_DEC || b.type == T_SURPRISE) exp_toucher_bulle(i);
        else { exp_sel = -1; exp_ecouter(i); }
    }
    return true;
}

// ---------------------------------------------------------------- dessin
static void exp_badge_src(int x, int y, uint8_t src)
{
    if (src == SRC_AUCUNE) return;
    const char *t = src == SRC_KIWI ? "Kiwi" : "OWRX";
    uint16_t c = src == SRC_KIWI ? rgb(34, 197, 94) : rgb(56, 189, 248);
    int l = largeur_texte(t, POLICE_11) + 8;
    rect_arrondi(x - l / 2, y, l, 13, 6, rgb(8, 14, 26), 230);
    contour_arrondi(x - l / 2, y, l, 13, 6, 1, c, 220);
    texte(x, y, t, POLICE_11, c, 255, CENTRE);
}

static void exp_texte_bulle(float cx, float cy, float r, const char *nom, const char *sous, uint16_t cs)
{
    const char *n = tr::t(nom);
    int lmax = (int)(2 * r) - 2;
    // the largest font in which the name fits (one line, or two cut at a space)
    const PoliceAA *pol = &POLICE_13; int hl = 15;
    char l1[40], l2[40] = "";
    for (int essai = 0; essai < 2; essai++) {
        pol = essai ? &POLICE_11 : &POLICE_13; hl = essai ? 12 : 15;
        snprintf(l1, sizeof l1, "%s", n); l2[0] = 0;
        if (largeur_texte(l1, *pol) <= lmax) break;
        const char *sp = nullptr;
        for (const char *p = n; *p; p++) if (*p == ' ' && p - n < 38) { char t[40]; snprintf(t, sizeof t, "%.*s", (int)(p - n), n); if (largeur_texte(t, *pol) <= lmax) sp = p; }
        if (sp) { snprintf(l1, sizeof l1, "%.*s", (int)(sp - n), n); snprintf(l2, sizeof l2, "%s", sp + 1); }
        if (largeur_texte(l1, *pol) <= lmax && largeur_texte(l2, *pol) <= lmax) break;
    }
    bool deux = l2[0] != 0;
    const char *st = sous && sous[0] ? tr::t(sous) : nullptr;
    // the 2nd piece of information only if it fits entirely (otherwise the two-finger card gives it)
    bool s = st && largeur_texte(st, POLICE_11) <= lmax - (deux ? 8 : 0) && (!deux || r >= 27);
    char court[40];
    if (st && !s && (!deux || r >= 27)) {               // "10000 kHz" too wide: the number alone
        size_t ls = strlen(st);
        if (ls > 4 && ls < sizeof court && !strcmp(st + ls - 4, " kHz")) {
            snprintf(court, sizeof court, "%.*s", (int)(ls - 4), st);
            if (largeur_texte(court, POLICE_11) <= lmax - (deux ? 8 : 0)) { st = court; s = true; }
        }
    }
    int h = (deux ? 2 * hl : hl) + (s ? 12 : 0);
    int y = (int)cy - h / 2 - 1;
    texte((int)cx, y, tronquer(l1, *pol, lmax), *pol, TXT, 255, CENTRE);
    if (deux) texte((int)cx, y + hl, tronquer(l2, *pol, lmax), *pol, TXT, 255, CENTRE);
    if (s) texte((int)cx, y + (deux ? 2 * hl : hl), st, POLICE_11, cs, 255, CENTRE);
}

// "Classique" (navigation mode): not the music genre "Classique" (Classical) of the table
static const char *exp_txt_classique() { return tr::en() ? "Classic" : "Classique"; }

static void exp_entete()
{
    rect(0, 0, W, 26, PAN);
    rect(0, 26, W, 1, LIGNE);
    icone_menu_g(3, 1);
    int x = 34;
    if (exp_prof > 0) {
        bool ap = tc_appui && tc_z.id == B_RETOUR;
        rect_arrondi(x, 3, 26, 20, 4, ap ? melange(BTN, TXT, 60) : BTN);
        chevron_retour(x + 10, 8, TXT);
        zone(x - 2, 0, 32, 26, B_RETOUR);
        x += 32;
        exp_bouton_accueil(x);                          // direct return to the bubbles home
        x += 32;
    }
    // fil d'Ariane : Ecouter > Ondes courtes > 49 m
    char f[96] = "";
    for (int k = 0; k <= exp_prof; k++) {
        const char *t = k == exp_prof ? exp_titre(exp_pile[k].nv) : (exp_pile[k].nv == NV_BANDE ? exp_pile[k].nom : exp_titre(exp_pile[k].nv));
        if (k == 0) t = "Écouter";
        char m[40];
        snprintf(m, sizeof m, "%s", tr::t(t));
        size_t l = strlen(f);
        snprintf(f + l, sizeof f - l, "%s%s", k ? " › " : "", m);
    }
    const char *ft = tronquer(f, POLICE_16, W - x - 150);
    int lt = texte(x + 2, 5, ft, POLICE_16, TXT);
    photo_x = x + lt + 10;
    tr::brut++; bouton(W - 88, 3, 84, 20, exp_txt_classique(), B_EXP_CLASSIQUE, 0, POLICE_11); tr::brut--;
}

static void exp_fond()
{
    degrade_v(0, 27, W, 213, rgb(12, 20, 36), rgb(6, 11, 21));
    for (int k = 1; k <= 3; k++) {                      // orbites
        float rx = 62.0f * k, ry = 30.0f * k;
        float px = CX_EXP + rx, py = CY_EXP;
        for (int s = 1; s <= 48; s++) {
            float a = s * 6.2832f / 48, x = CX_EXP + rx * cosf(a), y = CY_EXP + ry * sinf(a);
            if (py > 27 && y > 27 && py < 208 && y < 208) trait(px, py, x, y, 1, rgb(40, 60, 92), 120);
            px = x; py = y;
        }
    }
}

static void exp_bas()
{
    const int y0 = 210;
    rect_arrondi(4, y0, W - 8, 27, 7, rgb(10, 16, 30), 235);
    contour_arrondi(4, y0, W - 8, 27, 7, 1, LIGNE);
    char t[112];
    if (exp_sel >= 0 && exp_sel < exp_n) {             // a chosen station: its name, and Listen
        const Bulle &b = exp_b[exp_sel];
        snprintf(t, sizeof t, "%s · %s", tr::t(b.nom), tr::t(b.sous));
        texte(12, y0 + 6, tronquer(t, POLICE_13, W - 150), POLICE_13, TXT);
        texte(W - 120, y0 + 8, "2 touchers", POLICE_11, TXT2, 255, DROITE);
        bouton(W - 112, y0 + 3, 104, 21, "", B_EXP_ECOUTER, 1, POLICE_13);
        {   // "play" triangle drawn (not in the fonts) + Listen
            int lt = largeur_texte(tr::t("Écouter"), POLICE_13);
            float x0 = W - 60 - (lt + 14) / 2.0f, ty = y0 + 13.5f;
            triangle(x0, ty - 5, x0, ty + 5, x0 + 9, ty, SOMBRE);
            texte((int)x0 + 14, y0 + 3 + (21 - hauteur(POLICE_13)) / 2, "Écouter", POLICE_13, SOMBRE);
        }
        return;
    }
    kw::Etat e = kw::etat();
    bool on = e == kw::ACTIF;
    disque(14, y0 + 13, 3.5f, on ? VERT : TXT2);
    if (on) {
        char f[24];
        fmt_freq_u(f, sizeof f, cfg::R.freq_khz);
        const char *n = exp_nom_ecoute[0] ? exp_nom_ecoute : kw::nom();
        if (n && n[0]) snprintf(t, sizeof t, "%s %s · %s", f, cfg::nom_mode(cfg::R.mode), n);
        else snprintf(t, sizeof t, "%s %s", f, cfg::nom_mode(cfg::R.mode));
        int l = texte(22, y0 + 6, "En écoute :", POLICE_13, TXT2);
        texte(26 + l, y0 + 6, tronquer(t, POLICE_13, W - 170 - l), POLICE_13, AMBRE);
    } else texte(22, y0 + 6, tronquer(e == kw::ARRET ? "Rien en écoute · touche une bulle" : kw::message(), POLICE_13, W - 140), POLICE_13, TXT2);
    exp_badge_src(W - 116, y0 + 7, (uint8_t)exp_source());
    char v[12];
    snprintf(v, sizeof v, "%d %%", cfg::R.volume);
    bool av = (tc_appui && tc_z.id == B_EXP_VOL) || exp_vol_on;
    rect_arrondi(W - 70, y0 + 3, 64, 21, 6, av ? melange(BTN, CYAN, 60) : BTN);      // touch = volume slider
    icone_hp(W - 64, y0 + 7, TXT, cfg::R.volume == 0);
    texte(W - 10, y0 + 6, v, POLICE_13, TXT, 255, DROITE);
    if (on) zone(4, y0, W - 80, 27, B_EXP_BAS);
    zone(W - 74, y0, 72, 27, B_EXP_VOL);
}

static void exp_legende()
{
    static const int8_t C[4] = { C_VERT, C_ORANGE, C_ROUGE, C_GRIS };
    static const char *const N[4] = { "bonne", "faible", "rien", "pas de mesure" };
    int x = 6, y = 196;
    for (int k = 0; k < 4; k++) {
        disque(x + 4, y + 6, 3.5f, exp_rgb(C[k]));
        x += 10 + texte(x + 10, y, N[k], POLICE_11, TXT2) + 8;
    }
}

static void exp_fiche(int i)
{
    if (i < 0 || i >= exp_n) return;
    const Bulle &b = exp_b[i];
    int l = 236, h = 128, x = (int)b.x < CX ? W - l - 10 : 10, y = 34;
    rect_arrondi(x, y, l, h, 9, rgb(10, 17, 32), 245);
    contour_arrondi(x, y, l, h, 9, 1.5f, exp_rgb(b.coul));
    texte(x + 10, y + 6, tronquer(b.nom, POLICE_16, l - 20), POLICE_16, TXT);
    char lg[6][72];
    int n = 0;
    bool ici = b.ecoute && kw::etat() == kw::ACTIF;
    if (b.type == T_STATION || b.type == T_AMS || b.type == T_FAV || (b.type == T_SUGG && b.a == b.b)) {
        char f[24];
        fmt_freq_u(f, sizeof f, b.f);
        snprintf(lg[n++], 72, "%s · %s", f, cfg::nom_mode(b.mode));
    } else if (b.a < b.b) {
        char fa[24], fb[24];
        fmt_freq_u(fa, sizeof fa, b.a); fmt_freq_u(fb, sizeof fb, b.b);
        snprintf(lg[n++], 72, "%s – %s", fa, fb);
    }
    if (ici) {
        int sb = signal_bruit();
        snprintf(lg[n++], 72, "Signal %d dBm · S/B %s", (int)lroundf(kw::rssi_dbm()), sb >= 0 ? "" : "?");
        if (sb >= 0) { size_t q = strlen(lg[n - 1]); snprintf(lg[n - 1] + q, 72 - q, "%d dB", sb); }
        int bas, haut;
        cfg::bande_passante_ecran(cfg::R.mode, cfg::R.bp[cfg::R.mode], &bas, &haut);
        char bp[16];
        fmt_hz(bp, sizeof bp, haut - bas);
        snprintf(lg[n++], 72, "Bande passante %s", bp);
    } else if (b.type == T_STATION || b.type == T_FAV || b.type == T_AMS || b.type == T_SUGG) {
        float db = exp_mesure_f(b.f, b.mode == cfg::AM ? 8 : 3);
        if (db >= 0) snprintf(lg[n++], 72, "Mesuré : %d dB au-dessus du bruit", (int)lroundf(db));
        else snprintf(lg[n++], 72, "Pas de mesure (hors de la vue du waterfall)");
    }
    if (b.type == T_STATION && b.ref >= 0 && b.ref < sta::nb()) {
        const sta::Station *s = sta::station(b.ref);
        snprintf(lg[n++], 72, "%s · %s", s->pays, s->info);
    } else if (b.type == T_AMS) {
        const ams::Station &st = ams::station(b.ref);
        char ho[32];
        ams::horaire(st, ho, sizeof ho);
        snprintf(lg[n++], 72, "%s · %s", st.pays, ho);
    }
    if (kw::etat() != kw::ARRET && n < 5) {
        const srv::Serveur *sv = nullptr;
        for (int k = 0; k < srv::nb_perso() && !sv; k++) if (!strcmp(srv::perso(k)->hote, cfg::R.hote)) sv = srv::perso(k);
        static const srv::Serveur **v = (const srv::Serveur **)plat_malloc_ps(sizeof(void *) * (srv::MAX_PUBLICS + srv::MAX_PERSO));
        for (int reg = 0; reg < srv::NB_REGIONS && v && !sv; reg++) {
            if (reg == srv::PROCHES) continue;
            int m = srv::filtrer(reg, v, srv::MAX_PUBLICS + srv::MAX_PERSO);
            for (int k = 0; k < m && !sv; k++) if (!strcmp(v[k]->hote, cfg::R.hote) && v[k]->port == cfg::R.port) sv = v[k];
        }
        if (sv && sv->umax) snprintf(lg[n++], 72, "Récepteur : %s · %u/%u places", kw::nom()[0] ? kw::nom() : cfg::R.hote, sv->users, sv->umax);
        else snprintf(lg[n++], 72, "Récepteur : %s", kw::nom()[0] ? kw::nom() : cfg::R.hote);
    } else if (n < 5) snprintf(lg[n++], 72, "Pas de récepteur connecté");
    for (int k = 0; k < n; k++) texte(x + 10, y + 30 + k * 18, tronquer(lg[k], POLICE_11, l - 20), POLICE_11, k ? TXT2 : AMBRE);
    exp_badge_src(x + l - 30, y + 8, b.src);
}

static void ecran_explo()
{
    exp_construire();
    exp_rec_tic();
    // the page follows the finger (slide), then the new page slides in
    float ox = 0;
    if (tc_appui && exp_geste_libre() && tc_z.id != B_EXP_VOL && tc_z.id != B_EXP_VOLM && tc_z.id != B_EXP_VOLP) {
        int dx = tc_x - tc_x0, dy = tc_y - tc_y0;
        if (abs(dx) > 12 && abs(dx) > abs(dy)) ox = dx * ((dx > 0 && !exp_prof) ? 0.25f : 0.7f);
    }
    if (exp_anim_t0) {
        float p = (t_ms - exp_anim_t0) / 220.0f;
        if (p >= 1) exp_anim_t0 = 0;
        else ox += exp_anim_dir * -150.0f * (1 - p) * (1 - p);
    }
    exp_ox = ox;
    CX_EXP = 204 + ox;
    for (int i = 0; i < exp_n; i++) exp_b[i].x += ox;
    exp_fond();
    exp_entete();
    exp_legende();
    float ph = (float)((t_ms / 125) % 8) / 8.0f;            // animated ring: 8 steps per second
    // bulle parente (a gauche)
    if (exp_prof > 0) {
        uint16_t c = rgb(56, 189, 248);
        trait(CX_EXP - 32, CY_EXP, 18, CY_EXP, 1.5f, c, 150);
        disque(-10, CY_EXP, 30, rgb(18, 40, 70));
        anneau(-10, CY_EXP, 30, 2, c);
        chevron_retour(4, (int)CY_EXP - 6, TXT);
        zone(0, (int)CY_EXP - 34, 26, 68, B_EXP_PARENT);
    }
    // liens
    for (int i = 0; i < exp_n; i++) {
        const Bulle &b = exp_b[i];
        uint16_t c = exp_rgb(b.coul);
        float dx = b.x - CX_EXP, dy = b.y - CY_EXP, d = hypotf(dx, dy);
        if (d < 1) continue;
        float rc = 28;
        trait(CX_EXP + dx * rc / d, CY_EXP + dy * rc / d, b.x - dx * b.r / d, b.y - dy * b.r / d, 1.4f, c, 150);
        disque(CX_EXP + dx * 0.55f, CY_EXP + dy * 0.55f, 2, c, 200);
    }
    // centre
    {
        float rc = 28;
        // the central bubble breathes in rhythm with the sound
        float nv = kw::etat() == kw::ACTIF ? (float)aud::niveau_crete() : 0;
        exp_niv_son = exp_niv_son * 0.6f + nv * 0.4f;
        halo(CX_EXP, CY_EXP, rc + 6 + exp_niv_son * 0.14f, CYAN, (uint8_t)(40 + exp_niv_son * 0.9f));
        if (exp_niv_son > 3) anneau(CX_EXP, CY_EXP, rc + 3 + exp_niv_son * 0.1f, 1.2f, CYAN, (uint8_t)(60 + exp_niv_son * 1.5f));
        disque(CX_EXP, CY_EXP, rc, rgb(20, 54, 90));
        anneau(CX_EXP, CY_EXP, rc, 2.5f, CYAN);
        const char *t = exp_titre(exp_pile[exp_prof].nv);
        if (!exp_prof) {                                // casque
            arc(CX_EXP, CY_EXP - 6, 9, 2, 3.4f, 6.0f, TXT);
            rect_arrondi((int)CX_EXP - 11, (int)CY_EXP - 6, 5, 8, 2, TXT);
            rect_arrondi((int)CX_EXP + 6, (int)CY_EXP - 6, 5, 8, 2, TXT);
            texte((int)CX_EXP, (int)CY_EXP + 6, t, POLICE_13, TXT, 255, CENTRE);
        } else exp_texte_bulle(CX_EXP, CY_EXP, rc, t, nullptr, TXT2);
        zone((int)(CX_EXP - rc), (int)(CY_EXP - rc), (int)(2 * rc), (int)(2 * rc), B_EXP_CENTRE);
    }
    // bulles
    for (int i = 0; i < exp_n; i++) {
        const Bulle &b = exp_b[i];
        uint16_t c = exp_rgb(b.coul);
        bool ap = tc_appui && tc_z.id == B_EXP_BULLE + i;
        bool sel = i == exp_sel;
        if (b.ecoute) {                                  // listening: the ring widens and fades
            anneau(b.x, b.y, b.r + 3 + ph * 7, 1.5f, c, (uint8_t)(200 * (1 - ph)));
            anneau(b.x, b.y, b.r + 4, 1.2f, c, 200);
        }
        disque(b.x, b.y, b.r, ap ? melange(rgb(18, 28, 46), c, 70) : (sel ? melange(rgb(18, 28, 46), c, 45) : rgb(18, 28, 46)));
        anneau(b.x, b.y, b.r, sel ? 3.5f : 2.2f, c);
        exp_texte_bulle(b.x, b.y, b.r, b.nom, b.sous, b.coul == C_GRIS ? TXT2 : c);
        if (b.badge >= 0) {
            char n[6];
            snprintf(n, sizeof n, "%d", b.badge);
            float bx = b.x + b.r * 0.72f, by = b.y - b.r * 0.72f;
            disque(bx, by, 7, c);
            texte((int)bx, (int)by - 7, n, POLICE_11, SOMBRE, 255, CENTRE);
        }
        if (b.type == T_BRANCHE && b.src != SRC_AUCUNE && !exp_prof) exp_badge_src((int)b.x, (int)(b.y + b.r - 5), b.src);
        if (b.ecoute) {
            int l = largeur_texte(tr::t("en écoute"), POLICE_11) + 10;
            int yp = (int)(b.y - b.r - 8);
            if (yp < 28) yp = 28;
            rect_arrondi((int)b.x - l / 2, yp, l, 13, 6, VERT);
            texte((int)b.x, yp, "en écoute", POLICE_11, SOMBRE, 255, CENTRE);
        }
        zone((int)(b.x - b.r - 4), (int)(b.y - b.r - 4), (int)(2 * b.r + 8), (int)(2 * b.r + 8), B_EXP_BULLE + i, Z_LONG);
    }
    // band measurement (shortwave, VHF/UHF)
    int nv = exp_pile[exp_prof].nv;
    if (nv == NV_HF || nv == NV_VHF) {
        const char *t = qm_phase ? "Arrêter" : "Mesurer";
        bouton(W - 74, 30, 70, 20, t, B_EXP_MESURER, qm_phase ? 2 : 1, POLICE_11);
        if (qm_phase) { char m[24]; snprintf(m, sizeof m, "%d / %d", qm_fait, qm_total); texte(W - 78, 33, m, POLICE_11, AMBRE, 255, DROITE); }
    }
    if (nv == NV_BANDE && exp_force && exp_mesure_f(exp_pile[exp_prof].a, 1) < 0 && t_ms - exp_force_t < 8000)
        texte(W - 8, 32, "Mesure de la bande…", POLICE_11, AMBRE, 255, DROITE);
    // positions are put back (the zones were placed where they were drawn)
    for (int i = 0; i < exp_n; i++) exp_b[i].x -= ox;
    CX_EXP = 204;
    exp_bas();
    // volume at the right edge (slide up/down; a touch goes to the bubble below)
    vol_bord(30, 160);
    // volume slider opened from the bottom bar (closes by itself after 4 s)
    if (exp_vol_on && t_ms - exp_t_vol > 4000 && !(tc_appui && (tc_z.id == B_EXP_VOLC || tc_z.id == B_EXP_VOLM || tc_z.id == B_EXP_VOLP))) exp_vol_on = false;
    if (exp_vol_on) {
        rect_arrondi(4, 172, W - 8, 36, 8, rgb(10, 17, 32), 250);
        contour_arrondi(4, 172, W - 8, 36, 8, 1, CYAN);
        exp_curseur_vol(10, 178, W - 20, 24);
    }
    // gesture reminder (first 3 times, 6 s)
    if (exp_t_aide && t_ms - exp_t_aide < 6000) {
        const char *l1 = "Toucher : ouvrir · 2 touchers : écouter · appui long : favori";
        const char *l2 = "Glisser à gauche : entrer · à droite : revenir · 2 doigts : infos";
        rect_arrondi(4, 194, W - 8, 44, 8, rgb(10, 17, 32), 250);
        contour_arrondi(4, 194, W - 8, 44, 8, 1, CYAN);
        texte(CX, 199, tronquer(l1, POLICE_11, W - 20), POLICE_11, TXT, 255, CENTRE);
        texte(CX, 216, tronquer(l2, POLICE_11, W - 20), POLICE_11, TXT2, 255, CENTRE);
        zone(4, 194, W - 8, 44, B_EXP_AIDE, Z_APPUI);
    }
    if (exp_peek_on) exp_fiche(exp_peek);
}

// ---------------------------------------------------------------- ecoute legere
static const int YE_F = 30, YE_WF = 92, HE_WF = 70, YE_ACC = 168;
static void ecran_ecoute()
{
    rect(0, 0, W, 240, FOND);
    // header: back (bubbles), station name, source, Classic
    rect(0, 0, W, 26, PAN);
    rect(0, 26, W, 1, LIGNE);
    icone_menu_g(3, 1);                                 // same place as on the bubbles: ☰ then ‹
    bool ap = tc_appui && tc_z.id == B_RETOUR;
    rect_arrondi(34, 3, 26, 20, 4, ap ? melange(BTN, TXT, 60) : BTN);
    chevron_retour(44, 8, TXT);
    zone(32, 0, 32, 26, B_RETOUR);
    exp_bouton_accueil(66);                             // bubbles home
    const char *nom = exp_nom_ecoute[0] ? exp_nom_ecoute : (kw::etat() != kw::ARRET && kw::nom()[0] ? kw::nom() : "Écoute");
    int lt = texte(100, 5, tronquer(nom, POLICE_16, W - 100 - 160), POLICE_16, TXT);
    int xb = 100 + lt + 26;
    if (exp_source() != SRC_AUCUNE) { exp_badge_src(xb, 7, (uint8_t)exp_source()); xb += 26; }
    photo_x = xb;
    tr::brut++; bouton(W - 88, 3, 84, 20, exp_txt_classique(), B_EXP_CLASSIQUE, 0, POLICE_11); tr::brut--;
    // frequence en grand, mode, S-metre
    char f[24];
    const char *u = fmt_freq_aff(f, sizeof f, cfg::R.freq_khz);
    int lf = texte(10, YE_F - 4, f, POLICE_40, AMBRE);
    texte(14 + lf, YE_F + 22, u, POLICE_13, TXT2);
    bouton(14 + lf + 38, YE_F + 12, 50, 22, cfg::nom_mode(cfg::R.mode), B_EXP_MODE, 3, POLICE_13);
    smetre_compact(W - 64, YE_F + 2);
    {
        char t[96];
        int sb = signal_bruit();
        if (kw::etat() == kw::ACTIF) {
            const char *rn = kw::nom()[0] ? kw::nom() : cfg::R.hote;
            if (sb >= 0) snprintf(t, sizeof t, rn[0] ? "%s · S/B %d dB" : "%sS/B %d dB", rn, sb);
            else snprintf(t, sizeof t, "%s", rn);
        } else snprintf(t, sizeof t, "%s", kw::message());
        texte(10, YE_F + 44, tronquer(t, POLICE_11, W - 20), POLICE_11, TXT2);
    }
    // mini waterfall (drag = tune, as on the Radio screen)
    suivre_cascade();
    {   // after tuning the waterfall is empty: the first lines are stretched to fill it at once
        int R = HE_WF * S < wf::H ? HE_WF * S : wf::H;
        int n = (int)wf::depuis_effacer();
        for (int r = 0; r < R; r++) {
            int age = (n > 0 && n < R) ? r * n / R : r;
            ligne_p(0, YE_WF * S + r, wf::rangee(age), wf::L < PL ? wf::L : PL);
        }
    }
    {
        int bas, haut;
        cfg::bande_passante_ecran(cfg::R.mode, cfg::R.bp[cfg::R.mode], &bas, &haut);
        float xa = xl_de_f(cfg::R.freq_khz + bas / 1000.0), xb = xl_de_f(cfg::R.freq_khz + haut / 1000.0);
        decoupe(0, YE_WF, W, YE_WF + HE_WF);
        rect((int)xa, YE_WF, (int)(xb - xa) + 1, HE_WF, AMBRE, 28);
        float xf = xl_de_f(cfg::R.freq_khz);
        rect((int)xf, YE_WF, 1, HE_WF, AMBRE, 220);
        triangle(xf - 4, (float)YE_WF, xf + 4, (float)YE_WF, xf, (float)YE_WF + 5, AMBRE);
        sans_decoupe();
    }
    rect(0, YE_WF - 1, W, 1, LIGNE);
    rect(0, YE_WF + HE_WF, W, 1, LIGNE);
    if (kw::etat() == kw::ACTIF) zone(0, YE_WF, W - L_BORD, HE_WF, B_CASCADE, Z_GLISSE);
    else {
        rect(0, YE_WF, W, HE_WF, FOND, 200);
        texte(CX, YE_WF + HE_WF / 2 - 8, tronquer(kw::message(), POLICE_13, W - 20), POLICE_13, TXT2, 255, CENTRE);
    }
    mr_dessin();
    // mini tuning: - step +, drag on the waterfall
    {
        char p[16];
        fmt_hz(p, sizeof p, cfg::PAS_HZ[cfg::R.pas]);
        bouton(8, YE_ACC, 62, 30, "−", B_MOINS, 0, POLICE_22);
        bouton(76, YE_ACC, 84, 30, p, B_EXP_PAS, 0, POLICE_13);
        bouton(166, YE_ACC, 62, 30, "+", B_PLUS, 0, POLICE_22);
        bouton(234, YE_ACC, W - 234 - L_BORD - 2, 30, "Plus de réglages ›", B_EXP_PLUSREG, 0, POLICE_11);
    }
    // bottom: decoder on, otherwise the gesture
    {
        const int yb = 199;
        if (exp_dec_on) {
            static const char *const D[dec::NB] = { "CW", "RTTY", "FAX", "FT8" };
            int k = dec::choisi() % dec::NB;
            int l = texte(10, yb + 2, D[k], POLICE_13, dec::cale() ? VERT : AMBRE);
            const char *t = dec::texte();
            if (k == dec::FAX) t = dec::cale() ? "image en cours · voir le mode Classique" : "en attente d'une image";
            if (k == dec::FT8) t = f8::nb() ? f8::message(0).texte : "messages toutes les 15 s";
            int n = (int)strlen(t);
            const char *fin = t;
            tr::brut++;                                  // the decoded text is never translated
            while (*fin && largeur_texte(fin, POLICE_13) > W - 30 - l) fin++;
            texte(16 + l, yb + 2, fin, POLICE_13, VERT_T);
            tr::brut--;
            (void)n;
        } else texte(CX, yb + 2, "Glisse sur le waterfall pour accorder · glisse à droite : les bulles", POLICE_11, TXT2, 255, CENTRE);
    }
    exp_curseur_vol(6, 215, W - 12, 22);                // volume always within reach
    vol_bord(YE_WF, YE_ACC + 30 - YE_WF);
    exp_rec_tic();
}

// ---------------------------------------------------------------- toucher
static bool exp_action(int id, int x, int y)
{
    (void)x; (void)y;
    if (id == B_NAV_CLASSIQUE || id == B_NAV_EXPLO) { tiroir = 0; nav_choisir(id == B_NAV_EXPLO); return true; }
    if (ecran != E_EXPLO && ecran != E_ECOUTE) return false;
    if (id == B_EXP_CLASSIQUE) { nav_choisir(false); return true; }
    if (id == B_EXP_ACCUEIL) { exp_accueil(); return true; }
    if (id == B_EXP_VOL) { exp_vol_on = !exp_vol_on; exp_t_vol = t_ms; return true; }
    if (id == B_EXP_VOLC) { exp_vol_x(x); return true; }
    if (id == B_EXP_VOLM || id == B_EXP_VOLP) { exp_vol_regler(cfg::R.volume + (id == B_EXP_VOLP ? 5 : -5)); return true; }
    if (ecran == E_ECOUTE) {
        if (id == B_RETOUR) { aller(E_EXPLO); exp_t_constr = 0; return true; }
        if (id == B_EXP_PLUSREG) { exp_radio_complet = true; aller(E_RADIO); return true; }
        if (id == B_EXP_PAS) { cfg::R.pas = (uint8_t)((cfg::R.pas + 1) % cfg::NB_PAS); cfg::marquer(); return true; }
        if (id == B_EXP_MODE) { changer_mode(cfg::R.mode + 1); return true; }
        return false;
    }
    if (id == B_EXP_AIDE) { exp_t_aide = 0; return true; }
    if (id == B_RETOUR || id == B_EXP_PARENT) { exp_retour_niv(); return true; }
    if (id == B_EXP_CENTRE) { if (exp_prof) exp_retour_niv(); return true; }
    if (id == B_EXP_BAS) { aller(E_ECOUTE); return true; }
    if (id == B_EXP_ECOUTER) { int i = exp_sel; exp_sel = -1; exp_ecouter(i); return true; }
    if (id == B_EXP_MESURER) {
        if (!qm_phase) { q_cat = exp_pile[exp_prof].nv == NV_HF ? quoi::OC : quoi::VHF; q_maj(); }
        q_mesurer(true);
        exp_t_constr = 0;
        return true;
    }
    if (id >= B_EXP_BULLE && id < B_EXP_BULLE + EXP_MAX) { exp_toucher_bulle(id - B_EXP_BULLE); return true; }
    if (id == B_TIR_FOND || id == B_MENU_G) return false;
    return false;
}

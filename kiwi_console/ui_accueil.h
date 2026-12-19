// ui_accueil.h - welcome screen at start-up ("Waterfall" design chosen by the user)
// Included in interface.cpp after ui_exploration.h.
//  - Background: a waterfall and a spectrum drawn only once in a PSRAM buffer (fast copy at each frame).
//  - Choice of the mode (Classic / Exploration), of the language (FR | EN), "Remember my settings",
//    "Show this screen at start-up", "Factory settings" (with confirmation), "Start" (8 s
//    countdown, stopped as soon as the screen is touched).
//  - NVS "accueil21" (1 byte): bit 0 = do not show any more, bit 1 = do not remember the settings.
//  - Factory settings: cfg::origine() (keeps receiver, position, frequency) + erasing of a few display,
//    audio and scan keys; favourites, WiFi, personal receivers, band memories and recents are kept.
//    Never a full NVS erase. Then the board restarts.

enum {
    B_ACC_CLASSIQUE = 2100, B_ACC_EXPLO, B_ACC_FR, B_ACC_EN, B_ACC_MEMO, B_ACC_AFFICHE, B_ACC_ORIGINE,
    B_ACC_DEMARRER, B_ACC_OUI, B_ACC_NON, B_ACC_FOND,
};
static uint16_t *acc_fond = nullptr;
static bool acc_fond_essaye = false;
static bool acc_auto = true;               // compte a rebours en cours
static uint32_t acc_t0 = 0, acc_t_redem = 0;
static bool acc_confirme = false;
static const int ACC_COMPTE_MS = 8000;

static void acc_ecrire()
{
    uint8_t v = (uint8_t)((acc_affiche ? 0 : 1) | (acc_memo ? 0 : 2));
    plat_nvs_ecrire("accueil21", &v, 1);
}

// background: waterfall (noise + carriers) over the whole screen, green spectrum at the top, frequency scale, cursor
static uint32_t acc_hash(uint32_t a)
{
    a ^= a >> 16; a *= 0x7feb352dU; a ^= a >> 15; a *= 0x846ca68bU; a ^= a >> 16;
    return a;
}
static void acc_fond_pret()
{
    if (acc_fond || acc_fond_essaye) return;
    acc_fond_essaye = true;
    acc_fond = (uint16_t *)plat_malloc_ps((size_t)gfx::PL * gfx::PH * sizeof(uint16_t));
    if (!acc_fond) return;
    const int PL_ = gfx::PL, PH_ = gfx::PH;
    // porteuses : position (pixels physiques), largeur, force, rythme (lignes allumees / eteintes)
    static const int16_t PX[] = { 70, 190, 268, 300, 376, 452, 520, 588, 640, 700, 726, 780 };
    static const uint8_t PLG[] = { 3, 5, 2, 3, 2, 4, 2, 3, 2, 6, 3, 2 };
    static const uint8_t PF[] = { 150, 230, 120, 140, 90, 170, 110, 150, 100, 220, 160, 120 };
    static const uint8_t PR[] = { 0, 0, 7, 11, 0, 5, 9, 0, 13, 0, 6, 8 };
    const int NP = sizeof PX / sizeof PX[0];
    for (int y = 0; y < PH_; y++) {
        uint16_t *l = acc_fond + (size_t)y * PL_;
        for (int x = 0; x < PL_; x++) {
            uint32_t h = acc_hash((uint32_t)(x * 7919 + y * 104729));
            int v = 20 + (int)(h % 34);
            for (int k = 0; k < NP; k++) {
                int d = x - PX[k];
                if (d < -PLG[k] || d > PLG[k]) continue;
                if (PR[k] && ((y / 9 + k) % PR[k]) < 2) continue;       // emission intermittente
                int f = PF[k] - abs(d) * PF[k] / (PLG[k] + 1);
                if (f > v) v = f - (int)(h % 20);
            }
            l[x] = wf::couleur(0, v < 0 ? 0 : (v > 255 ? 255 : v));
        }
    }
    // spectrum: base at y = 144 (physical), peaks on the carriers
    const int YB = 144;
    for (int x = 0; x < PL_; x++) {
        uint32_t h = acc_hash((uint32_t)x * 2654435761u);
        int hp = 10 + (int)(h % 14);
        for (int k = 0; k < NP; k++) {
            int d = x - PX[k];
            if (abs(d) > 14) continue;
            int p = (PF[k] - 40) * (14 - abs(d)) / 14;
            if (p > hp) hp = p;
        }
        if (hp > 130) hp = 130;
        for (int y = YB - hp; y < YB; y++) {
            uint16_t c = y < YB - hp + 3 ? rgb(74, 222, 128) : rgb(22, 150, 70);
            acc_fond[(size_t)y * PL_ + x] = c;
        }
    }
    // frequency scale strip and tuning cursor
    for (int y = YB; y < YB + 28; y++)
        for (int x = 0; x < PL_; x++) acc_fond[(size_t)y * PL_ + x] = rgb(8, 14, 26);
    for (int y = 0; y < PH_; y++) { acc_fond[(size_t)y * PL_ + 376] = AMBRE; acc_fond[(size_t)y * PL_ + 377] = AMBRE; }
    uint16_t *courant = gfx::fb;
    int a, b, c, d;
    decoupe_lire(&a, &b, &c, &d);
    gfx::fb = acc_fond;
    sans_decoupe();
    static const char *const ECH[4] = { "5 900", "6 000", "6 100", "6 200" };
    tr::brut++;
    for (int k = 0; k < 4; k++) {
        int x = 30 + k * 100;
        rect(x, 72, 1, 4, TXT2);
        texte(x, 75, ECH[k], POLICE_11, TXT2, 255, CENTRE);
    }
    tr::brut--;
    gfx::fb = courant;
    decoupe(a, b, c, d);
}

static void acc_ouvrir()
{
    acc_t0 = t_ms ? t_ms : 1;
    acc_auto = true;
    acc_confirme = false;
    aller(E_ACCUEIL);
}

static void acc_demarrer()
{
    acc_auto = false;
    cfg::pause_sauvegarde(!acc_memo);
    if (nav_exp) {
        exp_prof = 0;
        exp_pile[0].nv = NV_RACINE;
        exp_sel = -1;
        exp_t_constr = 0;
        aller(E_EXPLO);
        if (exp_aides < 3) { exp_aides++; uint8_t v = (uint8_t)exp_aides; plat_nvs_ecrire("exp_aide", &v, 1); exp_t_aide = t_ms ? t_ms : 1; }
    } else aller(E_RADIO);
}

static void acc_origine()
{
    cfg::origine();
    static const char *const CLES[] = { "vue8", "sep7", "spec6", "am9", "rx10", "bp_am", "gain_kiwi", "scan_opt", "scan_sens",
                                        "scan_bornes", "options", "options2", "options3", "suivre_web", "langue", "nav20",
                                        "exp_aide", "accueil21" };
    for (const char *c : CLES) plat_nvs_effacer(c);
    message("Réglages d'origine : redémarrage");
    acc_t_redem = t_ms ? t_ms : 1;
}

// mode choice card
static void acc_carte_mode(int x, int y, int l, int h, bool expl)
{
    bool on = expl == nav_exp;
    int id = expl ? B_ACC_EXPLO : B_ACC_CLASSIQUE;
    bool ap = tc_appui && tc_z.id == id;
    rect_arrondi(x, y, l, h, 8, on ? rgb(24, 52, 86) : (ap ? rgb(30, 40, 60) : rgb(18, 26, 42)), 245);
    contour_arrondi(x, y, l, h, 8, on ? 2.0f : 1.0f, on ? CYAN : LIGNE);
    uint16_t ci = on ? CYAN : TXT2;
    float cx = x + 16.0f, cy = y + h / 2.0f;
    if (!expl) {                                       // petit spectre
        float px = cx - 9, py = cy + 6;
        static const float H[9] = { 2, 3, 10, 4, 2, 7, 3, 2, 1 };
        for (int k = 0; k < 9; k++) { float nx = cx - 9 + k * 2.3f, ny = cy + 6 - H[k]; trait(px, py, nx, ny, 1.2f, ci); px = nx; py = ny; }
        trait(cx - 10, cy + 8, cx + 10, cy + 8, 1.0f, ci);
    } else {                                           // bulles reliees
        disque(cx, cy, 3.5f, ci);
        const float P[4][2] = { { -8, -6 }, { 8, -6 }, { -8, 6 }, { 8, 6 } };
        for (auto &p : P) { trait(cx, cy, cx + p[0], cy + p[1], 1.0f, ci); anneau(cx + p[0], cy + p[1], 3.2f, 1.3f, ci); }
    }
    texte(x + 34, y + 3, expl ? "Exploration" : (tr::en() ? "Classic" : "Classique"), POLICE_16, TXT);
    texte(x + 34, y + 23, expl ? "Carte des récepteurs" : "Radio, spectre et waterfall,", POLICE_11, TXT2);
    texte(x + 34, y + 35, expl ? "et mind map des stations" : "menus comme d'habitude", POLICE_11, TXT2);
    if (on) {
        disque(x + l - 12, y + 11, 6, CYAN);
        trait(x + l - 15, y + 11, x + l - 13, y + 13.5f, 1.5f, SOMBRE);
        trait(x + l - 13, y + 13.5f, x + l - 9, y + 8.5f, 1.5f, SOMBRE);
    }
    zone(x, y, l, h, id);
}

static void acc_case(int x, int y, bool on, const char *t, int id)
{
    bool ap = tc_appui && tc_z.id == id;
    rect_arrondi(x, y, 13, 13, 3, on ? CYAN : (ap ? BTN : rgb(10, 16, 30)));
    if (!on) contour_arrondi(x, y, 13, 13, 3, 1, TXT2);
    else { trait(x + 3, y + 6.5f, x + 5.5f, y + 9.5f, 1.6f, SOMBRE); trait(x + 5.5f, y + 9.5f, x + 10, y + 3.5f, 1.6f, SOMBRE); }
    int l = texte(x + 19, y - 1, t, POLICE_11, TXT);
    zone(x - 3, y - 4, l + 26, 20, id);
}

static void ecran_accueil()
{
    acc_fond_pret();
    if (acc_fond) gfx::copier(acc_fond);
    else rect(0, 0, W, 240, FOND);
    if (!acc_t0) acc_t0 = t_ms ? t_ms : 1;
    if (tc_appui) acc_auto = false;                    // touching the screen stops the countdown
    // titre
    rect_arrondi(86, 13, 228, 50, 10, rgb(10, 16, 30), 240);
    contour_arrondi(86, 13, 228, 50, 10, 1, LIGNE);
    tr::brut++;
    int lk = largeur_texte("KiwiSDR", POLICE_22), lp = largeur_texte("P4", POLICE_22);
    int xt = CX - (lk + 8 + lp) / 2;
    texte(xt, 16, "KiwiSDR", POLICE_22, TXT);
    texte(xt + lk + 8, 16, "P4", POLICE_22, AMBRE);
    tr::brut--;
    {
        char s[64];
        snprintf(s, sizeof s, "%s · %s", tr::t("Client KiwiSDR autonome"), KIWI_VERSION);
        tr::brut++;
        texte(CX, 46, s, POLICE_11, TXT2, 255, CENTRE);
        tr::brut--;
    }
    // choices panel
    rect_arrondi(8, 95, 384, 140, 10, rgb(10, 16, 30), 238);
    contour_arrondi(8, 95, 384, 140, 10, 1, LIGNE);
    acc_carte_mode(14, 101, 183, 53, false);
    acc_carte_mode(204, 101, 182, 53, true);
    // language
    {
        int x = 16, y = 162, l = 92, h = 24, lh = l / 2;
        rect_arrondi(x, y, l, h, 7, BTN);
        contour_arrondi(x, y, l, h, 7, 1, CYAN);
        for (int c = 0; c < 2; c++) {
            bool on = (c == 1) == tr::en();
            int xc = x + c * lh;
            if (on) rect_arrondi(xc + 2, y + 2, lh - 4, h - 4, 5, melange(BTN, CYAN, 70));
            int fx = xc + 5, fy = y + 6;
            if (c == 0) {
                rect(fx, fy, 5, 12, rgb(0, 85, 164)); rect(fx + 5, fy, 5, 12, rgb(255, 255, 255)); rect(fx + 10, fy, 5, 12, rgb(239, 65, 53));
            } else {
                rect(fx, fy, 15, 12, rgb(1, 33, 105));
                trait(fx, fy, fx + 15, fy + 12, 1.8f, rgb(255, 255, 255)); trait(fx + 15, fy, fx, fy + 12, 1.8f, rgb(255, 255, 255));
                rect(fx, fy + 4, 15, 4, rgb(255, 255, 255)); rect(fx + 5, fy, 4, 12, rgb(255, 255, 255));
                rect(fx, fy + 5, 15, 2, rgb(200, 16, 46)); rect(fx + 6, fy, 2, 12, rgb(200, 16, 46));
            }
            tr::brut++;
            texte(fx + 18, y + 5, c == 0 ? "FR" : "EN", POLICE_13, on ? SOMBRE : TXT2);
            tr::brut--;
            zone(xc, y, lh, h, B_ACC_FR + c);
        }
    }
    acc_case(116, 160, acc_memo, "Se souvenir de mes réglages", B_ACC_MEMO);
    acc_case(116, 177, acc_affiche, "Afficher au démarrage", B_ACC_AFFICHE);
    {   // factory settings: button on two lines (as in the design)
        bool ap = tc_appui && tc_z.id == B_ACC_ORIGINE;
        rect_arrondi(300, 158, 85, 32, 7, ap ? melange(BTN, TXT, 60) : BTN);
        contour_arrondi(300, 158, 85, 32, 7, 1, LIGNE);
        tr::brut++;
        texte(342, 160, tr::en() ? "Restore" : "Réglages", POLICE_11, TXT, 255, CENTRE);
        texte(342, 173, tr::en() ? "defaults" : "d'origine", POLICE_11, TXT, 255, CENTRE);
        tr::brut--;
        zone(300, 156, 85, 36, B_ACC_ORIGINE);
    }
    // demarrer + compte a rebours
    {
        bool ap = tc_appui && tc_z.id == B_ACC_DEMARRER;
        rect_arrondi(14, 198, 372, 32, 9, ap ? melange(BLEU, TXT, 60) : BLEU);
        triangle(30, 206, 30, 222, 42, 214, SOMBRE);
        texte(50, 205, "Démarrer", POLICE_16, SOMBRE);
        zone(14, 196, 372, 36, B_ACC_DEMARRER);
        if (acc_auto) {
            uint32_t ec = t_ms - acc_t0;
            int reste = (int)((ACC_COMPTE_MS - (int)ec + 999) / 1000);
            if (reste < 1) reste = 1;
            float cx = 370, cy = 214;
            disque(cx, cy, 10, rgb(10, 16, 30));
            float p = ec >= (uint32_t)ACC_COMPTE_MS ? 1 : ec / (float)ACC_COMPTE_MS;
            arc(cx, cy, 9, 2, -1.5708f, -1.5708f + 6.2832f * (1 - p), CYAN);
            char n[4];
            snprintf(n, sizeof n, "%d", reste);
            texte((int)cx, (int)cy - 7, n, POLICE_13, TXT, 255, CENTRE);
            if (ec >= (uint32_t)ACC_COMPTE_MS && !acc_confirme) { acc_demarrer(); return; }
        }
    }
    // confirmation of the factory settings
    if (acc_confirme) {
        rect(0, 0, W, 240, NOIR, 150);
        zone(0, 0, W, 240, B_ACC_FOND);
        int x = 60, y = 56, l = 280, h = 130;
        rect_arrondi(x, y, l, h, 10, rgb(16, 24, 40));
        contour_arrondi(x, y, l, h, 10, 1.5f, AMBRE);
        texte(CX, y + 12, "Revenir aux réglages d'origine ?", POLICE_16, TXT, 255, CENTRE);
        texte(CX, y + 40, "Langue, volume, filtres, scan, écrans…", POLICE_11, TXT2, 255, CENTRE);
        texte(CX, y + 54, "reviennent comme au premier jour.", POLICE_11, TXT2, 255, CENTRE);
        texte(CX, y + 68, "Wi-Fi, favoris et récepteurs sont gardés.", POLICE_11, VERT, 255, CENTRE);
        bool ao = tc_appui && tc_z.id == B_ACC_OUI;
        rect_arrondi(x + 30, y + 90, 104, 28, 7, ao ? melange(AMBRE, TXT, 60) : AMBRE);
        texte(x + 82, y + 96, "Oui, remettre", POLICE_13, SOMBRE, 255, CENTRE);
        zone(x + 30, y + 90, 104, 28, B_ACC_OUI);
        bouton(x + 146, y + 90, 104, 28, "Annuler", B_ACC_NON, 0, POLICE_13);
    }
    if (acc_t_redem && t_ms - acc_t_redem > 1500) { acc_t_redem = 0; plat_redemarrer(); }
}

static bool acc_action(int id)
{
    if (id == B_ACC_REG_OUVRIR) { acc_ouvrir(); acc_auto = false; return true; }
    if (id == B_ACC_REG_AFFICHE) { acc_affiche = !acc_affiche; acc_ecrire(); return true; }
    if (ecran != E_ACCUEIL) return false;
    acc_auto = false;
    if (acc_confirme) {
        if (id == B_ACC_OUI) { acc_confirme = false; acc_origine(); }
        else if (id == B_ACC_NON) acc_confirme = false;
        return true;
    }
    switch (id) {
    case B_ACC_CLASSIQUE: case B_ACC_EXPLO: {
        nav_exp = id == B_ACC_EXPLO;
        uint8_t v = nav_exp ? 2 : 1;
        plat_nvs_ecrire("nav20", &v, 1);
        return true;
    }
    case B_ACC_FR: case B_ACC_EN: langue_choisir(id == B_ACC_EN); return true;
    case B_ACC_MEMO: acc_memo = !acc_memo; acc_ecrire(); return true;
    case B_ACC_AFFICHE: acc_affiche = !acc_affiche; acc_ecrire(); return true;
    case B_ACC_ORIGINE: acc_confirme = true; return true;
    case B_ACC_DEMARRER: acc_demarrer(); return true;
    default: return true;
    }
}

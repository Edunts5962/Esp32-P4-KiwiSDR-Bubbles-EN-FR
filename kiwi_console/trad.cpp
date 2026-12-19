// trad.cpp - see trad.h
#include "trad.h"
#include "trad_table.h"
#include "plateforme.h"
#include <string.h>
#include <stdio.h>

namespace tr {

static bool s_en = false;
void (*manque)(const char *s, int n) = nullptr;
int brut = 0;   // check (simulator): piece without translation
bool en() { return s_en; }
void regler(bool e) { s_en = e; }

static const int TB = 256, NB = 6;
static PS_TAB(char, s_sortie, [NB][TB]);         // rotating buffers in PSRAM (text drawn just after)
static int s_tour = 0;

static bool chiffre(char c) { return c >= '0' && c <= '9'; }

// replaces each number with #; keeps the numbers (positions in src); returns false if too long
struct Nombres { int n; const char *d[8]; int l[8]; };
static bool normaliser(const char *s, int n, char *cle, int ncle, Nombres &nb)
{
    nb.n = 0;
    int k = 0;
    for (int i = 0; i < n;) {
        if (chiffre(s[i])) {
            int j = i + 1;
            for (;;) {
                while (j < n && chiffre(s[j])) j++;
                if (j + 1 < n && (s[j] == ' ' || s[j] == ',' || s[j] == '.') && chiffre(s[j + 1])) { j++; continue; }
                break;
            }
            if (nb.n < 8) { nb.d[nb.n] = s + i; nb.l[nb.n] = j - i; nb.n++; }
            if (k >= ncle - 1) return false;
            cle[k++] = '#';
            i = j;
        } else {
            if (k >= ncle - 1) return false;
            cle[k++] = s[i++];
        }
    }
    cle[k] = 0;
    return true;
}

static int chercher(const char *cle)
{
    int a = 0, b = TR_N - 1;
    while (a <= b) {
        int m = (a + b) / 2;
        int c = strcmp(cle, TR_FR[m]);
        if (c == 0) return m;
        if (c < 0) b = m - 1; else a = m + 1;
    }
    return -1;
}

// translates s[0..n) into out (appended at position *k); false if unknown
static bool morceau(const char *s, int n, char *out, int *k, int max)
{
    while (n > 0 && *s == ' ') { s++; n--; }               // surrounding spaces: kept as they are by the caller
    while (n > 0 && s[n - 1] == ' ') n--;
    if (n <= 1) return false;
    char cle[200];
    Nombres nb;
    if (n >= (int)sizeof cle || !normaliser(s, n, cle, sizeof cle, nb)) return false;
    int i = chercher(cle);
    if (i < 0) return false;
    int q = 0;
    for (const char *e = TR_EN[i]; *e && *k < max - 1; e++) {
        if (*e == '#' && q < nb.n) {
            for (int c = 0; c < nb.l[q] && *k < max - 1; c++) out[(*k)++] = nb.d[q][c];
            q++;
        } else out[(*k)++] = *e;
    }
    return true;
}

static const char *const SEP[] = { " · ", "  ›", " › ", " : ", " — ", " – ", "\n", ", " };
static const int NSEP = sizeof SEP / sizeof SEP[0];

const char *t(const char *s)
{
    if (!s_en || brut || !s || !s[0] || !s[1]) return s;
    int n = (int)strlen(s);
    if (n >= TB - 8) return s;
    bool lettre = false;
    for (int i = 0; i < n && !lettre; i++) lettre = (s[i] >= 'a' && s[i] <= 'z') || (s[i] >= 'A' && s[i] <= 'Z') || (uint8_t)s[i] >= 0xC0;
    if (!lettre) return s;
    char *out = s_sortie[s_tour];
    s_tour = (s_tour + 1) % NB;
    int k = 0;
    // whole sentence (with its edge spaces)
    int a = 0, b = n;
    while (a < b && s[a] == ' ') a++;
    while (b > a && s[b - 1] == ' ') b--;
    for (int i = 0; i < a; i++) out[k++] = ' ';
    if (morceau(s + a, b - a, out, &k, TB)) {
        for (int i = b; i < n && k < TB - 1; i++) out[k++] = ' ';
        out[k] = 0;
        return out;
    }
    // pieces separated by " · ", " : ", ", "...
    k = 0;
    bool change = false;
    int i = 0;
    while (i < n) {
        int pos = n, ls = 0;
        for (int j = i; j < n && pos == n; j++)
            for (int q = 0; q < NSEP; q++) {
                int l = (int)strlen(SEP[q]);
                if (j + l <= n && !memcmp(s + j, SEP[q], l)) { pos = j; ls = l; break; }
            }
        // the piece s[i..pos) with its edge spaces
        int x = i, y = pos;
        while (x < y && s[x] == ' ') { if (k < TB - 1) out[k++] = ' '; x++; }
        int fin_esp = 0;
        while (y > x && s[y - 1] == ' ') { y--; fin_esp++; }
        int k0 = k;
        if (morceau(s + x, y - x, out, &k, TB)) change = true;
        else { if (manque) manque(s + x, y - x); k = k0; for (int c = x; c < y && k < TB - 1; c++) out[k++] = s[c]; }
        for (int c = 0; c < fin_esp && k < TB - 1; c++) out[k++] = ' ';
        if (ls == 3 && !memcmp(s + pos, " : ", 3)) { if (k < TB - 2) { out[k++] = ':'; out[k++] = ' '; } }   // English punctuation
        else for (int c = 0; c < ls && k < TB - 1; c++) out[k++] = s[pos + c];
        i = pos + ls;
    }
    out[k] = 0;
    return change ? out : s;
}

}  // namespace tr

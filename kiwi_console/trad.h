// trad.h - board interface in French or in English
// The French text of the program is translated at drawing time (gfx::texte, largeur_texte):
// each number is replaced by # to find the sentence in the table (trad_table.h, in flash),
// then put back in place. A missing sentence is cut into pieces (" · ", " : ", ", "...) translated one by one;
// what stays unknown (station names, receiver names) is shown as it is.
#pragma once

namespace tr {
bool en();                       // English chosen
void regler(bool en);            // only changes the language (the NVS saving is done by the interface)
const char *t(const char *s);
extern int brut;                 // > 0: text as it is (version log, decoded text)
extern void (*manque)(const char *s, int n);   // check: called for a piece without translation (nullptr on the board)    // text to display (s itself if there is nothing to translate)
}

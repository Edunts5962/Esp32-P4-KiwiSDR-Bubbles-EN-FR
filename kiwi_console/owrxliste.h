// owrxliste.h - list of the OpenWebRX receivers that receive above 30 MHz (VHF / UHF)
//
// Source: the ReceiverBook map (www.receiverbook.de/map?type=openwebrx&band=fr-vhf, then fr-uhf).
// The page contains the list in JSON ("var receivers = [...]"); it is read as the
// download goes, one receiver at a time. The list is also kept on the SD card
// (/kiwi/vhf.txt): it stays available if the site changes or does not answer.
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace owl {

struct RecepteurVHF {
    char nom[56];
    char url[96];          // "https://host:port/path/"
    float lat, lon;
    uint16_t km;           // distance from the set position (65000 = unknown)
    uint8_t bandes;        // 1 VHF (30-300 MHz), 2 UHF (300 MHz - 3 GHz)
};

const int MAX_VHF = 600;
extern const char *const URL_VHF;     // the two pages to download
extern const char *const URL_UHF;

// download (network task): start, pieces of each page, end
void debut_liste();
void debut_page(uint8_t bande);       // 1 = VHF, 2 = UHF
void octets(const char *d, size_t n);
void fin_liste(bool ok, const char *raison = nullptr);
void charger_sd();                    // at start-up
int nb();
const char *etat_liste();
void recalculer_distances();

// search (name, address; without capitals or accents) sorted by distance; empty text = all
int chercher(const char *texte, const RecepteurVHF **sortie, int nmax);

// text analysis (tests): one JSON object of the map -> receivers added
int lire_objet(const char *obj, uint8_t bande);

}  // namespace owl

// =====================================================================
// zip_flux.h - "stored" ZIP archive (no compression) written on the fly
// Used to download a session of screenshots (JPEGs: already
// compressed, ZIP compression would gain nothing). The total size is
// known in advance (HTTP Content-Length header); the CRC of each file
// is computed during the sending and placed in a descriptor after the data
// (bit 3 of the flags), then in the central directory.
// Portable (no Arduino dependency): checked on PC with Python zipfile.
// =====================================================================
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace zipf {

inline uint32_t crc32(uint32_t crc, const uint8_t *d, size_t n)
{
    static uint32_t T[256];
    static bool pret = false;
    if (!pret) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            T[i] = c;
        }
        pret = true;
    }
    crc = ~crc;
    while (n--) crc = T[(crc ^ *d++) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

struct Entree { char nom[40]; uint32_t taille, crc, decalage; };

inline void le16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
inline void le32(uint8_t *p, uint32_t v) { le16(p, (uint16_t)v); le16(p + 2, (uint16_t)(v >> 16)); }

// exact size of the archive for these files (names and sizes)
inline uint32_t taille_totale(const Entree *e, int n)
{
    uint32_t t = 22;                                     // end of the central directory
    for (int i = 0; i < n; i++) {
        uint32_t ln = (uint32_t)strlen(e[i].nom);
        t += 30 + ln + e[i].taille + 16;                 // local header + data + descriptor
        t += 46 + ln;                                    // central directory
    }
    return t;
}

// local header (CRC and sizes at zero: they follow the data); returns its length
inline size_t entete_local(uint8_t *b, const Entree &e, uint16_t heure, uint16_t date)
{
    size_t ln = strlen(e.nom);
    memset(b, 0, 30);
    le32(b, 0x04034B50);
    le16(b + 4, 20);                                     // version 2.0
    le16(b + 6, 0x0008);                                 // bit 3: descriptor after the data
    le16(b + 8, 0);                                      // stored
    le16(b + 10, heure); le16(b + 12, date);
    le16(b + 26, (uint16_t)ln);
    memcpy(b + 30, e.nom, ln);
    return 30 + ln;
}

inline size_t descripteur(uint8_t *b, const Entree &e)
{
    le32(b, 0x08074B50); le32(b + 4, e.crc); le32(b + 8, e.taille); le32(b + 12, e.taille);
    return 16;
}

inline size_t central(uint8_t *b, const Entree &e, uint16_t heure, uint16_t date)
{
    size_t ln = strlen(e.nom);
    memset(b, 0, 46);
    le32(b, 0x02014B50);
    le16(b + 4, 20); le16(b + 6, 20);
    le16(b + 8, 0x0008); le16(b + 10, 0);
    le16(b + 12, heure); le16(b + 14, date);
    le32(b + 16, e.crc); le32(b + 20, e.taille); le32(b + 24, e.taille);
    le16(b + 28, (uint16_t)ln);
    le32(b + 42, e.decalage);
    memcpy(b + 46, e.nom, ln);
    return 46 + ln;
}

inline size_t fin(uint8_t *b, int n, uint32_t taille_central, uint32_t debut_central)
{
    memset(b, 0, 22);
    le32(b, 0x06054B50);
    le16(b + 8, (uint16_t)n); le16(b + 10, (uint16_t)n);
    le32(b + 12, taille_central); le32(b + 16, debut_central);
    return 22;
}

// MS-DOS date and time from a date (year, month 1-12, day, h, min, s)
inline void dos(int an, int mo, int j, int h, int mi, int s, uint16_t *heure, uint16_t *date)
{
    if (an < 1980) { an = 1980; mo = 1; j = 1; }
    *heure = (uint16_t)((h << 11) | (mi << 5) | (s / 2));
    *date = (uint16_t)(((an - 1980) << 9) | (mo << 5) | j);
}

}  // namespace zipf

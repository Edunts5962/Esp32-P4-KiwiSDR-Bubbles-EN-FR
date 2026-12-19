// plateforme.h - what the core of the program asks of the hardware.
// Implemented by kiwi_console.ino (ESP32-P4 GUITION JC4880P443C_I_W board) and by the PC simulator
// (tools/simulator/sim_main.cpp). Everything else (KiwiSDR protocol,
// audio, waterfall, decoders, screens) is identical on both.
#pragma once
#include <stdint.h>
#include <stddef.h>

uint32_t plat_ms();
void *plat_malloc_ps(size_t n);
void plat_free_ps(void *p);              // frees what plat_malloc_ps gave
void plat_journal(const char *canal, const char *nom, const char *valeur);   // serial monitor
void plat_luminosite(int pct);            // backlight 5..100 %
void plat_volume(int pct);                // ES8311 codec volume, 0 = mute
void plat_ampli(bool actif_bas);          // level of the speaker amplifier pin
void plat_etalonner();                    // starts the touch calibration again

bool plat_nvs_lire(const char *cle, void *buf, size_t n);
// checked write; nothing is written if the content is already the same; n = 0 erases the key.
// false: not saved (settings memory full): counted, logged with the key name, message on the screen.
bool plat_nvs_ecrire(const char *cle, const void *buf, size_t n);
void plat_nvs_effacer(const char *cle);
uint32_t plat_nvs_echecs();               // number of writes refused since start-up
// NVS partition usage: entries (32 B) used, really available (excluding the reserve page), total
bool plat_nvs_bilan(uint32_t *utilisees, uint32_t *disponibles, uint32_t *total);

// ---- network ----
enum { WIFI_AUCUN = 0, WIFI_CONNEXION, WIFI_OK, WIFI_POINT_ACCES };
int plat_wifi_etat();
const char *plat_wifi_nom();              // current network (or access point)
const char *plat_wifi_ip();               // web portal address
const char *plat_wifi_mdp();              // password of the board access point
int plat_wifi_rssi();                     // dBm, 0 if unknown
void plat_wifi_oublier();                 // erases the saved WiFi, restarts as an access point
void plat_redemarrer();                   // board restart (factory settings)

// (non-blocking) request to download the public KiwiSDR list
void plat_liste_telecharger();
bool plat_liste_en_cours();
void plat_fm_liste_telecharger();         // list of FM-DX servers (servers.fmdx.org)
bool plat_fm_liste_en_cours();
// KY-040 rotary knob (CLK IO2, DT IO14, SW IO21): steps since the last call, button pressed;
// false if absent
bool plat_molette(int *crans, bool *appui);
void plat_vhf_liste_telecharger();        // VHF/UHF OpenWebRX receivers (receiverbook.de)
bool plat_vhf_liste_en_cours();

// ---- SD card ----
bool plat_sd();
const char *plat_sd_etat();               // "29,7 Go libres" or the reason of the failure
bool plat_sd_relire();                    // new reading (card inserted after start-up), blocking
bool plat_sd_formater();                  // formats to FAT32 (unreadable card), blocking
// recording: opens / appends / closes a file on the SD
bool plat_fichier_ouvrir(const char *chemin);
bool plat_fichier_ecrire(const void *d, size_t n);
bool plat_fichier_ecrire_a(size_t pos, const void *d, size_t n);   // rewrites (WAV/BMP header)
void plat_fichier_fermer();
// small text files of the SD card (independent of the file above)
char *plat_texte_lire(const char *chemin, size_t max);   // malloc (to free with free), nullptr if missing
bool plat_texte_ecrire(const char *chemin, const char *d, size_t n);
const char *plat_raison_demarrage();      // "mise sous tension", "plantage du programme"...
int plat_noaa();                          // propagation reading (NOAA): 0 active, 2 off, 3 off after a restart in the middle of a reading
void plat_noaa_regler(bool active);
size_t plat_nvs_taille(const char *cle);  // size of what is saved under this key (0: nothing)
bool plat_texte_ajouter(const char *chemin, const char *d, size_t n);   // appends at the end of the file (SD card)
uint32_t plat_epoch();                    // UTC time (seconds since 1970, network time); 0 if unknown
uint64_t plat_epoch_ms();                 // the same in milliseconds (FT8); 0 if unknown
void plat_horodatage(char *s, size_t n);  // "20261108-0612" (network time) or counter

// ---- monitor (diagnostics) ----
// Measurements taken once a second by a small task of the board (independent of the screen and the network).
struct PlatMoniteur {
    uint32_t numero;          // increases at each measurement (if it no longer moves, the measuring task is stuck)
    uint32_t t_ms;            // time of the measurement (plat_ms)
    int cpu[2];               // load of each core over the last second, in % (-1: unknown)
    char tache[2][16];        // task that worked most on each core
    int tache_pct[2];         // ... and its share of the core, in %
    uint32_t ram_libre;       // free internal memory (bytes)
    uint32_t ram_bloc;        // largest contiguous block (bytes)
    uint32_t psram_libre;     // free PSRAM (bytes)
    char pile_nom[16];        // task closest to a stack overflow
    uint32_t pile_min;        // ... what it has left (bytes)
    uint32_t ram_min;         // lowest internal memory since start-up
    uint32_t wifi_coupures;   // WiFi losses while in use
    uint32_t relances;        // KiwiSDR reconnections for dead link
};
bool plat_moniteur(PlatMoniteur *m);   // copies the last measurement; false if none
// tests on demand (monitor buttons). They only raise a flag: the network task acts.
bool plat_test_wifi();       // turns the WiFi off for 30 s, then the normal automatic reconnection; false if not connected
bool plat_test_liaison();    // ignores everything coming from the receiver for 12 s (dead link); false if not listening

// ---- ESP32-P4: JPEG screenshots (SD card, sessions, web portal) ----
// The interface calls plat_capture_cadre() at each frame, just before drawing the photo button:
// if a screenshot is requested, the image (800 x 480, without the button) is copied for the JPEG encoder.
void plat_capture_demander(const char *origine);   // photo button, web portal, serial monitor
void plat_capture_cadre(const uint16_t *image);
void plat_capture_session();                       // the next screenshots go into a new session
bool plat_capture_bouton();                        // the photo button is displayed
// state: current session (0: none), screenshots in this session, screenshot being encoded
void plat_capture_etat(int *session, int *nombre, bool *occupee);
bool plat_radio_auto();                             // connection to the last receiver at start-up (P4: no)

// large work array in PSRAM instead of internal memory.
// On the P4, static internal memory (.bss) is taken from the same reserve as the DMA memory that the Wi-Fi
// (ESP-Hosted SDIO) needs. An array reference keeps exactly the previous usage (t[i], sizeof t,
// memcpy(t, ...)): only the location changes. The array is zeroed like a static variable.
// Usage:  static PS_TAB(float, s_spec, [L]);      or      static PS_TAB(char, t, [N][64]);
#include <string.h>
#include <type_traits>
template <typename A> static inline A &ps_ref()
{
    static_assert(std::is_trivially_default_constructible<typename std::remove_all_extents<A>::type>::value &&
                  std::is_trivially_destructible<typename std::remove_all_extents<A>::type>::value,
                  "PS_TAB : seulement pour des donnees simples");
    void *p = plat_malloc_ps(sizeof(A));
    memset(p, 0, sizeof(A));
    return *(A *)p;
}
#define PS_TAB(type, nom, dims) type (&nom) dims = ps_ref<type dims>()
// same thing for a single structure (static PS_OBJ(Etat, mr); then mr.x as before)
#define PS_OBJ(type, nom) type &nom = ps_ref<type>()

// Memory screen (DMA diagnostics)
struct PlatMemoire {
    uint32_t dma_libre, dma_bloc, dma_min;          // DMA-capable internal memory (the one of the ESP-Hosted Wi-Fi)
    uint32_t int_libre, int_bloc, int_min;          // all the internal memory
    uint32_t ps_libre, ps_bloc;                     // PSRAM
    uint32_t seuil_libre, seuil_bloc;               // connection admission (24576 / 16384, never lowered)
    uint32_t refus;                                 // connections or downloads postponed for lack of DMA memory
    uint32_t alloc_echecs, alloc_taille, alloc_caps;// failed allocations, the last one
    uint32_t rx_psram, rx_secours, rx_echecs;       // ESP-Hosted guard: SDIO receive buffers
    bool tableaux_psram;                            // the large arrays are indeed in PSRAM
};
void plat_memoire(PlatMemoire *m);
void plat_memoire_raz();                            // resets the counters (refusals, failed allocations)

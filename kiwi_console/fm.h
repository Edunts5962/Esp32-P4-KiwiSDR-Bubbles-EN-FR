// fm.h - FM-DX Webserver client: FM tuners shared on the Internet (TEF6686, XDR...)
//
// Two WebSockets to the server (opened by the platform, as for the KiwiSDR):
//   <base>text   tuner status in JSON (frequency, signal, RDS, transmitter), commands "T98500"
//   <base>audio  MP3 sound after the request {"type":"fallback","data":"mp3"}
// The MP3 is decoded here (minimp3) and sent to the audio buffer (aud::).
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace fm {

enum Canal { TEXTE = 0, SON = 1 };
enum Etat { ARRET = 0, CONNEXION, ACTIF, PERDU };

struct Info {
    int etat;
    char message[48];
    char serveur[48];
    char url[100];
    float mhz;              // tuner frequency
    float sig;              // dBf
    bool stereo, rds;
    char ps[12];            // RDS station name
    char rt[68];            // RDS text
    char pi[6];
    int auditeurs;
    char tx[40];            // identified transmitter (FMLIST database)
    char tx_ville[32];
    char tx_pays[24];
    int tx_km;
    float tx_erp;           // kW
    int son_hz;             // decoded MP3 rate (0 = no sound yet)
    int kbps;               // MP3 rate received
    uint32_t trames;        // decoded MP3 frames
    int charge;             // % of time spent decoding the MP3
    float mhz_serveur;      // frequency announced by the server (0 as long as it has said nothing)
    uint32_t maj;           // number of status messages received from the server (autoscan: new measurements)
};

void init();
void connecter(const char *url, const char *nom);
void deconnecter();
bool actif();                       // chosen FM (even while connecting)
void accorder(float mhz);           // changes the tuner frequency (if the server allows it)
void info(Info *dst);               // copy of the status
const char *message();

// platform
uint32_t generation();
bool cible(char *hote, size_t nh, uint16_t *port, bool *tls, char *base, size_t nb);
void ouvert(int canal);
void ferme(int canal);
void recu(int canal, const uint8_t *d, size_t n);
bool sortant(int canal, char *buf, size_t n);
void tic(uint32_t ms);

}  // namespace fm

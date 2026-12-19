// ws_client.h - small WebSocket client (RFC 6455) for the KiwiSDR
//
// Replaces the WebSockets library: that one refuses messages larger
// than 15 KB, yet the KiwiSDR sends its configuration (often 20 to 60 KB) as soon as
// it connects. Here the messages are reassembled in a buffer that grows on
// demand (PSRAM), up to 512 KB.
//
// Usage (a single task):
//   ws.connecter(host, port, "/123/SND", origin)    blocking, ~5 s maximum
//   while (ws.lire(&d, &n) > 0) { ... }             non-blocking, to call often
//   ws.envoyer_texte("SET ...")
#pragma once
#include <Arduino.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>

class WsClient {
public:
    // tls: 1 = encrypted (wss), 0 = no, -1 = according to the port (443 = encrypted)
    bool connecter(const char *hote, uint16_t port, const char *chemin, const char *origine, int tls = -1);
    void fermer();
    bool ouvert() { return m_ouvert; }
    bool envoyer_texte(const char *t);
    // 1 = a complete message in *d / *n (valid until the next call),
    // 0 = nothing new, -1 = connection closed (see code_fermeture())
    int lire(const uint8_t **d, size_t *n);
    uint16_t code_fermeture() const { return m_code; }
    const char *erreur() const { return m_err; }
    const char *redirection() const { return m_redir; }   // "Location" of a 301/302/307/308 answer, otherwise ""

private:
    bool envoyer_trame(uint8_t opcode, const uint8_t *d, size_t n);
    bool reserver(uint8_t **buf, size_t *cap, size_t besoin);
    void echec(const char *e);

    WiFiClient m_tcp;
    WiFiClientSecure m_tls;
    Client *m_c = nullptr;
    bool m_ouvert = false;
    uint16_t m_code = 0;
    char m_err[96] = "";
    char m_redir[160] = "";

    // raw reception (bytes not yet cut into frames)
    uint8_t *m_rx = nullptr;
    size_t m_rx_cap = 0, m_rx_n = 0;
    // message being reassembled (fragmented frames)
    uint8_t *m_msg = nullptr;
    size_t m_msg_cap = 0, m_msg_n = 0;
    bool m_frag = false;
    size_t m_a_retirer = 0;     // frame returned at the last lire(), to remove at the next
};

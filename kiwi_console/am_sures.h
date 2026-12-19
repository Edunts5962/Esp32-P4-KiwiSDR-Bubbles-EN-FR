// am_sures.h - "reliable" AM stations (shortwave) that transmit continuously or nearly so
//
// List checked on 18/12/2026 in the BDXC guides for the winter season 2026/27 (B26, updated on
// 7/12/2026) and on the stations' pages. Times are in UTC. CHU (Canada) is no longer listed: the
// station stopped transmitting in June 2026. Schedules change at the end of March (summer season): check again.
// This file does not depend on the hardware: it also runs in the PC simulator.
#pragma once
#include <stdint.h>

namespace ams {

struct Station {
    const char *nom;        // "Channel 292"
    const char *pays;       // "Allemagne" (country, as shown on screen)
    const char *info;       // "musique, variétés · 10 kW" (programme, as shown on screen)
    float khz;
    int16_t debut, fin;     // UTC minutes; start == end: 24 hours a day
    float lat, lon;         // transmitter
};

int nb();
const Station &station(int i);
// on the air at this time (UTC epoch in seconds); epoch 0 (unknown time): true
bool a_lantenne(const Station &s, uint32_t epoch);
// minutes before the next start (0 if on the air)
int minutes_avant(const Station &s, uint32_t epoch);
// "24 h/24" or "07:50 – 03:00 UTC"
void horaire(const Station &s, char *dst, int n);

}  // namespace ams

// p4_fichiers.h - SD card explorer in the web page (Windows 11 style)
// Everything goes through the gallery server (port 8080, its own task): a copy or an upload of
// several MB never blocks the network task that keeps the KiwiSDR link alive.
// Delete = move to /Corbeille (restorable); the page has a "Protection" box ticked by default.
#pragma once
#include <WebServer.h>

namespace fx {
void routes(WebServer &g);          // explorer routes on the gallery server (8080)
void renvoi(WebServer &w);          // port 80: /fichiers redirects to port 8080
}

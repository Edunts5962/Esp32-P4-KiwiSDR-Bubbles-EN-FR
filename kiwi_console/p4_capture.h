// =====================================================================
// p4_capture.h - JPEG screenshots of the ESP32-P4 board
//   - the interface requests a screenshot (photo button, web page, serial monitor);
//   - at the next frame, the 800 x 480 image is copied (about 1 ms);
//   - a background task encodes it with the P4 hardware JPEG encoder
//     (quality 95, YUV444) and writes it to the SD card:
//       /kiwi/captures/S0001/0001_RADIO.jpg, 0002_MENU.jpg...
//     one session = one folder; a new session at each start-up
//     (at the first screenshot) or on request;
//   - the last screenshot also stays in memory: /api/p4/screenshot.jpg
//   - web portal: list of sessions, images, ZIP archive of a session.
// =====================================================================
#pragma once
#include <stdint.h>
#include <WebServer.h>

namespace cap {
bool init();                                   // after the SD card; false: no JPEG encoder
void demander(const char *origine);
void cadre(const uint16_t *image);             // called at each frame by the interface
void nouvelle_session();
void etat(int *session, int *nombre, bool *occupee);
bool bouton();
void bouton_regler(bool oui);                  // saved in NVS by the caller
void web(WebServer &s);                        // routes /api/p4/capture...
// serial monitor
uint32_t total();
uint32_t echecs();
const char *derniere_raison();
}

// portail.h - embedded web portal (phone or PC, same network as the board)
//   - home WiFi (if the board is in "KiwiSDR-P4" access point mode)
//   - listener position (to sort the receivers by distance)
//   - personal receivers (address + optional password), direct listening
//   - address of the public list
#pragma once
#include <WebServer.h>

void portail_init(WebServer &s);
void plat_wifi_enregistrer(const char *ssid, const char *pass);   // in kiwi_console.ino

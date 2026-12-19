# Credits and component licences

The code of this project is under the **MIT** licence (see [LICENSE](LICENSE)), © 2026 Edunts5962.
The following third-party components **keep their own licence**:

| Component | Where | Author | Licence |
|---|---|---|---|
| ft8_lib (FT8 decoder) | `kiwi_console/src/ft8/` | Kārlis Goba — https://github.com/kgoba/ft8_lib | MIT ([text](licences/ft8_lib-MIT.txt)) |
| Helix HE-AAC decoder (AAC web radios) | `kiwi_console/src/helix_aac/` | RealNetworks, Inc. (Helix DNA project) | RealNetworks Public Source License (RPSL), see the header of each file |
| minimp3 (MP3 web radios and FM) | `kiwi_console/minimp3.h` | lieff — https://github.com/lieff/minimp3 | CC0 1.0 (public domain) |
| ST7701 display driver | `kiwi_console/src/lcd/` | Espressif Systems | Apache 2.0 ([text](licences/Apache-2.0.txt)) |
| Inter font (converted to bitmaps) | `kiwi_console/polices*.cpp` | Rasmus Andersson | SIL Open Font License 1.1 ([text](licences/Inter-OFL.txt)) |
| Land / sea world map | `kiwi_console/carte_monde.h` | global-land-mask (MIT), from NOAA GLOBE data | MIT / public domain |
| Aerodromes | `kiwi_console/aero_liste.h`, `carte_sd/kiwi/aero.txt` | OurAirports — https://ourairports.com | Public domain |
| GPT_KiwiHostedGuard_R16 | `library/` | written for this project | MIT (licence of this repository) |

The `licences/` folder holds the full texts. The Helix files keep their original licence header; they are not
compatible with the GPL, which is why this project uses the MIT licence.

## Services used by the board

The board connects to public services; please use them with respect:

- **KiwiSDR** (a project by John Seamons) and the public receiver lists (kiwisdr.com, rx.linkfanel.net);
- **OpenWebRX** and the receiverbook.de directory (VHF / UHF);
- **FM-DX Webserver** and the servers.fmdx.org list;
- the **Radio Browser** web radio directory (radio-browser.info);
- **NOAA SWPC** propagation indices (solar flux, Kp);
- approximate geolocation from the IP address (ip-api.com) and town search (Open-Meteo), to sort receivers by distance.

Thanks to all the receiver owners who share them freely.

## Thanks

This project follows the ESP32-S3 version [Esp32-KiwiSDR-client](https://github.com/Edunts5962/Esp32-KiwiSDR-client).
An earlier French-only edition (without the Exploration mode) is [Esp32-P4-KiwiSDR-client](https://github.com/Edunts5962/Esp32-P4-KiwiSDR-client).
Thanks to the users of the S3 version for their feedback and tests.

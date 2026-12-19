# Hardware

> [!CAUTION]
> Designed and tested **only** on the GUITION JC4880P443C_I_W_Y. Other ESP32-P4 boards are not supported
> (see the compatibility warning in the [README](../README.md)).

## The board

**GUITION JC4880P443C_I_W** (reference on the label: JC4880P443C_I_W_Y).

| Part | Detail |
|---|---|
| Processor | ESP32-P4 (chip revision "postv3"), 2 RISC-V cores at 400 MHz |
| Memory | 32 MB PSRAM, 16 MB flash |
| Wi-Fi | ESP32-C6 coprocessor (Wi-Fi 6, BLE 5), linked over SDIO by ESP-Hosted |
| Screen | 480 x 800 MIPI-DSI (ST7701S), used in landscape 800 x 480 |
| Touch | capacitive GT911 (I2C), two fingers |
| Sound | ES8311 codec and small built-in loudspeaker |
| Storage | microSD card reader |
| Power and programming | USB-C |

All pins and board constants are in `kiwi_console/p4_carte.h`.

## What else you need

- **A USB-C data cable** (not a charge-only cable), to flash and power the board.
- **A microSD card** (optional), formatted as **FAT32**: used for WAV recordings, screenshots, the file explorer
  of the web page and the worldwide aerodrome list (`carte_sd/kiwi/aero.txt`, copy it into the `kiwi` folder of the card).
- **A Wi-Fi router or access point** with Internet access (2.4 GHz).

No antenna and no radio receiver are needed: the board listens to KiwiSDR, OpenWebRX and FM-DX receivers shared
on the Internet.

## Do not

- **Do not reflash the ESP32-C6.** The program works with the Wi-Fi firmware delivered on the board.
- The C6 pins (18, 19, 14 to 17, reset 54) are reserved for ESP-Hosted: connect nothing to them.

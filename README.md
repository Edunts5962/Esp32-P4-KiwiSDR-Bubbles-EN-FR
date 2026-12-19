# Esp32-P4-KiwiSDR-Bubbles-EN-FR

**Standalone KiwiSDR client on ESP32-P4 with an 800 x 480 touch screen: listen to SDR receivers all over the world, no computer needed.**

**New: explore the radio world with bubbles.** Besides the classic radio screens, the *Exploration* mode shows shortwave bands,
stations, favourites and receivers as bubbles that you open with a finger, coloured by what the receiver really picks up.
Board interface in **English or French**, documentation in English.

> [!WARNING]
> **Beta test version.** This software has been tested on the board, but bugs may remain.
> It is provided as is, without any warranty: the author cannot be held responsible for any malfunction
> or damage resulting from its use. Your feedback is welcome to improve it.

> [!CAUTION]
> **Hardware compatibility: designed and tested only on the GUITION JC4880P443C_I_W_Y board.**
> Other ESP32-P4 boards are **not supported** and will most likely not work as is. Porting to another board
> means adapting the pin and board file (`kiwi_console/p4_carte.h`) and the drivers for: the MIPI-DSI display,
> the GT911 touch controller (I2C, INT, RST), the ES8311 audio codec (I2S, I2C, amplifier pin),
> the microSD card (SDMMC pins and power LDO) and the ESP-Hosted SDIO link to the ESP32-C6 Wi-Fi coprocessor.

| Exploration mode (bubbles) | Classic mode (Radio screen) |
|---|---|
| ![Exploration bubbles](images/screenshots_en/29_exploration_bubbles.png) | ![Radio screen](images/screenshots_en/01_radio_spectrum_waterfall.png) |

## Videos

- **Presentation video of the ESP32-P4 version:** YOUTUBE_LINK_TO_BE_ADDED
- Video of the previous version, on ESP32-S3: https://youtu.be/r_ivUljTay0
- Author's YouTube channel: https://www.youtube.com/@TheEdunts

## Highlight: the Exploration mode (bubbles)

A new way to find something to listen to, made for the finger:

- **Bubbles** around a centre: Shortwave, VHF / UHF, Safe AM, Favourites, Receivers (map), Decoder, **Surprise**
  (a station of the most active band) and **Recent** (your last 8 listenings).
- **Open a bubble** to go down a level: Shortwave › 49 m › the stations of that band.
- **Colours measured on the receiver's waterfall**, never guessed: green good reception, orange weak, red nothing
  received, grey not measured. A badge tells whether the source is a KiwiSDR or an OpenWebRX receiver.
- **Gestures**: one tap chooses, two quick taps listen, **two fingers held** show a details card, swipe left to go in,
  swipe right to go back, **Home** button to return to the first bubbles, long press to add a favourite.
- **Light listening screen**: frequency, mini waterfall (drag to tune), - / + step, volume, and *More settings* to open
  the full Radio screen.
- Volume by finger everywhere; the central bubble breathes with the sound.

| | |
|---|---|
| ![Shortwave bands](images/screenshots_en/30_exploration_shortwave.png) | ![Stations of the 49 m band](images/screenshots_en/31_exploration_band_stations.png) |
| ![Two-finger details card](images/screenshots_en/32_exploration_two_finger_card.png) | ![Light listening](images/screenshots_en/33_exploration_light_listening.png) |

Switch between **Classic** and **Exploration** from the welcome screen, from the bottom line of the main menu (☰), or
with the *Classic* button at the top right of the bubbles. FM stays in the Classic mode.

## Welcome screen

At start-up, a welcome screen (waterfall background) lets you choose **Classic** or **Explore**, the language
**FR | EN**, *Remember my settings* and *Show at startup*. **Start** counts down 8 s (touching the screen stops it).
*Restore defaults* asks for confirmation and keeps Wi-Fi, favourites and receivers.

| | |
|---|---|
| ![Welcome screen](images/screenshots_en/26_welcome_screen.png) | ![Restore defaults](images/screenshots_en/27_welcome_restore_defaults.png) |

## English or French

The board and its web page speak **English or French**:

- **The board starts in English.** Choose the language on the welcome screen, or with the **FR | EN** tile at the
  bottom of the main menu (☰, top left), in one tap. The choice is saved and kept after a restart.
- The **web page follows the board** automatically. It also has its own **FR | EN** button at the top.
- A few texts stay as they are: names of stations and receivers, decoded text (CW, RTTY, FT8).

| English | French |
|---|---|
| ![Main menu in English](images/screenshots_en/03_main_menu_fr_en_tile.png) | ![Main menu in French](images/screenshots_en/04_main_menu_french.png) |

An earlier French-only edition (without the Exploration mode) is [Esp32-P4-KiwiSDR-client](https://github.com/Edunts5962/Esp32-P4-KiwiSDR-client).

## Successor of the ESP32-S3 version

This project follows [Esp32-KiwiSDR-client](https://github.com/Edunts5962/Esp32-KiwiSDR-client), the version for
an ESP32-S3 board. On the ESP32-P4 you get the same spirit, only better:

- ESP32-P4 processor: two RISC-V cores at 400 MHz, both used;
- 32 MB of PSRAM and a 2D accelerator (PPA) for the display;
- large 800 x 480 MIPI-DSI screen, easier to read, finer rendering;
- more precise capacitive touch, two fingers (pinch);
- Wi-Fi 6 through the ESP32-C6 coprocessor;
- smoother display and faster FT8 decoding.

## What the board does

**Reception**
- **KiwiSDR** (0 to 30 MHz: shortwave, longwave, mediumwave): the public list of all receivers, sorted by distance,
  with search by name, town or country on an on-screen keyboard, or an address typed by hand.
- **OpenWebRX** (VHF / UHF), **FM-DX Webserver** (FM with RDS) and **web radios** (MP3 and AAC).
- AM, SAM, LSB, USB, CW and FM modes; bandwidth, AGC, noise reduction, noise blanker.
- **Direct**, **Smart RX** (automatic AM settings, automatic fine tuning) or **IQ Expert** (synchronous AM demodulation by the board).
- Local audio DSP: Off, Auto, Voice, Music, DX.
- **Reliable AM stations**: stations that are on the air almost all the time, with a search for the best receiver.
- **Best receiver**: compares several free KiwiSDRs (median of 5 measurements, audio gaps counted) and keeps the best.
- **What to hear**: what is open right now, from the time, the season and the propagation.
- **Scan** (band, favourites, FM) with squelch, pause 5 / 15 / 30 s, **Stay here**, MIN / MAX limits and zones;
  VHF channels (aircraft, marine, ham, PMR446).

**Display and finger control**
- Spectrum and waterfall adjustable by finger (split bar, 6 spectrum views, zoom, automatic contrast).
- Tuning "by ear": the tuning line follows the finger, finer when the finger slows down.
- Volume by finger on the right edge of the screen (thin bar, large gauge and percentage under the finger).
- Side menus (main menu on the left, controls on the right), tile menu.
- On-screen keyboard that works as a small **text editor**: tap the text to place the cursor, ◀ ▶ arrows, delete before
  the cursor, long press to clear all.
- Favourites (rename when adding, with the on-screen keyboard), quick favourites (SDR, FM, Web), band markers,
  world map of receivers, night mode.

**Decoders**: CW (Morse), RTTY, weather FAX and **FT8** (with a map of the stations heard).

**Other functions**
- WAV recording and JPEG screenshots on the microSD card.
- **Complete web page**: everything can also be controlled from a phone or a PC on the home network.
- **SD card file explorer** in the web page: folder tree, copy, cut, paste, rename, upload, download, recycle bin
  with restore, undo, delete protection.
- Memory (DMA) screen for diagnostics, release notes on the board.

## Screenshots

| | |
|---|---|
| ![Controls menu](images/screenshots_en/05_controls_menu.png) | ![Receiver search](images/screenshots_en/07_receiver_search.png) |
| ![Text editor keyboard](images/screenshots_en/37_text_editor_keyboard.png) | ![Exploration map](images/screenshots_en/36_exploration_map.png) |
| ![FM radio](images/screenshots_en/10_fm_radio.png) | ![Reliable AM stations](images/screenshots_en/11_reliable_am_stations.png) |
| ![FAX decoder](images/screenshots_en/17_decoder_fax.png) | ![Scan settings](images/screenshots_en/19_settings_scan.png) |
| ![Web page in English](images/screenshots_en/23_web_page_english.png) | ![SD card file explorer](images/screenshots_en/25_web_sd_file_explorer.png) |

The English screenshots come from the PC simulator. Photos of the real board (French interface) are in
[images/photos](images/photos), more screenshots in [images/screenshots_en](images/screenshots_en) and
[images/screenshots_fr_board](images/screenshots_fr_board).

## Hardware

**GUITION JC4880P443C_I_W_Y** board (ESP32-P4 + ESP32-C6, 800 x 480 touch screen, 32 MB PSRAM, 16 MB flash),
a USB-C data cable and, if you wish, a microSD card. Details: [docs/HARDWARE.md](docs/HARDWARE.md).

## Quick install

Two ways:

1. **Without compiling**: flash the ready-made files of the [firmware](firmware) folder with esptool
   (see [firmware/README.md](firmware/README.md)).
2. **With the Arduino IDE**: **esp32 core 3.3.10** (no newer), the library supplied in [library](library),
   precise IDE settings, and **Tools > PSRAM = Enabled** (required). Everything is explained step by step in [docs/INSTALLATION.md](docs/INSTALLATION.md).

At first start, with no saved network, the board opens the Wi-Fi access point **KiwiSDR-P4**
(password `kiwisdr123`): open http://192.168.4.1/ to give it your home Wi-Fi.

> [!IMPORTANT]
> - **PSRAM must be Enabled** (Tools > PSRAM). Otherwise compilation stops with a clear message
>   (in older versions: `undefined reference to psramAddToHeap`).
> - Do **not** use esp32 core 3.3.12 or newer: the board restarts in a loop.
> - Do **not** reflash the ESP32-C6 Wi-Fi coprocessor: it works as delivered.
> - The web portal has no password: keep it on your home network, never open it to the Internet.

## Known bug

- In the Exploration mode, the **volume can be shown twice** (right-edge volume plus the slider of the light listening
  screen or of the bottom bar). It is only a display issue and will be fixed in a next version.

See also [Known issues and troubleshooting](docs/TROUBLESHOOTING.md).

## Documentation

- [Step-by-step installation (Arduino IDE)](docs/INSTALLATION.md)
- [Flashing the firmware without compiling](firmware/README.md)
- [User guide](docs/USER_GUIDE.md)
- [Hardware](docs/HARDWARE.md)
- [Known issues and troubleshooting](docs/TROUBLESHOOTING.md)
- [Changelog](CHANGELOG.md)
- [Credits and component licences](CREDITS.md)
- [PC tools (simulator, translation tables, test benches)](tools/README.md)

## Repository contents

```
kiwi_console/      the Arduino sketch (open kiwi_console.ino) - full source code
library/           the library to install (ESP-Hosted guard)
firmware/          the compiled program, ready to flash
carte_sd/          optional files to copy to the microSD card
tools/             PC simulator, translation tables, test benches, PC translator (optional)
images/            photos of the board and screenshots
docs/              installation, user guide, hardware, troubleshooting
licences/          full texts of the third-party licences
```

The comments inside the source code are in English. Folder, file and variable names, and the French texts that the
board translates on the fly (see `tools/translation/`), keep their original French names.

## Licence

Code under the **MIT** licence: see [LICENSE](LICENSE). If you reuse this project, please credit this original
repository (see [NOTICE](NOTICE)). Third-party components keep their own licence: see [CREDITS.md](CREDITS.md).

KiwiSDR is a project by John Seamons. This client is not an official KiwiSDR product.
Thanks to the owners of the receivers who share them freely: please use them with respect.

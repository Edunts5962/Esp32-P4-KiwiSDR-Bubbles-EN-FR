# Changelog

## v0.18.1-P4r21b — 19/12/2026 — Exploration mode and welcome screen (beta test version)

**Navigation**
- New **Exploration** mode (bubbles) next to the Classic mode: Shortwave, VHF / UHF, Safe AM, Favourites, Receivers,
  Decoder, Surprise and Recent bubbles; colours measured on the waterfall; two-finger details card; swipe to go in
  or back; Home button; long press to add a favourite; light listening screen with mini waterfall and volume.
- Receiver map in Exploration mode: dot size = listeners, the most active receivers with free slots pulse.

**Start-up**
- **Welcome screen**: Classic or Explore, FR | EN, Remember my settings, Show at startup, Restore defaults (keeps
  Wi-Fi, favourites and receivers), Start with an 8 s countdown. Also in Settings > Welcome screen.

**Keyboard**
- The on-screen keyboard is a real text editor: cursor where you tap, ◀ ▶ arrows, delete before the cursor,
  long press clears all.

**Compilation**
- Clear error message if Tools > PSRAM is not Enabled in the Arduino IDE.

**Known bug**
- In Exploration mode the volume can be shown twice (display only).

## v0.18.1-P4r19 — 18/12/2026 — first public release of the English edition (beta test version)

Complete port of the standalone KiwiSDR client from the ESP32-S3 (v0.18.1) to the GUITION JC4880P443C_I_W board (ESP32-P4).

**Language**
- Board interface in **English or French** (FR | EN tile in the main menu); the English edition starts in English.
- Web page translated too, with its own FR | EN button; it follows the board's language.
- Comments of the source code translated into English (no change to the program logic).

**Board and display**
- Interface fully redrawn for the 800 x 480 screen, drawn at the real resolution.
- Image rotation and transfer by the 2D accelerator (PPA); only the changed areas are sent.
- Both cores used (sound and network on one, display and decoders on the other), working memory in PSRAM.
- Wi-Fi through the ESP32-C6 coprocessor (ESP-Hosted), with a DMA memory guard.

**Ergonomics**
- Side menus (main menu on the left, controls on the right), tile menu.
- Spectrum / waterfall split bar adjustable by finger, 6 spectrum views, automatic contrast.
- Tuning by ear (the line follows the finger), volume by finger on the right edge with a large gauge.
- Redesigned FM screen, quick favourites SDR / FM / Web, rename a favourite when adding it.
- Receiver search with on-screen keyboard, address typed by hand.

**Reception**
- Uncompressed sound by default, quality resampling, adjustable audio buffer.
- Direct / Smart RX (with automatic fine tuning) / IQ Expert reception, local audio DSP, automatic AM.
- Reliable AM stations (list checked for winter 2026-27), What to hear.
- Best receiver over 5 measurements (median, audio gaps counted).
- Scan: pause 5 / 15 / 30 s, Stay here, MIN / MAX limits, active zones.
- Faster and more sensitive FT8 with automatic time alignment; stricter FAX lock.

**Tools**
- JPEG screenshots (photo button, web page, gallery and ZIP archive).
- SD card file explorer in the web page (recycle bin, undo, delete protection).
- Memory (DMA) screen and diagnostic monitor.

## Before: ESP32-S3 version

The history of the S3 version is in the [Esp32-KiwiSDR-client](https://github.com/Edunts5962/Esp32-KiwiSDR-client) repository.

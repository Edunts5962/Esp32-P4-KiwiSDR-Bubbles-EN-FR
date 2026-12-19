// notes_version.h - release notes, the most recent first.
// Shown on the board (Settings > touch the version) and in the web page (/api/notes).
// For a new version: change KIWI_VERSION (reglages.h) and add an entry AT THE TOP of this array.
// Texts: only characters present in the screen fonts (no « » quotes, no bullets).
#pragma once

struct NoteVersion {
    const char *version;
    const char *date;
    const char *lignes;          // one line per point, separated by '\n'
};

static const NoteVersion NOTES_VERSION[] = {
    { "v0.18.1-P4r21b", "19/12/2026",
      "Welcome screen at start-up (waterfall background): Classic or Exploration mode, FR | EN, Start (8 s, stops if the screen is touched).\n"
      "Welcome: Remember my settings box, Show at start-up box, factory settings that keep Wi-Fi, favourites and receivers.\n"
      "New Exploration navigation mode (bubbles): Shortwave, VHF/UHF, Safe AM, Favourites, Receivers, Decoder, Surprise, Recent.\n"
      "Bubbles: one touch chooses, two quick touches listen, two fingers held show the details card, swipe to go in or back, Home button.\n"
      "Bubble colours measured on the waterfall: green good, orange weak, red nothing received, grey not measured.\n"
      "Light listening screen with mini waterfall, tuning and volume; long press adds a favourite and offers to rename it.\n"
      "On-screen keyboard is now a text editor: cursor, left and right arrows, delete before the cursor, long press clears all.\n"
      "Compilation: clear message if Tools > PSRAM is not Enabled in the Arduino IDE.\n"
      "Known bug: in Exploration mode the volume can be shown twice. Beta version: other bugs may remain." },
    { "v0.18.1-P4r19", "18/12/2026",
      "First public release (beta test version) for the GUITION JC4880P443C_I_W board (ESP32-P4).\n"
      "English or French interface (FR | EN tile in the main menu); the web page follows.\n"
      "800 x 480 touch screen, both cores, PSRAM and 2D accelerator (PPA) in use.\n"
      "KiwiSDR (shortwave), OpenWebRX (VHF/UHF), FM-DX Webserver and web radios.\n"
      "Finger-adjustable spectrum and waterfall, tuning by ear, Smart RX and IQ Expert.\n"
      "Scan with pause, Stay here, MIN/MAX limits and zones; best receiver over 5 measurements.\n"
      "CW, RTTY, FAX and FT8 decoders, world map, What to listen to, reliable AM stations.\n"
      "Receiver search with on-screen keyboard, JPEG screenshots, SD card file explorer in the web page.\n"
      "Beta version: bugs may remain." },
};
static const int NB_NOTES_VERSION = sizeof(NOTES_VERSION) / sizeof(NOTES_VERSION[0]);

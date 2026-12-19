# User guide

Version v0.18.1-P4r21b (beta). The screenshots below come from the PC simulator, in English.

## Start-up: the welcome screen

![Welcome screen](../images/screenshots_en/26_welcome_screen.png)

- **Classic** (radio, spectrum, waterfall, the usual menus) or **Explore** (bubbles, see below).
- **FR | EN**: language of the board and of the web page.
- **Remember my settings**: unticked, nothing you change is saved until the next restart (handy to lend the board).
- **Show at startup**: untick it to start directly. It can be shown again from *Settings > Welcome screen*.
- **Restore defaults**: asks for confirmation, resets language, volume, filters, scan and screens, keeps Wi-Fi,
  favourites and receivers, then restarts. The settings memory is never fully erased.
- **Start**: starts after an 8 s countdown; touching the screen stops the countdown.

## The Exploration mode (bubbles)

![Exploration bubbles](../images/screenshots_en/29_exploration_bubbles.png)

- **Listen** in the centre, surrounded by **Shortwave** (KiwiSDR), **VHF / UHF** (OpenWebRX), **Safe AM**,
  **Favourites**, **Receivers** (map), **Decoder**, **Surprise** and **Recent**.
- **Tap** a branch to open it (Shortwave › bands › stations). **Tap** a station to choose it (bottom bar, *Listen*
  button), **two quick taps** to listen at once.
- **Two fingers held** on a bubble: details card (signal, bandwidth, receiver) while the fingers stay down.
- **Swipe left** on a bubble to go in, **swipe right** to go back; **‹** goes up one level, the **Home** button goes
  back to the first bubbles. **Long press** on a station adds it to the favourites (and offers to rename it).
- **Colours**: green good reception, orange weak, red nothing received, grey not measured. They are measured on the
  receiver's waterfall; *Measure* (top right) measures all the bands.
- **Light listening screen**: frequency, mini waterfall (drag to tune), **-** step **+**, volume slider,
  *More settings ›* opens the full Radio screen. Swipe right to go back to the bubbles.
- **Volume**: right edge of the screen, or tap the volume of the bottom bar.
- Go back to the Classic mode with the *Classic* button (top right) or the bottom line of the main menu.
- FM is not in the bubbles: use the Classic mode for FM.

| | |
|---|---|
| ![Shortwave](../images/screenshots_en/30_exploration_shortwave.png) | ![Band stations](../images/screenshots_en/31_exploration_band_stations.png) |
| ![Details card](../images/screenshots_en/32_exploration_two_finger_card.png) | ![Light listening](../images/screenshots_en/33_exploration_light_listening.png) |
| ![Volume](../images/screenshots_en/34_exploration_volume.png) | ![Home button](../images/screenshots_en/35_exploration_home_button.png) |

## The on-screen keyboard (text editor)

![Text editor](../images/screenshots_en/37_text_editor_keyboard.png)

Used for the receiver search and for favourite names. **Tap the text** to place the cursor, **◀ ▶** move it,
the delete key erases the character before the cursor, a **long press** on delete clears everything, **OK** confirms.

## 1. Language: English or French

- The English edition **starts in English**.
- **Main menu (☰, top left) › FR | EN tile** (bottom right of the menu): one tap switches the board to French or
  English. The choice is saved.
- The **web page follows the board**. It also has its own **FR | EN** button at the top right.
- Names of stations and receivers, and decoded text (CW, RTTY, FT8), are shown as received.

![Main menu, English](../images/screenshots_en/03_main_menu_fr_en_tile.png)

## 2. The Radio screen

![Radio screen](../images/screenshots_en/01_radio_spectrum_waterfall.png)

From top to bottom:

- **Header**: band (HF, VHF…), **frequency** (tap it to type a frequency or pick a band), **mode** (AM, LSB, USB,
  CW, FM: tap to change), S-meter, ☰ main menu on the left, ⋮ controls menu on the right.
- **Status line**: receiver name, band, bandwidth (tap "BW" to change it), tuning step, and the active functions
  (IQ, DSP, NR, NB, AGC), Wi-Fi and volume.
- **Spectrum** (top) and **waterfall** (bottom). Drag the **split bar** between them to share the space.
- **Bottom bar**: ◀◀ and ▶▶ scan down / up to the next signal, span and zoom level, **view** button
  (Curve, Line, Bars, Avg+max, Phosphor, Magnifier), 📷 screenshot, **−** and **+** zoom.

**Finger gestures**

- **Slide on the waterfall** to tune: the orange tuning line follows your finger. Slow finger = 4 times finer
  ("tuning by ear"); fast finger = the line stays under the finger.
- **Pinch** with two fingers to zoom. In the **Magnifier** view, touch a line of the audio spectrum to tune to it.
- **Right edge of the screen**: slide up or down to set the **volume** (large gauge and percentage under the finger).

![Finger volume](../images/screenshots_en/18_finger_volume.png)

## 3. Main menu (☰)

![Main menu](../images/screenshots_en/03_main_menu_fr_en_tile.png)

Radio, FM radio, Receivers, Favourites, AM stations, Map, Decoders, Settings, More, the FR | EN tile and, at the bottom,
the **Classic | Exploration** line to change the navigation mode.
A tile menu with the same entries is also available (Menu screen).

## 4. Controls menu (⋮ on the Radio screen)

![Controls menu](../images/screenshots_en/05_controls_menu.png)

- **What to hear ›**: suggestions for the current time, season and propagation.
- **Mode**, **Bandwidth**, **Tuning step**, **Add to favourites**.
- **Reception**: **Direct** (the KiwiSDR does everything), **Smart RX** (automatic AM settings, least disturbed
  sideband, automatic fine tuning on the carrier), **IQ Expert** (Smart RX + synchronous AM demodulation by the board).
- **DSP audio**: Off, Auto, Voice, Music, DX.
- **Audio: AGC, noise**: AGC, noise reduction, notch, blanker.
- **Spectrum and waterfall ›**: view, contrast, palette, speed.

![IQ Expert](../images/screenshots_en/06_reception_iq_expert.png)

## 5. Choosing a receiver

**Receivers** lists the public receivers, sorted by distance, with tabs **Nearby**, **KiwiSDR** (by region) and
**VHF/UHF** (OpenWebRX). A green dot means free slots.

- **Search** (magnifier in the header): type a name, town, country or address on the on-screen keyboard; the list
  filters at each key, across all regions.
- **Address by hand** (e.g. `kiwi.example.org:8073`): tap the blue line or **Connect**. It is kept in your receivers (★).
- **Best receiver ›**: the board compares several free KiwiSDRs (median of 5 measurements, audio gaps counted) and
  keeps the best one for the current frequency.
- **World map ›**: all receivers on a map; tap one to listen.

| | |
|---|---|
| ![Receiver search](../images/screenshots_en/07_receiver_search.png) | ![Address by hand](../images/screenshots_en/08_receiver_address_by_hand.png) |

## 6. Favourites

- **Add to favourites** (⋮ menu): the board asks **Rename this favourite?** **Yes** opens the keyboard,
  **No** keeps the proposed name.
- **Favourites** screen: up to 20 favourites, **Scan** goes through them and stops where there is a signal.
- **Quick favourites** (SDR, FM, Web tabs) open over any screen.

| | |
|---|---|
| ![Favourites](../images/screenshots_en/12_favourites.png) | ![Rename a favourite](../images/screenshots_en/13_rename_favourite.png) |

## 7. Reliable AM stations and What to hear

- **AM stations**: shortwave AM stations that are on the air almost all the time (green dot = on the air now,
  UTC time). Tap a line to listen; **Best** looks for the receiver that hears it best.
- **What to hear**: estimate by time, season and position of the receiver; **Measure** counts the real signals band by band.

![Reliable AM stations](../images/screenshots_en/11_reliable_am_stations.png)

## 8. Scan

- ◀◀ / ▶▶ on the Radio screen: search the next signal that rises above the noise.
- **Settings**: **Scan sensitivity** (Low, Medium, High), **Scan pause** (5, 15 or 30 s), **Scan: where to search**
  (All, Zones, Limits), **Scan limits** (MIN here, MAX here, Clear), **Squelch**.
- When a station is found: **Stay here** keeps it, **Pause** shows the time left before the scan resumes.

![Scan settings](../images/screenshots_en/19_settings_scan.png)

## 9. FM radio and web radios

**FM radio** connects to FM-DX Webserver receivers (FM with RDS): server choice, **SCAN AUTO** 87.5-108 MHz,
6 presets (P1 to P6), best server. The **WEB** tab plays web radios (MP3 / AAC) from the Radio Browser directory.

![FM radio](../images/screenshots_en/10_fm_radio.png)

## 10. Decoders

**Decoders**: tabs **CW**, **RTTY**, **FAX**, **FT8**. **Save SD** writes the text or image to the microSD card.
FT8 shows the stations heard and their distance, and **Map** places them on the world map.

| | |
|---|---|
| ![CW](../images/screenshots_en/15_decoder_cw.png) | ![FAX](../images/screenshots_en/17_decoder_fax.png) |

## 11. Settings

Calibrate screen, volume, bandwidth, waterfall speed, brightness, AGC, palette, station names (No, EiBi, Community,
Own), compressed or raw audio, audio buffer, amplifier, volume limiter, follow the web page, scan options, squelch,
treble, night mode, Morse text, test monitor, SD card, and **Version** (tap it to read the **release notes**).
**DMA memory** opens the memory diagnostic screen.

| | |
|---|---|
| ![Memory (DMA)](../images/screenshots_en/21_memory_dma.png) | ![Release notes](../images/screenshots_en/22_release_notes.png) |

## 12. Screenshots

- **📷 button** on every screen: short press = one screenshot, long press = new session.
- Files: `/kiwi/captures/S0001/0001_RADIO.jpg`… on the microSD card.
- Web page, **Screenshots** tab: take a screenshot, view thumbnails, download one image or a whole session as ZIP.
- Serial monitor: `c` = screenshot, `s` = new session, `d` = diagnostic, `h` = help.

## 13. The web page

Open the address shown in **Menu > WiFi** from a phone or a PC on the same network. It is **the same radio as the
board screen**: what you change on one side appears on the other. The sound stays on the board loudspeaker.

Tabs: Radio, Receivers, Stations, What to hear, FM, Favourites, Decoders, Settings, System, Translation, Screenshots.

![Web page, English](../images/screenshots_en/23_web_page_english.png)

**SD files** (button at the top): a file explorer for the microSD card, with folder tree, new folder, upload,
cut / copy / paste, rename, download, **recycle bin** with restore, **undo**, and a **delete protection** box
(ticked at start).

![SD card file explorer](../images/screenshots_en/25_web_sd_file_explorer.png)

## 14. Safety and good manners

- The web page and the file explorer have no password: home network only, never open them to the Internet.
- Receivers are shared for free by their owners: do not keep a slot busy when you are not listening.
- Listening to aircraft and marine channels is tolerated in many countries, but recording or disclosing what you
  hear may be forbidden: check your local rules.

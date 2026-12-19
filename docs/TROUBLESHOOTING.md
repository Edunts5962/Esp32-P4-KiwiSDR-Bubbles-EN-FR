# Known issues and troubleshooting

This version is a **beta test version**: it has been tried on the board, but bugs may remain.
The serial monitor (115200 baud) tells almost everything: attach it to your reports.

## Known issues of the beta

- **Wi-Fi DMA memory**: ESP-Hosted needs internal "DMA" memory. Before each connection (receiver, list, web radio,
  download), the board checks that at least 24,576 bytes are free, including one 16,384-byte block. Otherwise the
  connection is refused and a message says so. The **Memory (DMA)** screen (Settings > DMA memory) shows it live.
- **IQ Expert** needs more data: if the DMA memory drops, if the sound cuts out or if the server sends no IQ,
  the board goes back to normal sound on its own and tries again 2 minutes later.
- **Some receivers** do not send a waterfall on all their channels ("No waterfall on channel…"): it is a receiver
  setting, the sound still works.
- **Time**: the time shown is UTC (no time zone).
- **No update over Wi-Fi** (OTA): reflash over USB.
- **Translation**: a few texts can stay in French (release notes of older versions, some messages from servers);
  names of stations and receivers are not translated.
- **Hardware**: only the GUITION JC4880P443C_I_W_Y board is supported.
- **Volume shown twice** in the Exploration mode (right-edge volume and the slider of the light listening screen
  or of the bottom bar): display issue only, to be fixed in a next version.
- **Exploration mode** is on the board only (not in the web page) and does not include FM (use the Classic mode).

## The board restarts in a loop

- Check the ESP32 core version: **3.3.10** is mandatory. **3.3.12** causes a boot loop.
- Check **Chip Variant = postv3** and **PSRAM = Enabled**.
- Read the serial monitor: after a crash, the board prints what each task was doing ("black box").

## Compilation error

- `PSRAM must be Enabled` message, or `undefined reference to psramAddToHeap`: set **Tools > PSRAM = Enabled**.
- `GPT_KiwiHostedGuard_R16.h: No such file`: the library is not installed (INSTALLATION.md, step 3).
- `requires Arduino ESP32 core 3.3.10`: wrong esp32 core version.
- Partition errors or "Sketch too big": **Partition Scheme = Custom** and **Flash Size = 16MB**.

## No Wi-Fi

- At first start, connect to the access point **KiwiSDR-P4** (password `kiwisdr123`) then
  http://192.168.4.1/ > System > Home WiFi.
- If the router disappears, the board reconnects on its own. If it never finds it at start-up, it opens the access
  point again; with a saved network, it restarts to try again after 3 minutes.
- To change network: Menu > WiFi > **Forget this WiFi (long press)**.
- Do not reflash the ESP32-C6: it is never the fix here.

## No receiver list, or no sound

- Look at the **Memory (DMA)** screen: if memory is below the thresholds, close the web radio or FM, then retry.
- The receiver may be full (all slots taken): try another one, or **Best receiver**.
- Choppy sound: increase the **Audio buffer** in Settings (600 to 800 ms).

## The touch is offset

Settings > **Calibrate screen**, then touch the centre of the 5 crosses.

## The microSD card is not read

Format it as **FAT32** on a computer, insert it again, then Settings > SD card > **Reload**.

## Settings memory full

The message "Memory full: setting not saved" appears. Delete a few favourites or receivers added by hand.
Usage is shown on the Memory screen and in the web page (System).

## Wrong language

Main menu (☰) > **FR | EN** tile. The web page follows the board; it also has its own FR | EN button.

## Reporting a bug

Open an "Issue" on GitHub with: the version (Settings, at the bottom), what you were doing, the serial monitor log
and, if possible, a screenshot (photo button, or the Screenshots tab of the web page).

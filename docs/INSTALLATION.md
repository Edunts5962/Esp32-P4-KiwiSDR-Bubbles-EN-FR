# Step-by-step installation with the Arduino IDE

> To flash without installing anything but esptool, see [firmware/README.md](../firmware/README.md) instead.

> [!CAUTION]
> Only for the **GUITION JC4880P443C_I_W_Y** board. Other ESP32-P4 boards are not supported.

## 1. Arduino IDE

Install the **Arduino IDE 2.x** from https://www.arduino.cc/en/software

## 2. The ESP32 core, exactly version 3.3.10

1. **File > Preferences > Additional boards manager URLs**, add:
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
2. **Tools > Board > Boards Manager**, search for **esp32 by Espressif Systems**.
3. Pick version **3.3.10** in the list, then **Install**.

> [!CAUTION]
> No newer version: with 3.3.12 the board restarts in a loop.
> If the IDE offers to update the esp32 package, decline.

## 3. The library to install: GPT_KiwiHostedGuard_R16

It is supplied in [library/GPT_KiwiHostedGuard_R16.zip](../library/GPT_KiwiHostedGuard_R16.zip).
It protects the Wi-Fi memory (ESP-Hosted) and sets the SDIO clock towards the ESP32-C6 coprocessor.

1. **Sketch > Include Library > Add .ZIP Library...**
2. Choose `GPT_KiwiHostedGuard_R16.zip`, **as is** (do not unzip it, do not rename it).

No other library is needed: everything else is inside the sketch.

## 4. Open the sketch

Open `kiwi_console/kiwi_console.ino`. The folder must keep the name `kiwi_console`.

**Optional:** to make the board find your router on its own, copy `WiFiSecrets.example.h` as `WiFiSecrets.h` in
the same folder and fill it in. This file is never published (it is listed in `.gitignore`).
Without it, you set the Wi-Fi from your phone at first start.

## 5. Tools menu settings

| Setting | Value |
|---|---|
| Board | **ESP32P4 Dev Module** |
| Chip Variant | **postv3** |
| PSRAM | **Enabled** (required: without it the sketch stops with a clear error) |
| Flash Size | **16MB (128Mb)** |
| Flash Mode / Freq | **QIO / 80MHz** |
| Partition Scheme | **Custom** (the sketch's `partitions.csv` is used) |
| USB Mode | **Hardware CDC and JTAG** |
| USB CDC On Boot | **Enabled** |
| USB MSC On Boot / USB DFU On Boot | **Disabled** |
| Upload Mode | Default |
| JTAG Adapter | Default |
| Upload Speed | **921600** |
| Core Debug Level | None |
| Erase All Flash Before Upload | **Disabled** (important: keeps your settings) |

Partitioning of the sketch (`partitions.csv`): one 8 MB application, 20 KB NVS, the rest as FAT.
There is only one application: no over-the-air (OTA) update, you reflash over USB.

For **arduino-cli**, the FQBN is in `kiwi_console/sketch.yaml`:

```
esp32:esp32:esp32p4:ChipVariant=postv3,JTAGAdapter=default,PSRAM=enabled,USBMode=hwcdc,CDCOnBoot=cdc,MSCOnBoot=default,DFUOnBoot=default,UploadMode=default,PartitionScheme=custom,FlashMode=qio,FlashFreq=80,FlashSize=16M,UploadSpeed=921600,DebugLevel=none,EraseFlash=none
```

## 6. Compile and upload

1. Plug the board in over USB-C and choose its port in **Tools > Port**.
2. Click **Upload**. Allow a few minutes the first time.
3. Open the **Serial Monitor at 115200 baud** to follow the start-up.

## 7. First start

1. **Screen calibration**: touch the centre of the 5 crosses (redo it later in Settings > Calibrate screen).
2. **Language**: the board starts in **English**. The **FR | EN** tile at the bottom of the main menu (☰) switches
   to French and back; the web page follows.
3. **Wi-Fi**: with no saved network, the board opens the access point **KiwiSDR-P4** (password `kiwisdr123`).
   Connect your phone to it, open http://192.168.4.1/ then **System > Home WiFi**.
   The board restarts and joins your router.
4. **Position**: the board finds your town through the Internet to sort receivers by distance. You can correct it in
   the web page (town, latitude / longitude or locator).
5. The radio does not start on its own: choose a receiver in **Receivers** (or in the web page).
6. The web page address is shown in **Menu > WiFi**: open it from a phone or a PC on the same network to control
   everything remotely.

## 8. microSD card (optional)

Formatted as **FAT32**. Copy the `carte_sd/kiwi` folder of the repository to the root of the card to get the
worldwide aerodrome list. WAV recordings and screenshots (`/kiwi/captures/`) are written there, and the web page
**SD files** explorer works on it.

## Important notes

- esp32 core **3.3.10** only, chip **postv3**, library **GPT_KiwiHostedGuard_R16** installed as is.
- Do not reflash the ESP32-C6, do not erase the whole flash (you would lose settings and favourites).
- The web portal (port 80) and the screenshot gallery / file explorer (port 8080) have no password:
  home network only.
- If something goes wrong, see [TROUBLESHOOTING.md](TROUBLESHOOTING.md).

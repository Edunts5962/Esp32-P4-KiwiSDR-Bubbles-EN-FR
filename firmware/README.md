# Flashing the firmware without compiling

This folder holds the compiled program (version v0.18.1-P4r21b, beta, English interface by default):

| File | Address |
|---|---|
| `kiwi_console.ino.bootloader.bin` | `0x2000` |
| `kiwi_console.ino.partitions.bin` | `0x8000` |
| `boot_app0.bin` | `0xe000` |
| `kiwi_console.ino.bin` | `0x10000` |

## With esptool (Windows, macOS, Linux)

1. Install Python 3, then esptool: `pip install esptool` (version 5 or newer).
2. Plug the board in over USB-C and find its port (Windows: `COM5`… in the Device Manager;
   Linux: `/dev/ttyACM0`; macOS: `/dev/cu.usbmodem…`).
3. In this folder, run (replace `COM5` with your port):

```
esptool --chip esp32p4 --port COM5 -b 921600 write-flash 0x2000 kiwi_console.ino.bootloader.bin 0x8000 kiwi_console.ino.partitions.bin 0xe000 boot_app0.bin 0x10000 kiwi_console.ino.bin
```

With an older esptool (4.x), type `esptool.py` and `write_flash` instead of `esptool` and `write-flash`.

If the board does not enter download mode, hold the **BOOT** button (if your board has one), press **RESET** briefly,
release **BOOT**, then run the command again. Press **RESET** at the end.

## Good to know

- Only these 4 areas are written: your settings (NVS) and your microSD card are kept.
- No 16 MB "merged" image is supplied, on purpose: it would rewrite the whole flash, settings included.
- Do **not** use full flash erase (`erase-flash`): you would lose your settings and favourites.
- If the board was already used with the French version, it keeps the language you chose; switch with the
  **FR | EN** tile of the main menu.
- This firmware contains no Wi-Fi credentials: at first start, the board opens the access point
  **KiwiSDR-P4** (password `kiwisdr123`), then http://192.168.4.1/ > System > Home WiFi.

## SHA-256 checksums

```
f94c5d786a7a8fab06ac5d10e33bf37711a6697636dc037559ea19cc410a17f0  boot_app0.bin
953477a511261f9a8840cb20402d5ffbc7eb01b53532b9532024546b16f47174  kiwi_console.ino.bin
22c3bbdf150046433ab366629078d448aabda65c2ed63a46fea111d5c5dcbbf8  kiwi_console.ino.bootloader.bin
0be75c18e374306a6ae51c0403901d81b159a6cce2cd6ba47aa9caed820d239e  kiwi_console.ino.partitions.bin
```

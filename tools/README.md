# Tools (optional)

None of these tools is needed to build or use the board. They run on a PC.

| Folder | What it is |
|---|---|
| `simulator/` | PC simulator of the whole 800 x 480 interface (Linux, g++). The English screenshots of this repo come from it. |
| `translation/` | French → English translation tables of the board and of the web page, and the scripts that generate `trad_table.h` and `page_trad.h`. |
| `pc_translator/` | KiwiTranslator: Windows PC program that listens to the board and shows a **French** translation of the speech received (Whisper). Its interface is in French. |
| `cw_bench/`, `ft8_bench/`, `reception_bench/`, `webradio_bench/` | PC test benches for the CW decoder, the FT8 decoder, audio buffering / noise reduction and the web radio decoders. |
| `aero/` | Builds the aerodrome list (`kiwi_console/aero_liste.h`, `carte_sd/kiwi/aero.txt`) from OurAirports. |
| `world_map/` | Builds the land / sea world map (`kiwi_console/carte_monde.h`). |

Source comments are in English. Messages printed by the tools, and file and variable names, are still in French.

## Simulator

```
cd tools/simulator
./construire.sh          # build (needs g++, about one minute)
./voir.sh                # runs every scenario, PNG images in /tmp/simimg
```

## Translation tables

Edit `translation/carte_fr_en.tsv` (board texts) or `translation/web_fr_en.tsv` (web page), one line per text:
`French text<TAB>English text`. A number is written `#`. Then:

```
python3 tools/translation/generer.py    # -> kiwi_console/trad_table.h
python3 tools/translation/gen_web.py    # -> kiwi_console/page_trad.h
```

and compile again. In the simulator, untranslated pieces are listed as `[TR]` lines in `/tmp/sim.log`.

## Test benches (examples)

```
F=../../kiwi_console
# CW decoder
cd tools/cw_bench && g++ -O2 -std=c++17 -I$F banc.cpp $F/decodeurs.cpp stubs.cpp dbg.cpp -o banc && ./banc
# FT8 decoder (12 kHz, 16-bit, 15 s WAV files, e.g. from github.com/kgoba/ft8_lib test/wav)
cd tools/ft8_bench && for c in $F/src/ft8/*.c; do gcc -O2 -c $c -o $(basename $c .c).o; done
g++ -O2 -std=c++17 -I$F banc_ft8.cpp $F/ft8.cpp stubs.cpp *.o -o banc_ft8 && ./banc_ft8 file.wav
# Web radio decoders (MP3 / AAC)
cd tools/webradio_bench && for c in $F/src/helix_aac/*.c; do gcc -O2 -c $c -o h_$(basename $c .c).o; done
g++ -O2 -std=c++17 -I$F banc_webradio.cpp $F/webradio.cpp h_*.o -o banc_webradio && ./banc_webradio t.mp3 audio/mpeg
```

## KiwiTranslator (PC, Windows)

1. Install Python 3.10 to 3.12, 64-bit, ticking "Add python.exe to PATH".
2. Double-click `installer.bat` (installs faster-whisper, numpy, requests, deep-translator; optional NVIDIA
   acceleration and offline Argos translation).
3. Start it from the board's web page, **Translation** tab › **Start the translator**, or by hand:
   `python kiwi_traducteur.py --carte <board address>`.

It reads the sound from the board (no second slot used on the receiver). Translation is approximate on weak or
fading signals. `desinstaller.bat` removes it.

# Sources

| Source | |
| --- | --- |
| Apple's *IIgs Hardware Reference* and *Firmware Reference* | The registers, memory, time and disks |
| Apple's ROMs, read with a disassembler | What they want of each chip, and what their tests look at |
| The Ensoniq 5503's data sheet | Its registers and sums |
| *Understanding the Apple IIe*, by Jim Sather | The beam's counters, and the old modes |
| The single step tests of the 65C816, by Tom Harte and others | What each instruction does, and its cycles. They aren't here : `make` fetches them |
| Programs | Whether it is right |

KEGS and GSplus are GPL. None of their code is here.

## Code from the owner's other projects

| | |
| --- | --- |
| The SNES emulator | The framework, the 65C816's core, playing the sound |
| The Apple II emulator | `disk2`, `a2video`, and its menu's disks |
| `neo6502` | The debugger's screen |

`es5503`, `iwm`, `adb`, `rtc`, `scc8530` and `iigs` are new.

## Code by others

| | |
| --- | --- |
| `display/src/lt8912b.c`, `esp_lcd_lt8912b.h` | Espressif's HDMI bridge driver, Apache 2.0 |
| `common/src/font.c` | From the Neo6502 firmware, MIT |
| `storage/src/usbkey.c` | By Veselin Sladkov and the owner. It has no licence notice |
| TinyUSB, ESP-IDF, esp_codec_dev | Downloaded when building |

**The licence is MIT** (`LICENSE`), with the parts by others in `NOTICE`.

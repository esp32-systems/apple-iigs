# The ROMs, and disks

It needs Apple's ROMs, which are still Apple's. None are here. MAME's `apple2gs.zip` has them, with these names.

They go in `/systems/roms/apple-iigs` on the board's SD card. On a PC, that is below the directory it is started from, or beside the program. `control.py roms` copies them to the board from `build/roms/apple-iigs`.

| | Size | For | SHA-256 |
| --- | --- | --- | --- |
| `341-0728` | 128K | ROM 03 | `b327c945a15a11b4a54ca1fb30f5974dc10f6322e280579e1cce51f775cfa588` |
| `341-0748` | 128K | ROM 03 | `3dc560f51f2a0b3c61472163e212d36c8321f43203b343abafe289072dc4472b` |
| `342-0077-b` | 128K | ROM 01 | `34cd454c6201bfd26839d6ace2ff6b1231e09d6279e49b4890311756dc3825fb` |
| `344s0047.bin` | 16K | Both : the characters | `3b5fd244527da93ef66e17f61dbe9465ce5174651b82d8e7b2ab19f75815e390` |
| `341s0632-2.bin` | 4K | ROM 03 : the keyboard's chip | `d7d2b0bbf3724b50afceba9434cab24e5f6cd3f9896db3af16a3a4d097a49f35` |
| `341s0345.bin` | 3K | ROM 01 : the same | `3afbe899e4b4de8013bac5af45cf5ee7ed7e3513f3d303fe4ad798e318964b7c` |

In that zip, `342-0077-b` is in the directory `apple2gsr1`, and `341s0345.bin` in `apple2gsr0`. Copy them out of those.

**One model is enough**, with the characters. The keyboard chip's program isn't run : its own test only adds it up, so without it that test fails, and all else works.

## Which one ?

ROM 03 is the later one, of 1989, and runs nearly everything. A few games of 1987 and 1988 only run on ROM 01 : Skate or Die and Street Sports Soccer are two.

## Disks

| | |
| --- | --- |
| 3.5 inch, 800K | `.2mg` `.po` `.dsk` `.do` `.dc` `.img` `.image` |
| 5.25 inch, 140K | `.dsk` `.do` `.po` `.nib` `.2mg` `.woz` |
| Hard disks, to 32M | `.hdv` `.po` `.2mg` `.img` `.image` |

A `.zip` has to be unpacked first. Apple's own System 6.0.1 is free to download from several places, but it is still Apple's.

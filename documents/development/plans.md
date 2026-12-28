# The plan

Apple's IIgs of 1986, for the Olimex ESP32-P4-PC, Linux and Windows, by `/aux/systems/common/reference.md`.

**Started 26th December 2026.** A box is ticked the moment that part is done.

- [x] The framework, from the SNES and Apple II emulators.
- [x] The 65C816, with its single step tests.
- [x] Memory : 256K to 8M, shadowing, the IIe's switches, and quick and slow cycles.
- [x] ROM 01 and ROM 03 start.
- [x] Hard disks, and 3.5 inch disks : GS/OS starts from both.
- [x] They pass their own tests.
- [x] The picture : the IIe's modes, super hi-res and the border, checked.
- [x] The sound, checked against the chip's sums.
- [x] 5.25 inch disks. Writing to all of them.
- [x] The keyboard, mouse and joystick. The Control Panel. The clock and battery.
- [x] The serial port.
- [x] The menu, settings, debugger and `control.py`.
- [x] Its own tests. The owner's disks, on the PC.
- [x] It compiles for the board.
- [x] The documents, and the reference's checklist.
- [ ] On the board. (When the owner says that it can be used.)
- [ ] Its repository, and version 1.0. (The owner's.)

## What each of the board's cores does

| Core 0 | Core 1 |
| --- | --- |
| The 65C816, its memory, the timers and interrupts | Drawing : a row at a time from a queue of lines, each with its colours |
| The Ensoniq's oscillators, up to the time they are needed | The sound's own task, which takes samples from a ring |
| Copying each line of the picture as it goes by | USB, the SD card and the network |

Banks 00 and 01, the memory maps, the processor's jump tables and the row that is being built are in internal memory. The rest is in the PSRAM.

## Put off till later

- Double sided 3.5 inch `.woz` files, and writing to a `.woz`.
- 1.4M "SuperDrive" disks. They needed a card.
- The microcontroller's own program for the keyboard isn't run. What it does is done by `adb.c`.
- 50 frames a second, which `C02B` can ask for. The switch is only remembered.
- Colours that change in the middle of a super hi-res line.
- The Ensoniq's interrupt from a 0 in its memory is up to a millisecond late.
- AppleTalk. The serial chip does what the ROM and terminal programs want, and no more.

## What to look at first on the board

1. Does it start, with ROM 03 and no disk, and is the picture right and steady ?
2. `control.py cores`, with "Check startup device!", then in GS/OS's Finder, then in a demo such as Modulae. Core 0 has to stay under 100% at 2.8MHz. If it doesn't, the first things to try are what is in internal memory, and how far `_Line()` runs at a time.
3. Did it get its internal memory ? `MCHInitialise()` says so if not.
4. The sound, with the same demo : no gaps.
5. A USB mouse, keyboard and gamepad. Disks from the SD card, saved to and read back. The serial port. The menu's picture as the selection moves.

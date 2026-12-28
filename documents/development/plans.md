# The plan

Apple's IIgs of 1986, for the Olimex ESP32-P4-PC, Linux and Windows, by `/aux/systems/common/reference.md`.

**Started 26th December 2026.** A box is ticked the moment that part is done.

- [x] The framework, from the SNES and Apple II emulators.
- [x] The 65C816, with its single step tests.
- [x] Memory : 256K to 8M, shadowing, the IIe's switches, and quick and slow cycles.
- [x] ROM 01 and ROM 03 start.
- [x] Hard disks, and 3.5 inch disks : GS/OS starts from both.
- [ ] They pass their own tests.
- [ ] The picture : the IIe's modes, super hi-res and the border, checked.
- [ ] The sound, checked against the chip's sums.
- [ ] 5.25 inch disks. Writing to all of them.
- [ ] The keyboard, mouse and joystick. The Control Panel. The clock and battery.
- [ ] The serial port.
- [ ] The menu, settings, debugger and `control.py`.
- [ ] Its own tests. The owner's disks, on the PC.
- [ ] It compiles for the board.
- [ ] The documents, and the reference's checklist.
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
- AppleTalk. The serial chip does what the ROM and terminal programs want, and no more.

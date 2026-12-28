# What it was checked with

**On a PC, on 27th and 28th December 2026, but for the board's own part.**

## On the board, on 28th December 2026

ROM 03, with no disk, and with these. All at full speed, 60 frames a second.

| | Of core 0 |
| --- | --- |
| "Check startup device!" | 24% |
| Modulae, a demo | 35% |
| Arkanoid, playing its introduction, with sound | 69% |
| GS/OS 6.0.1's Finder, from a hard disk, with the mouse | 34% |

The menu was used there as well. The owner tried it, and passed it for release.

"Looked at" is pictures that were saved, by a script. Nobody has played anything, or listened to it.

## The machine

| | |
| --- | --- |
| Apple's own test (Command-Option-Control-Reset) | "System Good", on ROM 01 and ROM 03 |
| `PRINT 6*7` | 42, on both |
| The Control Panel | Opened, and looked at, on both : on ROM 03 the printer port's page too |
| 65C816 | 157000 single step tests, all right, with the right cycles |
| The Ensoniq | 138 checks against its data sheet's sums : rate, pitch, tables, modes and interrupts |
| `source/tests/iigs/run.py roms` | All right |

## The system

- System 3.2, 4, 5.0.4 and 6.0.1 start from 3.5 inch disks on ROM 03, and 5.0.4 and 6.0.1 on ROM 01. System 1.0 starts on ROM 01, and not on ROM 03.
- 6.0.1 starts from a hard disk on both.
- In the Finder : the mouse, opening a disk, a new folder on a 3.5 inch and on a hard disk (looked for in the file afterwards), and initialising an empty 3.5 inch disk.
- DOS 3.3 : saving, loading, a catalogue, and `INIT`, on 5.25 inch disks.
- 256K, 1.25M, 2M, 4M and 8M.

## 3.5 inch games

173 games, one version of each, from the owner's disks. Each was run for 75 to 250 seconds, with keys and the joystick's button pressed, and the pictures were looked at.

- **137 have a system on them, and all of those start** : they get to a title, a menu, a game, a question from the manual, or a request for their second disk.
- Three of them need ROM 01, and go wrong on ROM 03 : Skate or Die, Street Sports Soccer and Magic Johnson's Basketball.
- Paperboy's title pages sometimes have the wrong colours : 5 times in 60, by when it is started. It leaves interrupts on with its stack nearly at the bottom, and Apple's own interrupt code then writes over its last row's number. A real one runs the same code, so it should do it too.
- Club Backgammon's disk starts the wrong file. It works if `/GAMMON1.0/GAMMON.SYS16` is typed.
- The other 36 can't start by themselves ("UNABLE TO LOAD PRODOS"), as they are for a hard disk or need GS/OS. Only Wolfenstein 3D was tried from there, and it runs.

## Demos

24 disks. 7 are only music or data. The other 17 all run. The ECC Demo counts cycles to draw in the border.

## 5.25 inch disks

45, mostly at random, in all of `.do`, `.dsk`, `.po` and `.nib`. 5 have no system. **38 of the other 40 start.**

- Adventure to Atlantis stops, as it should here : it runs a byte that a 6502 ignores, and a 65C816 doesn't.
- Olympic Decathlon's `.nib` shows nothing. It doesn't start in the Apple II emulator either.

## Sound

Measured, in Nucleus, Modulae, Zany Golf and Wolfenstein 3D : it is there, and never too loud.

## Not tried

- On the board : ROM 01, 5.25 inch disks, and saving.
- AppleWorks GS and other large programs, printing, and a terminal program.
- A real `.woz`. `disk2`'s test makes one.

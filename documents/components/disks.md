# Disks

## `iwm`

The disk chip with 3.5 inch drives. `gcr.c` makes a track from its sectors, and gets them back from it. `iwm.c` is the chip, and the drive, which is asked 16 questions and told what to do by the four phases and `SEL`. When "fast", a byte is there as soon as it is asked for. A track is as long as a real one, as formatting writes a little more than one, and counts on what is written over. `make` in `test` checks all of it.

## `disk2`

The same chip as an old 5.25 inch controller. It is the Apple II emulator's. `make` in `test` checks it.

## `iigs_disk.c`

What kind a file is, which drive takes it, and saving it. A disk is all in memory, and what has changed goes to its file a second after it was last used. The order of a 5.25 inch file's sectors is worked out from what is on it, if it can be, and not from its name.

## `iigs_hard.c`

Up to four hard disks, in slot 7. It is no real card. Its ROM, which is in the file, has the two ways in that Apple's SmartPort cards had, and writes to a register that does all of the work. Blocks are read from the file as they are wanted.

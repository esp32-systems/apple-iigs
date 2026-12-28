# What it doesn't do

## What it hasn't got

- AppleTalk. The two serial ports are there : the modem's is the board's serial port (UEXT), and what goes to the printer's is lost.
- Cards, besides its hard disks. That includes a Mockingboard, and those that make it quicker (but it has "Turbo").
- 1.4M disks, which needed a card.
- `.woz` files of 3.5 inch disks. A 5.25 inch one can be read, and not written to.
- A 5.25 inch disk with an odd protection needs a `.woz`. A `.nib` of one often doesn't work here or anywhere else.
- 50 frames a second. The switch for it is remembered, and does nothing : The Revenge of the Bobs asks for it, and runs without.
- The keyboard chip's own program isn't run. What it does is done here instead, so a program that puts its own code in that chip won't work.

## What differs

- **The picture is taken from memory a line at a time** in super hi-res. A program that changes the colours half way across a line has them for all of it, or the next. The border can change at each line. The Apple II's modes, though, are as they were at each moment across the line.
- **The old modes' colours are clean**, as on Apple's RGB monitor.
- A quick cycle is always 11/28.6 of a microsecond. A real one is 10, and is held up now and then to refresh the memory. It is the same on average.
- An interrupt from the Ensoniq that comes from a 0 in its memory, rather than at the end of a table, can be a millisecond late.
- The clock starts as the PC's or the board's. A program can set it, but that is forgotten when it is closed.
- A hard disk is in slot 7, which it takes from AppleTalk on a ROM 01.

## On the board

It runs at full speed : between 24% and 69% of one of the two processors was used by what was tried.

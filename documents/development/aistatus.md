# Where it has got to

For whoever picks this up. Read it first, then `plans.md`, whose boxes are ticked as each part is done.

**28th December 2026** : all of it works on the PC (`../validation.md` says what was tried), and it compiles for the board, **where it has never been run**. That is next, when the owner says so : the end of `plans.md` has what to look at. There is no repository on GitHub, nor a release.

## The rules

- `/aux/systems/common/reference.md` is how everything is done here.
- **The board isn't yours.** The owner has to say, each time.
- **No ROMs or disks are in the repository, nor pictures of them.**
- KEGS and GSplus are GPL. They may be read to compare what they do. Their source isn't copied.

## Things that would catch you out

- The processor's registers are kept in local variables while it runs. A function that memory calls can't use `c816.s` or the rest of them : they are what they were some time ago.
- `$D000` in the first bank of the language card is at `$C000` of the memory, so it doesn't run on into `$E000`. `_CodeBase()` in `iigs_memory.c` takes care of code that goes over the join, either way. GS/OS has some.
- The last group of a 3.5 inch sector has two bytes, and what is over from the second isn't added to the third sum.
- With phases 1 and 3 on, the ROM is calling a SmartPort drive. Status has to say 1, or it waits for ever.
- The keyboard chip's memory isn't cleared by Control-Reset. The ROM leaves `A5` there, and without it ROM 01 thinks that it was just turned on.
- `C02E` and `C02F` say where the beam was at the start of the access, not its end. The ECC Demo needs it.
- A line is 65 slow cycles and 4 more of the fast clock. `MCHStretch()` adds those.
- Drawing must not change when anything happens in the machine, as whether a frame is drawn depends on the PC's speed. So a super hi-res line stops at the same place if it isn't drawn.
- A 3.5 inch track has to be as long as a real one. Formatting writes more than one, and what it writes last has to go over what it wrote first.
- `KEYType()` (`-type` and `-do`) turns a new line into Return. To press the down arrow (`0A`) in a test, use `control.py key down`.
- A program that goes wrong only sometimes may be its own fault : Paperboy is, in `../validation.md`.

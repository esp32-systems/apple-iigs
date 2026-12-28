# Where it has got to

For whoever picks this up. Read it first, then `plans.md`, whose boxes are ticked as each part is done.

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

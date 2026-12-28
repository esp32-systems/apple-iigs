# The machine

| | |
| --- | --- |
| `iigs_memory.c` | Which memory is where, how long each access takes, and the 65C816, which is included in it |
| `iigs_io.c` | The registers from `C000`, interrupts, and the paddles |
| `iigs_machine.c` | A frame, the two models, starting, the battery's file, and the serial port |
| `iigs_run.c` | Frames at the right speed, in step with the display if it can be |
| `iigs_video.c` | Rows of the picture, from a queue, on the board's other core |
| `iigs_sound.c` | The Ensoniq and speaker, to the display's 48000Hz |
| `iigs_keyboard.c` | The PC's keys, the mouse and joysticks |
| `iigs_disk.c` `iigs_hard.c` | [disks.md](disks.md) |

## Time

It is all counted in the 28.636MHz clock : `MCHNow()`. A slow cycle is 28 and a quick one 11, and a line is 65 slow cycles and 4 more. The processor counts cycles down in `c816.left`, and `base` is what the time will be when none are left. So the time is known at each access, and nothing is added up as it runs. An access to slow memory waits for the next slow cycle to begin : `_Slow()`.

A line is run to its end, or to the time that something is wanted sooner, which is `MCHStopBy()`. The Ensoniq is brought up to date then, and when it is used.

## Memory

`places` has an entry for each 256 bytes of the four special banks (`00`, `01`, `E0` and `E1`) : where to read, where to write, and where else a write goes (shadowing). One with none of those is a register, or nothing. All of the others are plain memory, and the processor gets at them by itself, in pages of 4K. `MEMMapAll()` makes the entries again when a switch moves.

Code that runs over from the language card's first bank to `E000` is in two places in memory. `_CodeBase()` copies the join.

## The picture

`_Line()` in `iigs_machine.c` takes a copy of each line's bytes, colours and border as it goes by. An Apple II line is taken in parts, as its switches can move in the middle of it. `iigs_video.c` works out a sum of each, and one that is the same as in the last frame isn't drawn. The rest are drawn in internal memory (`DSPRowBuffer()`), and sent (`DSPRowOutput()`).

## The board

- Core 0 has the processor, the sound chip and the lines' copies, and core 1 draws.
- Banks `00` and `01`, `places` and the processor's tables are in internal memory, if `MEMTakeMemory()` gets it before the display does. The rest is in the slower PSRAM.
- It runs at full speed, with 24% to 69% of core 0 used. A 50K block of its quick memory doesn't fit in internal RAM, and goes in the PSRAM : it says so when it starts.

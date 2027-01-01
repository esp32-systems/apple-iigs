# Using it

It is an Apple IIgs : a 65C816 at 2.8MHz, 320 or 640 dots of 200 lines, an Ensoniq sound chip with 32 voices, and an Apple IIe inside it.

## On a PC

```
make -C source/iigs emulator
build/iigs -load disk.2mg
```

It needs a C compiler, CMake, SDL3 and Apple's ROMs : [roms.md](roms.md). `build/iigs --help` lists the options.

| | |
| --- | --- |
| `<file>` | Start this file, from anywhere on the PC. It can be before or after the options |
| `-start <path>` | A disk on the storage, in the first drive that takes one of its size |
| `-load <file>` | One from anywhere on the PC. What is written to it isn't kept |
| `-1` `-2` `-s1` `-s2` `-h1` to `-h4` `<path>` | A 3.5 inch, 5.25 inch or hard disk on the storage, in that drive |
| `-model <m>` | `rom01` or `rom03` |
| `-memory <k>` | 256 to 8192. A ROM 03 has at least 1024 |
| `-shape <n>` | 0 as wide as a monitor's, 1 as wide as the display |
| `-stereo` | The sound as with a stereo card |
| `-turbo` | The processor as fast as there is time for |
| `-realdisk` | Disks as slow as they were |
| `-speed <n>` | Times real speed, 1 to 16. 0 is flat out |
| `-type <text>` `-do <text>` | Type, move the mouse and so on by itself, for tests. `--help` has an example |
| `-frames <n>` `-screenshot <file>` `-shots <n> <file>` `-dump <file>` `-samples <file>` `-state` | Run for so long, then save the picture (or one each n frames), its memory or the sound, or say where it is |
| `-storage <dir>` `-headless` `-control [port]` `-uart` `-debug` | Where the "SD card" is, no window, `control.py`, the modem's port on TCP, and start in the debugger |

## Starting something

Ctrl-F11 opens the menu. Choose a drive, then a disk. Then choose "Restart". A letter goes to the next name that starts with it.

It looks for something to start in the hard disks, then the first 5.25 inch drive, then the first 3.5 inch one. So take a hard disk out to start any other. If there is nothing, it says "Check startup device!". Put a disk in and choose "Restart", or press F12 (Control-Reset) for BASIC.

When a program asks for another disk, change it in the menu. The IIgs doesn't restart.

Disks that say "UNABLE TO LOAD PRODOS" have no system on them. Start GS/OS, and open them from there.

## The keyboard, mouse and joystick

| On the PC | On the IIgs |
| --- | --- |
| Left Alt | Command (the Open Apple key) |
| Right Alt | Option |
| F12 | Control-Reset. With Left Alt too, it restarts. With both Alts, it tests itself |
| F11 | Control-Command-Escape : the Control Panel |
| Backspace | Delete |

The mouse is its mouse.

A USB gamepad is a joystick, and a second one is the other. In the menu, "Arrow keys" can make them the joystick. Left Alt and Right Alt are its buttons.

## The emulator's own keys

| | |
| --- | --- |
| Ctrl-F11 | The menu |
| Scroll Lock | The debugger |
| Ctrl-Escape | Turn it off and on |
| Ctrl-F12 | Turbo |

## The menu

Arrow keys move and change, and Return chooses. What you choose is kept in `iigs.cfg`, which is in `/software/apple-iigs` on the board.

- **Model** and **Memory** : they change when it restarts.
- **Control Panel** : Apple's own, for the time, colours, slots and so on. It is the first thing in the list that comes up : the arrow keys move to it.
- **The drives** : "(none)" takes a disk out. "(make an empty one here)" makes a file, `new.po`, `new.dsk` or `new.hdv`. GS/OS then asks to initialise it. An empty 5.25 inch one is ready for DOS 3.3, but it can't be started from.
- **Disk speed** : "Fast", or "Real" for a program that measures it.
- **CPU** : "Turbo" gives the processor all the time that there is. Old Apple II programs go too fast with it.
- **Sound** : "Mono" is what it had. "Stereo" is as with a card, but many games then only play on one side.
- **Monitor** : colour, white, green or amber. **Shape** : as a monitor's, or as wide as the display.
- **Speed** and **Volume**.

## Saving

What a program writes to a disk goes in its file about a second later. A disk that is protected, as the file or the `.2mg` says, isn't written to. Nor is a `.woz`.

The Control Panel's settings are the battery's, `battery01.ram` and `battery03.ram`. Delete one to have them as they were.

## Serial

The modem's port is the board's serial port, on UEXT, at the speed that the IIgs sets. On a PC, `-uart` puts it on TCP port 6511.

## The debugger

Scroll Lock stops it, and shows the instructions, registers and memory. Its keys are the same in all of these emulators.

| | |
| --- | --- |
| Scroll Lock | Stop, and go on |
| F5 or Escape | Go on |
| F7, F8 | One instruction, or over a `jsr` or `jsl` |
| F9 | A breakpoint at the address at the top, or none |
| F1 | Control-Reset |
| F2 | Back to the PC |
| 0 to 9, A to F | Type the address of the instructions. With Shift, of the memory |
| Up, Down | The memory shown, a screenful back or on |
| F3 | Memory that the processor can't see as it is. Again : the next kind, and then as it sees it |
| F4, F6 | With F3, the page before, and after |
| Tab | Hold it to see the picture |

F3's kinds are the slow 128K and the Ensoniq's 64K.

| | |
| --- | --- |
| `LIN` | The line, in hex. The picture is 0 to C7 |
| `SHD` `SPD` `STA` | Shadowing (`C035`), speed (`C036`), and the switches (`C068`) |
| `IRQ` | What is asking for an interrupt |
| `VID` `VGC` | Super hi-res (`C029`), and the line's and second's interrupts (`C023`) |
| `DSK` `TRK` | The disk register (`C031`), and the 3.5 inch drive's track |
| `DOC` | How many of the Ensoniq's voices are on |
| `CY` | Cycles since it started |

## Controlling it from the PC

`source/scripts/control.py` controls the emulator from a PC while it runs : the board, over its USB-C cable, or with `-r` the PC version, if that was started with `-control`. In the Windows and Linux downloads it is beside the emulator, as `control.py`, and needs Python 3. It copies files, starts disks, types, moves the mouse, takes pictures, reads and changes memory, and measures the speed. [control.md](control.md) has all its commands, as `-h` does.

## The launcher

On a board with the launcher, which keeps several systems in its flash, **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift. The machine is stopped at once, as when the board is reset. Without the launcher it does nothing.

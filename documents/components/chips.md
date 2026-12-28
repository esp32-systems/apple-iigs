# The chips

## `cpu65816`

`c816_execute.h` is the core, and is included by the machine that uses it, with macros for memory. The start of the file lists them. It makes a function for each size of A and of X, so it never asks. The registers are in variables of its own while it runs, so what memory calls can't see them.

`make` in its `test` directory runs the single step tests.

## `es5503`

The Ensoniq : 32 voices from 64K of memory. It makes a voice's samples all at once, up to 32 of them. `ESNext()` says how many until one may want an interrupt. When a voice changes another (sync), it goes a sample at a time. `make` in `test` checks it against the data sheet's sums.

## `rtc`

The clock, and the battery's 256 bytes, a byte at a time.

## `adb`

What the keyboard's chip answers, not the chip. The machine gives it characters and mouse movements. Its memory isn't cleared by Control-Reset : that is how the ROM knows that it wasn't just turned on.

## `scc8530`

Two serial ports : enough for the ROM, and for programs that use it themselves. `SCCGetFormat()` works out the speed.

## `a2video`

The Apple IIe's text, lo-res and hi-res, from the Apple II emulator, in the IIgs's colours.

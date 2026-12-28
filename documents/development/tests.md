# The tests

`python3 source/tests/iigs/run.py` needs `build/iigs`, and nothing else. GitHub runs it too. Its programs are in it, and `assembler.py` makes ROMs of them. It checks :

- Memory : shadowing, the IIe's switches, the language card, and how much there is.
- Time : quick and slow cycles, and shadowed writes.
- Interrupts : the blanking, a line, a quarter of a second, a second, and the Ensoniq's.
- The picture : text, lo-res, hi-res, super hi-res in both widths, fill, shadowing, and the border.
- The sound : the Ensoniq's pitch and volume, stereo, its memory, and the speaker's pitch.
- The clock, battery, keyboard, mouse and joystick.
- Disks : a sector of each size, and a hard disk read and written.
- Serial, and `control.py`. The serial test uses TCP port 6511.

`run.py roms` then uses Apple's ROMs too, if they are in `build/roms/apple-iigs` : each one's own test, and `PRINT 6*7`. `run.py picture` does only that part.

## The chips

`make` in the `test` directory of `cpu65816`, `es5503`, `iwm` and `disk2`. The first fetches its tests the first time.

## Programs

```
build/iigs -headless -speed 0 -frames 6000 -load disk.2mg -do "4000:t/| 5000:b/1 5010:b/0" -screenshot 1.ppm -state
```

100 seconds of it takes about a second. The same command does the same thing each time, but for the clock. `-state` says where the processor is, which is the first thing to look at if one is stuck.

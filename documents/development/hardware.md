# The hardware

From Apple's *IIgs Hardware Reference* and *Firmware Reference*, as the ROMs use it.

| | |
| --- | --- |
| The clock | 28.636MHz. Time here is counted in it |
| A slow cycle | 28 of it : 1.02MHz. The 65th of each line has 4 more |
| A quick cycle | 11 of it, which is 10 and a share of refreshing the memory : 2.6MHz |
| A line | 65 slow cycles, 25 before the picture |
| A frame | 262 lines : 59.92 a second |

| Bank | |
| --- | --- |
| `00` `01` | Quick. What is written to the picture's parts goes to `E0` and `E1` as well |
| `02` to `7F` | More of it |
| `E0` `E1` | The 128K of the IIe inside it. Slow. The picture is made from this |
| `FC` to `FF` | ROM. A ROM 01 has only the last two |

`C000` to `CFFF` in the first two and `E0`, `E1` are registers and the slots' ROM, unless `C035` says not.

| | |
| --- | --- |
| `C022` `C034` | Colours of the text and border |
| `C023` `C032` | Interrupts each second, and at the end of a line |
| `C024` to `C027` | Mouse and keyboard |
| `C029` | Super hi-res |
| `C02D` | Which slots have a card |
| `C02E` `C02F` | Where the beam is |
| `C031` | 3.5 inch drives, and their head |
| `C033` `C034` | The clock, and the battery's 256 bytes |
| `C035` | Shadowing. A bit that is 1 stops it |
| `C036` | Speed |
| `C038` to `C03B` | Serial |
| `C03C` to `C03F` | Sound |
| `C041` `C046` `C047` | Interrupts at the end of the picture, and each quarter of a second |
| `C068` | The IIe's switches, all at once |
| `C0E0` to `C0EF` | Disks |

Super hi-res is 200 lines of 160 bytes from `E12000`, a byte for each line at `E19D00` (640 dots, interrupt, fill, and which colours) and 16 lots of 16 colours at `E19E00`.

## Files of the ROMs

The two halves of `341-0748` are the other way round : `FF`, then `FE`.

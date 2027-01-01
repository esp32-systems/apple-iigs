#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      machine.py
#       Purpose :   What belongs to the Apple in control.py.
#       Date :      27th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       control.py is the same in every emulator. The settings, and what they do, are at its start.
#
# *******************************************************************************************
# *******************************************************************************************

from control import *

NAME = "the Apple IIgs"
GREETING = "IIGSCONTROL"
ROMS = "apple-iigs"
HAS = "try turbo sound network profile load type joy"
FRAME_RATE = 28636360 / (262 * 1824)    # 59.92 frames a second
REGISTERS = [ "A","X","Y","S","D","DBR","P","E","PC" ]
REGISTER_ROW = 9
FLAGS = ("P","NVMXDIZC")
ADDRESS_DIGITS = 6
JOYSTICK = { "up":1,"down":2,"left":4,"right":8,"fire":16,"fire2":32 }
PLAYERS = { "1":"1","2":"2" }
DRIVES = { "1":"0","2":"1","s1":"2","s2":"3","h1":"4","h2":"5","h3":"6","h4":"7" }
MEMORIES = { "sound":("PEEKS",None,"the sound chip's 64K"),"voices":("PEEKD",None,"the sound chip's 256 registers"),"battery":("PEEKB",None,"the battery's 256 bytes") }
START_DIRECTORY = "/software/apple-iigs"

ALIASES.update({ "break":"resetkey" })

MODELS = [ "rom01","rom03" ]                                                    # iigs_module.h's order

@Command("start <file>","put a disk that is on the storage in the first drive that takes one of its size, and restart","media",(1,1))
def StartCommand(link,storage,words,args):
    drive = int(link.Command("START",Name(words[0]),timeout = 60),16)
    print("It is in " + [ n for n,d in DRIVES.items() if d == str(drive) ][0])

@Command("reset [model]","turn it off and on, perhaps as another : rom01 or rom03",words = (0,1))
def ResetCommand(link,storage,words,args):
    if words and words[0].lower() not in MODELS: raise ControlError("The models are " + " ".join(MODELS))
    link.Command("RESET","0",*[ str(MODELS.index(w.lower())) for w in words ])

@Command("resetkey [command] [option]","press Control-Reset, with either or both of those held (both : it tests itself)","input",(0,2))
def ResetkeyCommand(link,storage,words,args):
    held = [ w.lower() for w in words ]
    if any(w not in ("command","option") for w in held): raise ControlError("usage : resetkey [command] [option]")
    link.Command("BREAK",str(("command" in held) + 2 * ("option" in held)))

@Command("panel","press Control-Command-Escape, for the Control Panel","input")
def PanelCommand(link,storage,words,args):
    link.Command("PANEL")

@Command("memory [K]","show or set how much memory it has, in K : 256 to 8192. It is used at the next reset",words = (0,1))
def MemoryCommand(link,storage,words,args):
    print("{0}K".format(int(link.Command("MEMORY",*[ "{0:X}".format(int(w)) for w in words ]),16)))

@Command("switches","the memory's and picture's switches, and the IIgs's own registers","memory")
def SwitchesCommand(link,storage,words,args):
    d = bytes.fromhex(link.Command("SWITCHES"))
    names = "80STORE RAMRD RAMWRT INTCXROM ALTZP SLOTC3ROM 80COL ALTCHAR TEXT MIXED PAGE2 HIRES DHIRES LCREAD LCWRITE LCBANK2".split()
    print("On     ",*[ n for n,v in zip(names,d) if v ])
    print("Off    ",*[ n for n,v in zip(names,d) if not v ])
    print("       ",*[ "{0} {1:02X}".format(n,v) for n,v in zip("C035 C036 C029 C02D C022 C034 C023 C041 C046 C031 interrupts".split(),d[16:]) ])
    print("Line   ",d[27] + d[28] * 256)

@Command("mouse <right> <down> [press]","move the mouse, and hold its button or let it go","input",words = (2,3))
def MouseCommand(link,storage,words,args):
    link.Command("MOUSE",*[ "{0:X}".format(int(w) & 0xFFFF) for w in words[:2] ],"1" if len(words) == 3 else "0")

@Command("regs [reg=value ...]","show the registers, or change them (A X Y S D DBR P E PC)","memory",(0,MANY))
def Registers(link,storage,words,args):
    SetRegisters(link,words)
    ShowRegisters(link,link.Command("REGS").split())

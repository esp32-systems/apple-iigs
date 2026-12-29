# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      run.py
#       Purpose :   Check the memory, time, picture, sound, interrupts, keyboard, mouse, clock, disks and serial port
#       Date :      28th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 run.py              It needs nothing else : its programs are here, and assembled by assembler.py.
#       python3 run.py roms         Then Apple's ROMs, if they are in build/roms : their own test, and a line of BASIC. A minute more.
#
#       Each program is a ROM of its own, at $D000 in bank $FF, and so in bank 0 as it starts. It leaves what it finds from $0300.
#
# *******************************************************************************************
# *******************************************************************************************

import cmath,math,os,socket,struct,subprocess,sys,tempfile,threading,time
from assembler import Assemble

HERE = os.path.dirname(os.path.abspath(__file__))
PROGRAM = os.path.join(HERE,"../../../build/iigs")
ROMS = os.path.join(HERE,"../../../build/roms/apple-iigs")
sys.path.insert(0,os.path.join(HERE,"../../scripts"))
FRAMES,LINE,CLOCK = 59.92,1824,28636360
wrong = 0

def Check(name,ok,why = ""):
    global wrong
    wrong += not ok
    print("{0:<60} {1} {2}".format(name,"ok" if ok else "WRONG","" if ok else why))

START = """
start: sei : clc : xce : rep #$38 : ldx #$1ff : txs : lda #0 : tcd : sep #$20 : pha : plb : sta $c036
"""
END = """
stop: jmp stop
none: rti
"""

def Machine(work,source,irq = "none",files = {}):
    """Its ROMs. The program starts with A 8 bits, and X and Y 16, at 1MHz."""
    vectors = "\n .org $ffe4\n .word none,none,none,none,none,{0},0,0,none,none,none,none,start,none".format(irq)
    code = Assemble(START + source + END + vectors,0xD000)
    assert len(code) == 0x3000
    rom = bytearray(0x20000)
    rom[0x1D000:] = code
    for a in range(0xC100,0xD000): rom[0x10000 + a] = a >> 8
    where = os.path.join(work,"systems/roms/apple-iigs")
    os.makedirs(where,exist_ok = True)
    characters = bytearray(0x4000)
    for c in range(256): characters[c * 8:c * 8 + 8] = bytes((0,0x7F,0x55,0,0x01,0x40,0,0x7F))
    for name,data in (("342-0077-b",rom),("344s0047.bin",characters),("341s0345.bin",bytes(0xC00))):
        with open(os.path.join(where,name),"wb") as f: f.write(data)
    for name,data in files.items():
        with open(os.path.join(work,name),"wb") as f: f.write(data)

class Result: pass

def Run(work,source,frames,*options,irq = "none",files = {}):
    Machine(work,source,irq,files)
    paths = [ os.path.join(work,n) for n in ("dump","shot","sound") ]
    subprocess.run([ PROGRAM,"-storage",work,"-headless","-speed","0","-model","rom01","-frames",str(frames),"-dump",paths[0],"-screenshot",paths[1],
                     "-samples",paths[2],*options ],check = True,stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL)
    r = Result()
    dump,shot,r.sound = [ open(p,"rb").read() for p in paths ]
    r.memory,r.slow,r.shot = dump[:0x20000],dump[0x20000:],shot[shot.index(b"255\n") + 4:]
    return r

def Pixel(r,x,y): return tuple(r.shot[(y * 1280 + x) * 3:][:3])
def Super(r,x,y): return Pixel(r,160 + x * 3 + 1,60 + y * 3 + 1)                            # x is one of 320
def Old(r,x,y): return Pixel(r,220 + x * 3 // 2,60 + y * 3 + 1)                             # and here one of 560
def Colour(c): return tuple(n * 17 for n in (c >> 8,(c >> 4) & 15,c & 15))
def Set(*writes): return " : ".join("lda #{0} : sta ${1:04x}".format(v & 0xFF,a) for a,v in writes) + "\n"
def Far(a,*data): return "".join("lda #{0} : sta ${1:06x}\n".format(v,a + i) for i,v in enumerate(data))
FAST = Set((0xC036,0x80))

# *******************************************************************************************
#
#                                         Memory, and time
#
# *******************************************************************************************

def InMemory(source):
    """For what can't run in the ROM : it is copied to $6000, and called."""
    code = Assemble(source,0x6000)
    return "ldx #0\ncopy: lda there,x : sta $6000,x : inx : cpx #{0} : bne copy : jsr $6000 : jmp stop\nthere: .byte {1}\n".format(len(code),",".join(map(str,code)))

def Memory(work):
    def Test(name,source,*want,at = 0x300,**options):
        r = Run(work,source,4,**options)
        got = r.memory[at:at + len(want)]
        Check(name,got == bytes(want),got.hex())
        return r
    r = Run(work,"lda #$11 : sta $0400 : lda #$22 : sta $012000 : lda #$33 : sta $2000 : lda #8 : sta $c035 : lda #$44 : sta $0401 : lda #$55 : sta $012001\n"
                 "lda #$1f : tsb $c035 : lda #$66 : sta $0402 : sta $012002 : sta $2002 : sta $e10003",4)
    s = r.slow
    Check("Text and hi-res are shadowed, until they aren't",(s[0x400:0x403],s[0x12000:0x12003],s[0x2000],s[0x2002]) == (b"\x11\x44\0",b"\x22\x55\0",0x33,0),
          "{0} {1} {2:x} {3:x}".format(s[0x400:0x403],s[0x12000:0x12003],s[0x2000],s[0x2002]))
    Check("What is written is in the fast memory as well",r.memory[0x400:0x403] == b"\x11\x44\x66" and r.memory[0x12000:0x12003] == b"\x22\x55\x66")
    Test("The IIe's second 64K is bank 1","lda #$5a : sta $c005 : sta $6000 : sta $c004 : lda $016000 : sta $300 : lda $6000 : sta $301\n"
         "sta $c003 : lda $6000 : sta $c002 : sta $302",0x5A,0,0x5A)
    Test("Its zero page and stack too","lda #$77 : sta $10 : lda #$88 : sta $c009 : sta $10 : sta $c008 : lda $10 : sta $300 : lda $010010 : sta $301",0x77,0x88)
    card = "lda $c08b : lda $c08b : lda #1 : sta $d000 : lda $c083 : lda $c083 : lda #2 : sta $d000 : lda #3 : sta $e000 : lda $c08b : ldx $d000 : stx $300\n" \
           "lda $c083 : ldx $d000 : stx $302 : lda $c08a : ldx $d000 : stx $304 : rts"
    r = Run(work,InMemory(card),4)
    Check("The language card's two banks, and the ROM",r.memory[0x300] == 1 and r.memory[0x302] == 2 and r.memory[0x304] == 0x78,r.memory[0x300:0x305].hex())
    Check("Where they are",(r.memory[0xC000],r.memory[0xD000],r.memory[0xE000]) == (1,2,3),str((r.memory[0xC000],r.memory[0xD000],r.memory[0xE000])))
    off = "lda #$48 : sta $c035 : lda #$99 : sta $c100 : lda $c100 : sta $300 : lda #$98 : sta $d123 : lda $d123 : sta $301 : lda #8 : sta $e0c035 : rts"
    Test("Shadowing the card and I/O can be turned off",InMemory(off),0x99,0x98)
    for k in (256,1024,1280,4096,8192):
        code = "ldx #0\nnext: rep #$20 : txa : sep #$20 : pha : plb : txa : eor #$ff : sta $7123 : inx : cpx #$80 : bne next\nldx #0 : ldy #0\nlook: txa : pha : plb : txa : eor #$ff : cmp $7123 : bne no : iny\n" \
               "no: inx : cpx #$80 : bne look : lda #0 : pha : plb : sty $300"
        got = struct.unpack_from("<H",Run(work,code,8,"-memory",str(k)).memory,0x300)[0]
        Check("{0}K is all there, and no more".format(k),got == k // 64,"{0} banks".format(got))

TIMER = "sync: lda $c019 : bmi sync\nsyn2: lda $c019 : bpl syn2\n"
READ = "lda $c02e : xba : lda $c02f : rep #$20 : sta ${0:03x} : sep #$20\n"

def Lines(high,low):                                                                        # $C02E and $C02F, as cycles in a frame
    down,across = (high << 1) | (low >> 7),low & 0x7F
    return ((down - 0x1C0) % 262) * 65 + (across - 0x3F if across else 0)

def Time(work):
    loop = "ldx #{0}\n{1}: dex : bne {1}\n"
    for name,speed,where,cycle in (("fast, from ROM",0x80,"",11),("at 1MHz",0,"",28),):
        r = Run(work,Set((0xC036,speed)) + TIMER + READ.format(0x300) + loop.format(2000,"l") + READ.format(0x302),8)
        got = (Lines(r.memory[0x301],r.memory[0x300]) * -1 + Lines(r.memory[0x303],r.memory[0x302])) * 28
        want = 2000 * 5 * cycle * (LINE / 65 / 28 if cycle == 28 else 1)
        Check("10000 cycles, " + name,abs(got - want) < 28 * 12,"{0} instead of {1}".format(got,want))
    for name,address,each in (("read from bank 0","$1234",4 * 11 + 5 * 11),("read from bank E0","$e01234",2 * 28 + 9 * 11),("shadowed write","sta",2 * 28 + 8 * 11)):
        code = "sta $0400" if address == "sta" else "lda " + address
        r = Run(work,FAST + TIMER + READ.format(0x300) + "ldx #1000\nl: {0} : dex : bne l\n".format(code) + READ.format(0x302),12)
        got = (Lines(r.memory[0x303],r.memory[0x302]) - Lines(r.memory[0x301],r.memory[0x300])) * 28 / 1000
        Check("Time of a " + name,abs(got - each) < 18 if "bank 0" not in name else abs(got - each) < 1,"{0:.0f} instead of about {1}".format(got,each))

# *******************************************************************************************
#
#                                             Interrupts
#
# *******************************************************************************************

COUNT = "rep #$30 : pha : phx : sep #$20\n{0}\nrep #$20 : inc $300 : sep #$20 : bra out\nout: rep #$30 : plx : pla : rti\n.a8\n"

def Interrupts(work):
    def Times(name,setup,clear,low,high,frames = 130,extra = ""):
        r = Run(work,"jmp main\nirq: " + COUNT.format(clear) + "main: " + FAST + setup + " : cli\n" + extra,frames,irq = "irq")
        n = struct.unpack_from("<H",r.memory,0x300)[0]
        Check(name,low <= n <= high,str(n))
        return r
    Times("The start of the blanking","lda #8 : sta $c041","sta $c047",128,131)
    Times("Each quarter of a second","lda #$10 : sta $c041","sta $c047",8,9)
    Times("Each second","lda #4 : sta $c023","lda #$bf : and $c032 : lda #0 : sta $c032 : lda #4 : sta $c023",2,3)
    r = Times("A line of super hi-res",Set((0xC029,0xC1)) + Far(0xE19D00 + 100,0x40) + "lda #2 : sta $c023",
              "lda $c02e : sta $302 : lda $c02f : sta $303 : lda #0 : sta $c032 : lda #2 : sta $c023",128,131)
    line = ((r.memory[0x302] << 1) | (r.memory[0x303] >> 7)) - 0x100
    Check("As that line is drawn",line in (100,101),str(line))
    ends = CLOCK / 4 / 8 / 34 / 256 * 130 / FRAMES                                          # A byte each sample, of 256, with all 32 enabled
    Times("The Ensoniq's, at the end of a table","ldx #0 : lda #$6f : sta $c03c : stz $c03e : lda #$10 : sta $c03f : lda #$c0\nw: sta $c03d : inx : cpx #256 : bne w\n"
          + Doc((0xE1,62),(0x00,0),(0x20,2),(0x40,0),(0x80,0x10),(0xC0,0),(0xA0,8)).rstrip("\n"),"lda #$0f : sta $c03c : lda #$e0 : sta $c03e : lda $c03d : lda $c03d",
          int(ends * 0.98) - 3,int(ends) + 2)

# *******************************************************************************************
#
#                                             The picture
#
# *******************************************************************************************

def Picture(work):
    loops = "ldx #0\n{0}: lda {1} : sta $e1{2:04x},x : inx : cpx #{3} : bne {0}\n"
    setup = FAST + Set((0xC029,0xC1),(0xC034,0x04)) + loops.format("clr","#0",0x2000,0x7E00) + "ldx #0\np: txa : sta $e19e00,x : lda #7 : sta $e19e01,x : inx : inx : cpx #$200 : bne p\n"
    def Entry(n): return Colour(0x700 | (n * 2 & 0xFF))                                      # Colour n of the 256
    r = Run(work,setup + Far(0xE12000,0x12,0x34) + Far(0xE120A0,0x01) + Far(0xE19D01,0x03) + Far(0xE12000 + 199 * 160 + 159,0xEF),30)
    Check("Super hi-res 320",[ Super(r,x,0) for x in range(5) ] == [ Entry(n) for n in (1,2,3,4,0) ],str([ Super(r,x,0) for x in range(5) ]))
    Check("Another palette, for a line",Super(r,1,1) == Entry(0x31),str(Super(r,1,1)))
    Check("Its last byte",[ Super(r,x,199) for x in (318,319) ] == [ Entry(14),Entry(15) ])
    Check("The border",Pixel(r,10,300) == (0,0x77,0x22) and Pixel(r,600,30) == (0,0x77,0x22),str(Pixel(r,10,300)))
    r = Run(work,setup + Far(0xE19D00,0x20) + Far(0xE12000,0x50,0x00,0x60),30)
    Check("Fill",[ Super(r,x,0) for x in range(6) ] == [ Entry(n) for n in (5,5,5,5,6,6) ],str([ Super(r,x,0) for x in range(6) ]))
    r = Run(work,setup + Far(0xE19D00,0x80) + Far(0xE12000,0x1B),30)
    dots = [ Pixel(r,160 + x * 3 // 2 + (x & 1),61) for x in range(4) ]
    Check("Super hi-res 640",dots == [ Entry(n) for n in (8,13,2,7) ],str(dots))
    r = Run(work,Set((0xC035,8)) + setup.replace("$e1","$01") + Far(0x012000,0x12) ,30)
    Check("In bank 1 it isn't shadowed when that is off",Super(r,0,0) == Colour(0) and r.memory[0x12000] == 0x12,str(Super(r,0,0)))
    r = Run(work,Set((0xC035,0)) + setup.replace("$e1","$01") + Far(0x012000,0x12) ,30)
    Check("and is, when it's asked for",Super(r,0,0) == Entry(1),str(Super(r,0,0)))
    clear = Set((0xC051,0),(0xC022,0xF2)) + "rep #$20 : ldx #0 : lda #$a0a0\nc: sta $400,x : inx : inx : cpx #$400 : bne c : sep #$20\n"
    r = Run(work,clear,30)
    ink,paper = (255,255,255),(0,0,0x99)
    Check("Text, in its colours",Old(r,4,0) == paper and Old(r,4,1) != Old(r,4,0),str((Old(r,4,0),Old(r,4,1))))
    hires = Set((0xC050,0),(0xC057,0),(0xC052,0)) + "ldx #0 : lda #0\nh: sta $2000,x : inx : cpx #$2000 : bne h\n"
    r = Run(work,hires + "lda #$ff : ldx #0\ni: sta $2000,x : inx : cpx #40 : bne i : lda #$2a : sta $2400 : lda #$55 : sta $2401",30)
    Check("Hi-res",Old(r,280,0) == (255,255,255) and Old(r,280,2) == (0,0,0) and Old(r,14,1) not in ((0,0,0),(255,255,255)),str((Old(r,280,0),Old(r,14,1))))
    lores = Set((0xC050,0),(0xC056,0),(0xC052,0)) + "ldx #0 : lda #$1c\nh: sta $400,x : inx : cpx #$400 : bne h\n"
    r = Run(work,lores,30)
    Check("Lo-res",Old(r,280,1) == (0x11,0xDD,0) and Old(r,280,5) == (0xDD,0,0x33),str((Old(r,280,1),Old(r,280,5))))
    bars = FAST + "again: lda $c02e : and #$0f : sta $c034 : jmp again"
    r = Run(work,Set((0xC029,0xC1)) + bars,30)
    Check("The border can change at any line",len({ Pixel(r,10,y * 3 + 90) for y in range(0,120,2) }) == 16,str(len({ Pixel(r,10,y * 3 + 90) for y in range(0,120,2) })))

# *******************************************************************************************
#
#                                             Sound
#
# *******************************************************************************************

def Doc(*registers): return "lda #$0f : sta $c03c\n" + "".join("lda #{0} : sta $c03e : lda #{1} : sta $c03d\n".format(r,v) for r,v in registers)

def Tone(sound,hertz,side = 0):
    """How much of it is that note, and what there is altogether, in the last half second."""
    s = struct.unpack("<{0}h".format(len(sound) // 2),sound)[side::2][-24000:]
    mean = sum(s) / len(s)
    at = sum((v - mean) * cmath.exp(-2j * math.pi * hertz * i / 48000) for i,v in enumerate(s))
    return abs(at) * 2 / len(s),math.sqrt(sum((v - mean) ** 2 for v in s) / len(s))

def Sound(work):
    square = "lda #$6f : sta $c03c : lda #0 : sta $c03e : lda #$10 : sta $c03f : ldx #0\nw: lda #$c0 : cpx #128 : bcc up : lda #$40\nup: sta $c03d : inx : cpx #256 : bne w\n"
    enabled,frequency = 32,0x0200
    hertz = CLOCK / 4 / 8 / (enabled + 2) * frequency / 131072
    voice = ((0xE1,(enabled - 1) * 2),(0x00,frequency & 0xFF),(0x20,frequency >> 8),(0x40,255),(0x80,0x10),(0xC0,0),(0xA0,0))
    r = Run(work,FAST + square + Doc(*voice),90)
    note,power = Tone(r.sound,hertz)
    amplitude = (0x40 * 255) >> 3
    Check("The Ensoniq plays {0:.1f}Hz, as its sums say".format(hertz),abs(note - amplitude * 4 / math.pi) < amplitude * 0.05,"{0:.0f} of {1:.0f}".format(note,amplitude * 4 / math.pi))
    Check("and nothing else",abs(power - amplitude) < amplitude * 0.05,"{0:.0f}".format(power))
    r = Run(work,FAST + square + Doc(*voice),90,"-stereo")
    Check("On the right only, in stereo",Tone(r.sound,hertz,0)[1] == 0 and Tone(r.sound,hertz,1)[1] > 1000)
    r = Run(work,"k: lda $c030 : ldx #100\nd: dex : bne d : jmp k",60)
    cycles = 4 + 3 + 100 * 5 - 1 + 3
    hertz = CLOCK * 65 / LINE / cycles / 2
    note,power = Tone(r.sound,hertz)
    Check("The speaker, at {0:.1f}Hz".format(hertz),note > power * 1.2,"{0:.0f} of {1:.0f}".format(note,power))
    r = Run(work,"lda #$60 : sta $c03c : stz $c03e : stz $c03f : lda #$12 : sta $c03d : lda #$34 : sta $c03d : stz $c03e\nlda $c03d : lda $c03d : sta $300 : lda $c03d : sta $301 : lda $c03e : sta $302",5)
    Check("Its memory is read a byte late",r.memory[0x300:0x303] == b"\x12\x34\x03",r.memory[0x300:0x303].hex())

# *******************************************************************************************
#
#                                   The clock, battery, keyboard and disks
#
# *******************************************************************************************

CLOCKS = """jmp main
send: sta $c033 : lda #$a0 : sta $c034
wait: lda $c034 : bmi wait : rts
take: lda #$e0 : sta $c034
wai2: lda $c034 : bmi wai2 : lda $c033 : rts
main: """

def Clock(work):
    write = "lda #$3a : jsr send : lda #$54 : jsr send : lda #$a7 : jsr send\n"                 # Byte $55
    read = "lda #$ba : jsr send : lda #$54 : jsr send : jsr take : sta $300\n"
    r = Run(work,CLOCKS + write + read + "".join("lda #${0:x} : jsr send : jsr take : sta $31{1}\n".format(0x81 + i * 4,i) for i in range(4)),10)
    Check("A byte of the battery's memory",r.memory[0x300] == 0xA7,r.memory[0x300:0x301].hex())
    now = time.localtime()
    seconds = struct.unpack_from("<I",r.memory,0x310)[0] - (((now.tm_year - 1904) * 365 + (now.tm_year - 1901) // 4 + now.tm_yday - 1) * 86400 + now.tm_hour * 3600 + now.tm_min * 60 + now.tm_sec)
    Check("The time",abs(seconds) <= 3,"{0} seconds out".format(seconds))
    r = Run(work,CLOCKS + read,10)
    Check("The battery keeps it",r.memory[0x300] == 0xA7,r.memory[0x300:0x301].hex())

def Keyboard(work):
    r = Run(work,"ldx #0\nk: lda $c000 : bpl k : sta $300,x : sta $c010 : inx : jmp k",60,"-do","10:t/aB1|")
    Check("Keys",r.memory[0x300:0x305] == b"\xE1\xC2\xB1\x8D\0",r.memory[0x300:0x305].hex())
    r = Run(work,"ldx #0\nk: lda $c027 : bpl k : lda $c024 : sta $300,x : inx : jmp k",60,"-do","30:m/5,-3 40:b/1")
    Check("The mouse",r.memory[0x300] & 0x7F == 5 and r.memory[0x301] & 0x7F == 0x7D and not (r.memory[0x302] & 0x80 and r.memory[0x303] & 0x80),r.memory[0x300:0x306].hex())
    count = "sta $c070 : ldx #0\n{0}: inx : lda $c06{1} : bmi {0} : stx $3{1}0\nldy #3000\n{0}w: dey : bne {0}w\n"
    for bits,want in ((0,(155,155)),(4,(1,155)),(8,(311,155)),(1,(155,1))):
        r = Run(work,"ldy #60000\nz: dey : bne z\n" + count.format("p4_",4) + count.format("p5_",5) + "lda $c061 : sta $300",60,"-do","1:j/" + str(bits | 16))
        got = [ struct.unpack_from("<H",r.memory,a)[0] for a in (0x340,0x350) ]
        Check("The stick, {0}".format({ 0:"in the middle",4:"left",8:"right",1:"up" }[bits]),all(abs(g - w) < 12 for g,w in zip(got,want)) and r.memory[0x300] & 0x80,str(got))

def Find(data,mark):
    at = data.find(mark)
    return data[at:at + 14] if at >= 0 else b"".ljust(14,b"\0")

def Disks(work):
    raw = "ldx #0\nn: lda $c0ec : bpl n : sta $2000,x : inx : cpx #$2000 : bne n\n"
    dos = bytes((i // 256 * 7 + i) & 0xFF for i in range(143360))
    r = Run(work,Set((0xC031,0)) + "lda $c0ea : lda $c0e9 : lda $c0ee : lda $c0ec\n" + raw,80,"-realdisk","-s1","/a.dsk",files = { "a.dsk":dos })
    a = Find(r.memory[0x2000:0x4000],b"\xD5\xAA\x96")
    volume,track,sector,total = [ ((a[i] << 1) | 1) & a[i + 1] for i in range(3,11,2) ]
    Check("A 5.25 inch disk's sector",total == volume ^ track ^ sector and volume == 254 and track == 0 and sector < 16,a.hex())
    disk = bytes((i // 512 + i) & 0xFF for i in range(819200))
    motor = "lda #$40 : sta $c031\nlda $c0e8 : lda $c0ed : lda #$0f : sta $c0ef : lda $c0ec : lda $c0ee : lda $c0ea : lda $c0e9\n"
    # Each command is on CA0, CA1, CA2 and SEL, and LSTRB goes on and off : turn it on
    motor += "lda $c0e0 : lda $c0e3 : lda $c0e4 : lda #$40 : sta $c031 : lda $c0e7 : lda $c0e6\n"
    motor += "ldy #40000\nq: dey : bne q\nlda $c0e1 : lda $c0e2 : lda $c0e4 : lda $c0ec : lda $c0ee\n"
    r = Run(work,FAST + motor + raw,80,"-realdisk","-1","/b.po",files = { "b.po":disk })
    a = Find(r.memory[0x2000:0x4000],b"\xD5\xAA\x96")
    codes = [ 0x96,0x97,0x9A,0x9B,0x9D,0x9E,0x9F,0xA6,0xA7,0xAB,0xAC,0xAD,0xAE,0xAF,0xB2,0xB3,0xB4,0xB5,0xB6,0xB7,0xB9,0xBA,0xBB,0xBC,0xBD,0xBE,0xBF,0xCB,0xCD,0xCE,
              0xCF,0xD3,0xD6,0xD7,0xD9,0xDA,0xDB,0xDC,0xDD,0xDE,0xDF,0xE5,0xE6,0xE7,0xE9,0xEA,0xEB,0xEC,0xED,0xEE,0xEF,0xF2,0xF3,0xF4,0xF5,0xF6,0xF7,0xF9,0xFA,0xFB,
              0xFC,0xFD,0xFE,0xFF ]
    v = [ codes.index(b) if b in codes else 99 for b in a[3:8] ]
    Check("A 3.5 inch disk's sector",v[0] == 0 and v[1] < 12 and v[4] == v[0] ^ v[1] ^ v[2] ^ v[3],a.hex())

def Hard(work):
    disk = bytes((i // 512 * 3 + i) & 0xFF for i in range(2048 * 512))
    call = "sec : xce : jsr $c740 : php : clc : xce : rep #$10 : pla : sta ${0:x}\n"
    code = "lda #1 : sta $42 : lda #$70 : sta $43 : stz $44 : lda #$10 : sta $45 : lda #5 : sta $46 : lda #1 : sta $47\n" + call.format(0x300)
    code += "ldx #511\nb: lda $1000,x : eor #$ff : sta $1000,x : dex : bpl b : lda #2 : sta $42 : lda #7 : sta $46\n" + call.format(0x301)
    r = Run(work,code,30,"-h1","/c.hdv",files = { "c.hdv":disk })
    want = bytes(b ^ 0xFF for b in disk[0x105 * 512:0x106 * 512])
    after = open(os.path.join(work,"c.hdv"),"rb").read()
    Check("A hard disk's block is read",r.memory[0x1000:0x1200] == want and not r.memory[0x300] & 1,r.memory[0x1000:0x1008].hex())
    Check("and written",after == disk[:0x107 * 512] + want + disk[0x108 * 512:] and not r.memory[0x301] & 1)

def Control(work):
    """The serial port, and control.py's commands."""
    import control
    Machine(work,"".join("lda #{0} : sta $c038 : lda #{1} : sta $c038\n".format(*v) for v in ((4,0x44),(11,0x50),(12,0x0A),(13,0),(14,1),(5,0x68),(3,0xC1))) + "ldx #0\n"
                 "e: inc $340 : lda $c038 : and #1 : beq e : lda $c03a : sta $300,x : inx : eor #$20 : sta $c03a : jmp e")
    with socket.socket() as s: s.bind(("127.0.0.1",0));port = str(s.getsockname()[1])
    p = subprocess.Popen([ PROGRAM,"-storage",work,"-headless","-model","rom01","-control",port,"-uart" ],stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL)
    try:
        for _ in range(50):
            time.sleep(0.1)
            try: serial = socket.create_connection(("127.0.0.1",6511),1);break
            except OSError: pass
        link = control.Link("tcp:127.0.0.1:" + port)
        serial.sendall(b"abc");serial.settimeout(2);got = b""
        try:
            while len(got) < 3: got += serial.recv(10)
        except OSError: pass
        Check("The serial port, there and back",got == b"ABC",str(got))
        Check("Reading memory",control.ReadMemory(link,0x300,3) == b"abc")
        link.Command("PAUSE");before = control.ReadMemory(link,0x340,1);time.sleep(0.2)
        Check("Pausing",control.ReadMemory(link,0x340,1) == before)
        link.Command("RESUME")
        Check("How much memory it has",int(link.Command("MEMORY"),16) == 1280)
    finally: p.terminate();p.wait()

# *******************************************************************************************
#
#                                             Apple's ROMs
#
# *******************************************************************************************

def Screen(slow):                                                                           # 40 columns of text
    return [ bytes(b & 0x7F for b in slow[0x400 + (row & 7) * 128 + (row >> 3) * 40:][:40]).decode("latin1") for row in range(24) ]

def Real(work):
    for model,names in (("rom01",("342-0077-b","341s0345.bin")),("rom03",("341-0728","341-0748","341s0632-2.bin"))):
        if not all(os.path.exists(os.path.join(ROMS,n)) for n in names + ("344s0047.bin",)): print(model + " isn't here");continue
        def Try(frames,do):
            dump = os.path.join(work,"dump")
            subprocess.run([ PROGRAM,"-storage",os.path.join(work,model),"-headless","-speed","0","-model",model,"-frames",str(frames),"-dump",dump,"-do",do ],
                           check = True,stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL)
            return Screen(open(dump,"rb").read()[0x20000:])
        os.makedirs(os.path.join(work,model),exist_ok = True)
        text = Try(1000,"700:r/0 800:t/PRINT_6*7|")
        Check(model + " : PRINT 6*7",any(a.strip().endswith("PRINT 6*7") and b.strip() == "42" for a,b in zip(text,text[1:])),str(text[18:]))
        text = Try(12000 if model == "rom01" else 30000,"700:r/3")
        Check(model + " : its own test","System Good" in "".join(text),str([ t for t in text if t.strip() ][-1:]))

if __name__ == "__main__":
    os.environ.update(SDL_VIDEODRIVER = "dummy",SDL_AUDIODRIVER = "dummy")
    parts = [ Memory,Time,Interrupts,Picture,Sound,Clock,Keyboard,Disks,Hard,Control ]
    chosen = [ p for p in parts if p.__name__.lower() in sys.argv[1:] ]
    if "roms" in sys.argv[1:]: chosen = (chosen or parts) + [ Real ]
    for part in chosen or parts:
        with tempfile.TemporaryDirectory() as work: part(work)
    print("{0} wrong".format(wrong))
    sys.exit(wrong != 0)

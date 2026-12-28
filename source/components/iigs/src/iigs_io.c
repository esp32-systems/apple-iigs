// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      iigs_io.c
//      Purpose :   What is at $C0xx in the Apple IIgs : its switches, and the way to its chips
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      $C000 to $C01F, $C050 to $C05F and $C080 to $C08F are the IIe's. Most of the rest are only in a IIgs :
//
//          21 mono  22 text's colours  23 32 the VGC's interrupts  24-27 the keyboard and mouse  29 the picture  2B language
//          2D slots  2E 2F where the beam is  30 speaker  31 which disk drives  33 34 clock, and border  35 shadowing  36 speed
//          38-3B serial  3C-3F sound  41 46 47 the Mega II's interrupts  68 the IIe's switches, all at once
//
//      Interrupts : the picture's end, a quarter of a second, the end of a line that asks for it, each second, sound, serial, and
//      the keyboard and mouse. Each says if it is asking, and the processor's line is on while any is.
//

#include <string.h>
#include "iigs_local.h"

#define PADDLE_STEP     (11 * MCH_SLOW)                                             // The time each of a paddle's 256 is worth
#define PADDLES         (4)
#define QUARTER         (15)                                                        // Frames
#define BLANK_LINE      (192)
#define FIRST_COLUMN    (25)                                                        // Cycles in a line before the picture

enum { VGC_INTERRUPT = 0x80,VGC_SECOND = 0x40,VGC_LINE = 0x20,VGC_SECOND_ON = 0x04,VGC_LINE_ON = 0x02 }; // $C023
enum { MEGA_QUARTER = 0x10,MEGA_BLANK = 0x08 };                                     // $C041, and $C046

bool mchIsMotorOn = false;
static int64_t paddleAt[PADDLES];                                                   // When each goes off
static uint8_t paddles[PADDLES] = { 128,128,128,128 },buttons = 0;
static uint32_t lastSecond = 0;
static int quarter = 0;

void MCHSetPaddle(int n,int value) { paddles[n & 3] = (value < 0) ? 0 : (value > 255) ? 255 : value; }
void MCHSetButton(int n,bool isDown) { if (isDown) buttons |= 1 << n; else buttons &= ~(1 << n); }

// *******************************************************************************************
//
//                                        Interrupts
//
// *******************************************************************************************

static void _CheckVGC(void) {
    const bool on = ((sw.vgc & VGC_SECOND) && (sw.vgc & VGC_SECOND_ON)) || ((sw.vgc & VGC_LINE) && (sw.vgc & VGC_LINE_ON));
    sw.vgc = on ? sw.vgc | VGC_INTERRUPT : sw.vgc & ~VGC_INTERRUPT;
    MCHInterrupt(IRQ_VGC,on);
}

static void _CheckMega(void) { MCHInterrupt(IRQ_MEGA,(sw.happened & sw.interrupts & (MEGA_QUARTER | MEGA_BLANK)) != 0); }

void KEEPINRAM(IOCheck)(void) {
    MCHInterrupt(IRQ_ADB,ADBInterrupt(&iigs.adb));
    MCHInterrupt(IRQ_SERIAL,SCCInterrupt(&iigs.scc));
}

void IOSetVBL(void) {
    if (sw.interrupts & MEGA_BLANK) sw.happened |= MEGA_BLANK;
    if (++quarter >= QUARTER) { quarter = 0;if (sw.interrupts & MEGA_QUARTER) sw.happened |= MEGA_QUARTER; }
    _CheckMega();
    const uint32_t second = iigs.rtc.seconds();
    if (second != lastSecond) { lastSecond = second;sw.vgc |= VGC_SECOND;_CheckVGC(); }
}

/**
 * @brief      The end of a line of the picture. In super hi-res each says if it is to interrupt.
 */
void KEEPINRAM(IOEndLine)(int line) {
    if (line >= VID_LINES || !(sw.newVideo & VIDEO_SUPER) || !(memSlow[0x19D00 + line] & 0x40)) return;
    sw.vgc |= VGC_LINE;_CheckVGC();
}

// *******************************************************************************************
//
//                                         Reading
//
// *******************************************************************************************

static uint8_t _Flag(bool on) { return (on ? 0x80 : 0) | (ADBReadKey(&iigs.adb) & 0x7F); }

/**
 * @brief      Where the beam was as this cycle began. It can be on the next line already, as an instruction isn't stopped half way.
 * @return     The line. *cycle is 0 to 64.
 */
static int _Beam(int *cycle) {
    int line = mchLine,t = (int)(MCHNow() - mchLineAt) - MCH_SLOW;
    if (t < 0) { t += MCH_LINE;line = (line == 0) ? MCH_LINES - 1 : line - 1; }
    while (t >= MCH_LINE) { t -= MCH_LINE;line = (line == MCH_LINES - 1) ? 0 : line + 1; }
    *cycle = t / MCH_SLOW;
    if (*cycle > 64) *cycle = 64;
    return line;
}

static uint8_t _Counter(bool isDown) {                                              // $C02E, or $C02F for the low bit of it and across
    int cycle;
    const int line = _Beam(&cycle),down = (line < 256) ? line + 0x100 : line - 256 + 0xFA;
    return isDown ? down >> 1 : ((down & 1) << 7) | ((cycle == 0) ? 0 : 0x3F + cycle);
}

static uint8_t _State(void) {                                                       // $C068
    return (sw.isAuxZero ? 0x80 : 0) | (sw.isPage2 ? 0x40 : 0) | (sw.isAuxRead ? 0x20 : 0) | (sw.isAuxWrite ? 0x10 : 0) | (sw.isCardROM ? 0x08 : 0)
         | (sw.isBank2 ? 0x04 : 0) | (sw.isInternal ? 0x01 : 0);
}

static void _SetState(uint8_t d) {
    MCHChangePicture();
    sw.isAuxZero = d & 0x80;sw.isPage2 = d & 0x40;sw.isAuxRead = d & 0x20;sw.isAuxWrite = d & 0x10;sw.isCardROM = d & 0x08;
    sw.isBank2 = d & 0x04;sw.isInternal = d & 0x01;
    MEMMapZero();MEMMapLow();MEMMapCard();
}

/**
 * @brief      $C05x, and $C08x : what it is doesn't matter, only where.
 */
static void KEEPINRAM(_Touch)(int reg,bool isWrite) {
    if (reg >= 0x80 && reg < 0x90) {
        const bool isOdd = reg & 1,rom = (reg & 3) == 1 || (reg & 3) == 2,bank2 = !(reg & 8);
        const bool write = isOdd ? (sw.isCardWrite || (!isWrite && sw.isNearlyWrite)) : false;
        sw.isNearlyWrite = isOdd && !isWrite;
        if (rom == sw.isCardROM && bank2 == sw.isBank2 && write == sw.isCardWrite) return;
        sw.isCardROM = rom;sw.isBank2 = bank2;sw.isCardWrite = write;
        MEMMapCard();
        return;
    }
    const bool on = reg & 1;
    switch (reg & 0xFE) {
        case 0x50: if (sw.isText != on) { MCHChangePicture();sw.isText = on; } break;
        case 0x52: if (sw.isMixed != on) { MCHChangePicture();sw.isMixed = on; } break;
        case 0x54: if (sw.isPage2 != on) { MCHChangePicture();sw.isPage2 = on;if (sw.is80Store) MEMMapLow(); } break;
        case 0x56: if (sw.isHires != on) { MCHChangePicture();sw.isHires = on;if (sw.is80Store) MEMMapLow(); } break;
        case 0x5E: if (sw.isDouble != !on) { MCHChangePicture();sw.isDouble = !on; } break;
        case 0x70: {
            const int64_t now = MCHNow();
            for (int i = 0;i < PADDLES;i++) if (now >= paddleAt[i]) paddleAt[i] = now + paddles[i] * PADDLE_STEP + 2 * MCH_SLOW;
            break;
        }
    }
}

uint8_t KEEPINRAM(IORead)(int reg) {
    switch (reg) {
        case 0x10: { const uint8_t d = ADBClearKey(&iigs.adb);IOCheck();return d; }
        case 0x24: case 0x26: { const uint8_t d = ADBRead(&iigs.adb,reg);IOCheck();return d; }
        case 0x30: SNDSpeaker();return 0;
        case 0x38: case 0x39: { const uint8_t d = SCCReadControl(&iigs.scc,(reg & 1) ? 0 : 1);IOCheck();return d; }
        case 0x3A: case 0x3B: { const uint8_t d = SCCReadData(&iigs.scc,(reg & 1) ? 0 : 1);IOCheck();return d; }
        case 0x3D: return SNDReadReg(reg);
        case 0x47: sw.happened = 0;_CheckMega();return 0;
    }
    if (reg >= 0x50 && reg < 0x60) { _Touch(reg,false);return 0; }
    if (reg == 0x70) { _Touch(reg,false);return 0; }
    if (reg >= 0x80 && reg < 0x90) { _Touch(reg,false);return 0; }
    if (reg >= 0xE0 && reg < 0xF0) return DSKRead(reg & 15,MCHNow());
    if (reg >= 0xF0) return HRDRead(reg & 15);
    return IOPeek(reg);
}

/**
 * @brief      What is there, for those that don't mind being read.
 */
uint8_t KEEPINRAM(IOPeek)(int reg) {
    if (reg < 0x10) return ADBReadKey(&iigs.adb);
    switch (reg) {
        case 0x10: return ADBReadKey(&iigs.adb);
        case 0x11: return _Flag(sw.isBank2);
        case 0x12: return _Flag(!sw.isCardROM);
        case 0x13: return _Flag(sw.isAuxRead);
        case 0x14: return _Flag(sw.isAuxWrite);
        case 0x15: return _Flag(sw.isInternal);
        case 0x16: return _Flag(sw.isAuxZero);
        case 0x17: return _Flag(sw.isSlot3);
        case 0x18: return _Flag(sw.is80Store);
        case 0x19: return _Flag(mchLine >= BLANK_LINE);
        case 0x1A: return _Flag(sw.isText);
        case 0x1B: return _Flag(sw.isMixed);
        case 0x1C: return _Flag(sw.isPage2);
        case 0x1D: return _Flag(sw.isHires);
        case 0x1E: return _Flag(sw.isAlternate);
        case 0x1F: return _Flag(sw.is80Columns);
        case 0x21: return sw.mono;
        case 0x22: return sw.colours;
        case 0x23: return sw.vgc;
        case 0x25: case 0x27: return ADBRead(&iigs.adb,reg);
        case 0x29: return sw.newVideo;
        case 0x2B: return sw.language;
        case 0x2D: return sw.slots;
        case 0x2E: case 0x2F: return _Counter(reg == 0x2E);
        case 0x31: return sw.diskReg;
        case 0x33: return RTCGetData(&iigs.rtc);
        case 0x34: return sw.border;
        case 0x35: return sw.shadow;
        case 0x36: return sw.speed;
        case 0x37: return sw.dma;
        case 0x3C: case 0x3E: case 0x3F: return SNDReadReg(reg);
        case 0x41: return sw.interrupts;
        case 0x46: return sw.happened | ((iigs.adb.buttons & 1) ? 0x80 : 0) | ((sw.happened & sw.interrupts) ? 1 : 0);
        case 0x61: return (buttons & 1) ? 0x80 : 0;
        case 0x62: return (buttons & 2) ? 0x80 : 0;
        case 0x63: return (buttons & 4) ? 0x80 : 0;
        case 0x64: case 0x65: case 0x66: case 0x67: return (MCHNow() < paddleAt[reg & 3]) ? 0x80 : 0;
        case 0x68: return _State();
    }
    return 0;
}

// *******************************************************************************************
//
//                                         Writing
//
// *******************************************************************************************

static void _Switch(int reg) {                                                      // $C000 to $C00F
    const bool on = reg & 1;
    switch (reg >> 1) {
        case 0: MCHChangePicture();sw.is80Store = on;MEMMapLow();break;
        case 1: sw.isAuxRead = on;MEMMapLow();break;
        case 2: sw.isAuxWrite = on;MEMMapLow();break;
        case 3: sw.isInternal = on;MEMMapCard();break;
        case 4: sw.isAuxZero = on;MEMMapZero();MEMMapCard();break;
        case 5: sw.isSlot3 = on;MEMMapCard();break;
        case 6: if (sw.is80Columns != on) { MCHChangePicture();sw.is80Columns = on; } break;
        case 7: if (sw.isAlternate != on) { MCHChangePicture();sw.isAlternate = on; } break;
    }
}

void KEEPINRAM(IOWrite)(int reg,uint8_t d) {
    if (reg < 0x10) { _Switch(reg);return; }
    if (reg < 0x20) { ADBClearKey(&iigs.adb);IOCheck();return; }
    if ((reg >= 0x50 && reg < 0x60) || (reg >= 0x80 && reg < 0x90)) { _Touch(reg,true);return; }
    if (reg >= 0xE0 && reg < 0xF0) { DSKWrite(reg & 15,d,MCHNow());return; }
    if (reg >= 0xF0) { HRDWrite(reg & 15,d);return; }
    switch (reg) {
        case 0x21: sw.mono = d & 0x80;break;
        case 0x22: if (sw.colours != d) { MCHChangePicture();sw.colours = d; } break;
        case 0x23: sw.vgc = (sw.vgc & 0xF0) | (d & 0x07);_CheckVGC();break;
        case 0x24: case 0x26: case 0x27: ADBWrite(&iigs.adb,reg,d);IOCheck();break;
        case 0x29: MCHChangePicture();sw.newVideo = d;break;
        case 0x2B: sw.language = d;break;
        case 0x2D: sw.slots = d;MEMMapCard();break;
        case 0x30: SNDSpeaker();break;
        case 0x31: sw.diskReg = d & 0xC0;DSKSelect(d);break;
        case 0x32:
            if (!(d & 0x40)) sw.vgc &= ~VGC_SECOND;
            if (!(d & 0x20)) sw.vgc &= ~VGC_LINE;
            _CheckVGC();
            break;
        case 0x33: RTCSetData(&iigs.rtc,d);break;
        case 0x34: sw.border = d & 0x7F;RTCControl(&iigs.rtc,d);break;              // (It has moved the byte already.)
        case 0x35: if (sw.shadow != d) { sw.shadow = d;MEMMapAll(); } break;
        case 0x36: {
            const uint8_t was = sw.speed;
            sw.speed = d;MCHChooseSpeed();
            if ((was ^ d) & SPEED_ALL_BANKS) MEMMapAll();
            break;
        }
        case 0x37: sw.dma = d;break;
        case 0x38: case 0x39: SCCWriteControl(&iigs.scc,(reg & 1) ? 0 : 1,d);IOCheck();break;
        case 0x3A: case 0x3B: SCCWriteData(&iigs.scc,(reg & 1) ? 0 : 1,d);IOCheck();break;
        case 0x3C: case 0x3D: case 0x3E: case 0x3F: SNDWriteReg(reg,d);break;
        case 0x41: sw.interrupts = d & 0x1F;_CheckMega();break;                  // (What has happened stays until $C047.)
        case 0x47: sw.happened = 0;_CheckMega();break;
        case 0x68: _SetState(d);break;
        case 0x70: _Touch(reg,true);break;
    }
}

void IOReset(void) {
    const uint8_t border = sw.border,language = sw.language,colours = sw.colours,wasOn = sw.speed & SPEED_ON_BEFORE;
    memset(&sw,0,sizeof(sw));
    sw.isText = true;sw.isCardROM = true;sw.isCardWrite = true;sw.isBank2 = true;
    sw.border = border & 0x0F;sw.language = language;sw.colours = colours;
    sw.speed = SPEED_FAST | wasOn;sw.newVideo = VIDEO_BANKS;
    memset(paddleAt,0,sizeof(paddleAt));
    mchIsMotorOn = false;quarter = 0;
    c816.irq = 0;
}

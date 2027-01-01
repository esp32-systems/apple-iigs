// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      iigs_machine.c
//      Purpose :   The Apple IIgs : its chips joined together, and a frame of it
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A line is 65 cycles of the slow half : 25 with no picture, and then 40, each of which fetches a column. In super hi-res its
//      colours and what sort of line it is are fetched before the picture starts, so that is when a copy is taken of all of it. In the
//      old modes the columns are fetched up to now whenever a switch that the picture uses is changed.
//

#include <string.h>
#include <stdlib.h>
#include <time.h>
#include "iigs_local.h"
#ifdef CPU_DEBUGGER
#include "c816_debugger.h"
#endif
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define BLANK           (25)                                                        // Cycles before the picture
#define SUPER_AT        (27 * MCH_SLOW)
#define FLASH_FRAMES    (16)
#define MIXED_LINE      (160)
#define AUX             (0x10000)
#define LINE_CONTROL    (0x19D00)                                                   // In the slow memory : $E19D00
#define PALETTES        (0x19E00)
#define SUPER_PIXELS    (0x12000)
#define TURBO_MOST      (MCH_FAST)                                                  // How many times as quick

IIGS iigs;
int mchLine = 0;
static VIDROW row;
static bool isDrawing = false;
static int drawn = 0;                                                               // Columns of this line so far
static uint32_t frame = 0;
static ROMFILE roms[MCH_ROMS];
static int nextModel = MODEL_ROM03,nextMemory = 1280,memory = 0;
static bool isTurbo = false;
static int turboRate = 1;

int MCHGetLine(void) { return mchLine; }

// *******************************************************************************************
//
//                                         The picture
//
// *******************************************************************************************

static uint8_t KEEPINRAM(_Kind)(void) {
    if (sw.isText || (sw.isMixed && mchLine >= MIXED_LINE))
        return (sw.is80Columns ? PIC_TEXT80 : PIC_TEXT40) | (sw.isAlternate ? PIC_ALTERNATE : (frame & FLASH_FRAMES) ? PIC_FLASHED : 0);
    const bool isDouble = sw.is80Columns && sw.isDouble;
    return sw.isHires ? (isDouble ? PIC_DHIRES : PIC_HIRES) : isDouble ? PIC_DLORES : PIC_LORES;
}

/**
 * @brief      Fetch this line's columns up to now.
 */
static void KEEPINRAM(_DrawTo)(int64_t t) {
    int to = (int)((t - mchLineAt) / MCH_SLOW) - BLANK;
    if (to > PIC_COLUMNS) to = PIC_COLUMNS;
    if (drawn >= to) return;
    const uint8_t kind = _Kind();
    const int page = (sw.isPage2 && !sw.is80Store) ? 1 : 0,along = ((mchLine >> 3) & 7) * 0x80 + (mchLine >> 6) * PIC_COLUMNS;
    const int a = ((kind & PIC_KIND) >= PIC_HIRES) ? 0x2000 + page * 0x2000 + (mchLine & 7) * 0x400 + along : 0x400 + page * 0x400 + along;
    const uint8_t *from = memSlow + a;
    PICLINE *l = &row.u.apple;
    for (;drawn < to;drawn++) { l->kind[drawn] = kind;l->main[drawn] = from[drawn];l->aux[drawn] = from[drawn + AUX]; }
    row.text = sw.colours;row.border = sw.border & 15;row.isMono = (sw.newVideo & VIDEO_MONO) || sw.mono;
}

void KEEPINRAM(MCHChangePicture)(void) { if (isDrawing && row.kind == VID_APPLE) _DrawTo(MCHNow()); }

/**
 * @brief      The border's rows, above and below, are shown with the lines that are near them.
 */
static void KEEPINRAM(_Border)(int at) {
    row.kind = VID_BORDER;row.row = at;row.border = sw.border & 15;
    VIDRow(&row);
}

static void KEEPINRAM(_Line)(bool draw) {
    const int64_t end = mchLineAt + MCH_LINE;
    const bool isPicture = draw && mchLine < VID_LINES;
    if (mchLine < VID_LINES && (sw.newVideo & VIDEO_SUPER)) {                       // It stops there if it isn't drawn too, or drawing would
        MCHRunTo(mchLineAt + SUPER_AT);                                             // change when things happen.
        if (isPicture && (sw.newVideo & VIDEO_SUPER)) {
            row.kind = VID_SUPER;row.row = mchLine + VID_ABOVE;row.border = sw.border & 15;row.scb = memSlow[LINE_CONTROL + mchLine];row.isMono = sw.mono;
            memcpy(row.u.super.palette,memSlow + PALETTES + (row.scb & 15) * 32,32);
            memcpy(row.u.super.pixels,memSlow + SUPER_PIXELS + mchLine * 160,160);
            VIDRow(&row);
            MCHRunTo(end);
            return;
        }
    }
    if (isPicture && mchLine < PIC_LINES) {
        row.kind = VID_APPLE;row.row = mchLine + VID_ABOVE;row.scb = 0;row.u.apple.line = mchLine;
        isDrawing = true;drawn = 0;
        MCHRunTo(end);
        _DrawTo(end);
        isDrawing = false;
        VIDRow(&row);
        return;
    }
    MCHRunTo(end);
    if (!draw) return;
    if (mchLine >= PIC_LINES && mchLine < VID_ROWS - VID_ABOVE) _Border(mchLine + VID_ABOVE);
    else if (mchLine >= MCH_LINES - VID_ABOVE) _Border(mchLine - (MCH_LINES - VID_ABOVE));
}

/**
 * @brief      Run a frame.
 *
 * @param[in]  draw  Show it
 */
void KEEPINRAM(MCHRunFrame)(bool draw) {
    KEYUpdate();DSKUpdate();IOUpdate();
    for (mchLine = 0;mchLine < MCH_LINES;mchLine++) {
        if (mchLine == PIC_LINES) IOSetVBL();
        _Line(draw);
        IOEndLine(mchLine);
        mchLineAt += MCH_LINE;
        MCHStretch();
    }
    mchLine = 0;frame++;
    VIDEndFrame();
}

// *******************************************************************************************
//
//                                       What it is
//
// *******************************************************************************************

static const struct { const char *name;int8_t needs[3];int least; } models[MODELS] = {
    { "ROM 01",{ ROM_01,ROM_CHARACTERS,-1 },256 },{ "ROM 03",{ ROM_03_FC,ROM_03_FE,ROM_CHARACTERS },1024 }
};

void MCHSetModel(int model) { nextModel = model; }
int MCHGetModel(void) { return nextModel; }
const char *MCHModelName(int model) { return models[model].name; }

void MCHSetMemory(int kilobytes) { nextMemory = (kilobytes < 256) ? 256 : (kilobytes > 8192) ? 8192 : kilobytes / 256 * 256; }
int MCHGetMemory(void) { return (nextMemory < models[nextModel].least) ? models[nextModel].least : nextMemory; }

const char *MCHMissingROMs(int model) {
    static char names[80];
    names[0] = '\0';
    for (int i = 0;i < 3;i++) {
        const int n = models[model].needs[i];
        if (n < 0 || ROMTryAgain(MCH_PATH,&roms[n])) continue;
        const int length = strlen(names);
        snprintf(names + length,sizeof(names) - length,"%s%s",length ? ", " : "",roms[n].name);
    }
    return names;
}

void MCHSetROMs(const ROMFILE *files) { memcpy(roms,files,sizeof(roms)); }

void MCHSetTurbo(int on) { isTurbo = on != 0;turboRate = 1;MCHSetUnit(MCH_FAST); }
int MCHGetTurbo(void) { return isTurbo; }

/**
 * @brief      After a frame : change turbo's speed for what is left of the time.
 *
 * @param[in]  taken  What it took, in microseconds
 * @param[in]  most   What it should
 */
void MCHAdjustTurbo(int taken,int most) {
    if (!isTurbo || taken <= 0) return;
    int better = turboRate * most / taken;
    if (better > turboRate + 1) better = turboRate + 1;                             // Slowly up, but straight down.
    turboRate = (better < 1) ? 1 : (better > TURBO_MOST) ? TURBO_MOST : better;
    MCHSetUnit(MCH_FAST / turboRate);
}

// *******************************************************************************************
//
//                                 The battery's memory, and the time
//
// *******************************************************************************************

#ifdef RUNTIME
#define DIRECTORY       ""
#else
#define DIRECTORY       "/software/apple-iigs"
#endif
#define SAVE_AFTER      (120)                                                       // Frames

#define TOO_FAR         (2)                                                         // Seconds

static uint32_t _RealSeconds(void) {                                                // Local time, from the start of 1904
    const time_t now = time(NULL);
    struct tm t;
    t = *localtime(&now);
    int year = t.tm_year + 1900,days = t.tm_yday + (year - 1904) * 365 + (year - 1901) / 4;
    return (uint32_t)days * 86400 + t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec;
}

/**
 * @brief      Its clock goes with its own time, or a program that waits for a second would find it slow when it is run faster. It is put
 *             right if it is behind, or if it's too far in front at the normal speed.
 */
static uint32_t _Seconds(void) {
    static uint32_t start = 0;
    static int64_t startAt = 0;
    const uint32_t real = _RealSeconds(),is = start + (uint32_t)((MCHNow() - startAt) / MCH_CLOCK);
    if (start != 0 && is + TOO_FAR >= real && (is <= real + TOO_FAR || MCHIsFlatOut() || MCHGetSpeed() != 1)) return is;
    start = real;startAt = MCHNow();
    return real;
}

static void _BatteryName(char *name,int size) { snprintf(name,size,"%s/battery%s.ram",DIRECTORY,(iigs.model == MODEL_ROM03) ? "03" : "01"); }

static void _LoadBattery(void) {
    char name[48];
    _BatteryName(name,sizeof(name));
    memset(iigs.rtc.memory,0,RTC_MEMORY);iigs.rtc.isChanged = false;
    const int32_t h = STGIsAvailable() ? FSOpenMode(name,FSMODE_READ) : -1;
    if (h < 0) return;                                                              // (Its sum is then wrong, so the ROM sets it all up.)
    FSRead(h,iigs.rtc.memory,RTC_MEMORY);FSClose(h);
}

void MCHSaveBattery(void) {
    if (!iigs.rtc.isChanged || !STGIsAvailable()) return;
    char name[48];
    iigs.rtc.isChanged = false;
    if (DIRECTORY[0] != '\0') FSCreateDirectory("/software"),FSCreateDirectory(DIRECTORY);
    _BatteryName(name,sizeof(name));
    const int32_t h = FSOpenMode(name,FSMODE_WRITE | FSMODE_CREATE);
    if (h < 0) return;
    FSWrite(h,iigs.rtc.memory,RTC_MEMORY);FSClose(h);
}

#define SERIAL_CLOCK    (3686400)

/**
 * @brief      Set the board's serial port as the modem's is.
 */
static void _SetSerial(void) {
    static int was = -1;
    int bits,parity;
    int rate = SCCGetFormat(&iigs.scc,1,SERIAL_CLOCK,&bits,&parity);
    if (rate < 50 || bits < 7) { rate = 9600;bits = 8;parity = 0; }                 // It hasn't been set up yet.
    const int is = rate * 64 + bits * 4 + parity;
    if (is != was) { was = is;COMUartSetup(rate,bits,parity); }
}

void IOUpdate(void) {
    static int waited = 0;
    waited = iigs.rtc.isChanged ? waited + 1 : 0;
    if (waited >= SAVE_AFTER) { MCHSaveBattery();waited = 0; }
    const bool isOn = D2IsTurning(&iigs.disk,MCHNow() / MCH_SLOW);
    if (isOn != mchIsMotorOn) { mchIsMotorOn = isOn;MCHChooseSpeed(); }
    _SetSerial();
    for (int d;SCCHasRoom(&iigs.scc,1) && (d = COMUartRead()) >= 0;) SCCReceive(&iigs.scc,1,d);
    IOCheck();
}

static void _Send(int channel,uint8_t d) { if (channel == 1) COMUartWrite(d); }     // (The printer's goes nowhere.)

// *******************************************************************************************
//
//                                         Starting
//
// *******************************************************************************************

/**
 * @brief      Control-Reset. Memory is as it was.
 */
void MCHPressReset(void) {
    DSKReset();
    IOReset();
    ADBReset(&iigs.adb);SCCReset(&iigs.scc);SNDReset();
    MEMMapAll();MCHChooseSpeed();
    C816ResetState(&c816,MEMPeek(0xFFFC) | (MEMPeek(0xFFFD) << 8));
    c816.moved = true;
}

void MCHReset(void) {
    MCHSaveBattery();DSKFlush();
    iigs.model = nextModel;memory = MCHGetMemory();
    uint8_t *banks[4] = { NULL,NULL,NULL,NULL };                                    // $FC to $FF. In each file, the one that goes higher can be first
    if (iigs.model == MODEL_ROM03) {
        banks[0] = roms[ROM_03_FC].data;banks[1] = banks[0] + 0x10000;
        banks[3] = roms[ROM_03_FE].data;banks[2] = banks[3] + 0x10000;
    } else { banks[2] = roms[ROM_01].data;banks[3] = banks[2] + 0x10000; }
    MEMReset(iigs.model,memory,banks);
    const int micro = (iigs.model == MODEL_ROM03) ? ROM_03_ADB : ROM_01_ADB;
    iigs.adb.version = (iigs.model == MODEL_ROM03) ? 6 : 5;iigs.adb.rom = roms[micro].data;iigs.adb.romSize = roms[micro].size;
    memset(iigs.es.memory,0,ES_MEMORY);memset(iigs.adb.memory,0,sizeof(iigs.adb.memory));
    _LoadBattery();RTCReset(&iigs.rtc);
    PICSetCharacters(roms[ROM_CHARACTERS].data,PIC_ROM_IIGS);
    memset(&sw,0,sizeof(sw));
    sw.speed = SPEED_ON_BEFORE;sw.colours = 0xF6;sw.border = 6;
    MCHPressReset();
    sw.speed &= (iigs.model == MODEL_ROM03) ? 0xFF : ~SPEED_ON_BEFORE;
    VIDRedraw();
}

bool MCHTakeMemory(void) { return MEMTakeMemory(); }

static void *_Allocate(int size) {
    #ifdef RUNTIME
    return calloc(1,size);
    #else
    return heap_caps_calloc(1,size,MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    #endif
}

#ifdef CPU_DEBUGGER
static void _DebugInfo(int item,char *buffer) {                                     // Two each
    static const char *const names[] = { "LIN","SHD","SPD","STA","IRQ","VID","VGC","DSK","DOC","TRK" };
    const int values[] = { mchLine,sw.shadow,sw.speed,IOPeek(0x68),c816.irq,sw.newVideo,sw.vgc,sw.diskReg,iigs.es.enabled,iigs.iwm.drive[iigs.iwm.selected].cylinder };
    if (item < 5) sprintf(buffer,"%s\t%02X\t%s\t%02X",names[item],values[item],names[item + 5],values[item + 5]); else strcpy(buffer,"\t\t\t");
}
static uint8_t _DebugSlow(uint32_t a) { return memSlow[a & 0x1FFFF]; }
static uint8_t _DebugSound(uint32_t a) { return iigs.es.memory[a & 0xFFFF]; }
#endif

bool MCHInitialise(void) {
    #ifdef CPU_DEBUGGER
    static const DBGMEMORY others[] = { { "Slow",_DebugSlow,0x20000 },{ "Sound",_DebugSound,0x10000 } };
    DBGSetMachine(MEMPeek,_DebugInfo,MCHPressReset,MCHClock);
    DBGSetMemories(others,2);
    #endif
    iigs.rtc.seconds = _Seconds;iigs.scc.send = _Send;
    iigs.es.memory = _Allocate(ES_MEMORY);
    PICSetMonitor(PIC_COLOUR);
    return MEMInitialise() && iigs.es.memory != NULL && IWMInitialise(&iigs.iwm,_Allocate) && DSKInitialise() && VIDInitialise();
}

int MCHGetSwitches(uint8_t *to) {
    const uint8_t is[] = { sw.is80Store,sw.isAuxRead,sw.isAuxWrite,sw.isInternal,sw.isAuxZero,sw.isSlot3,sw.is80Columns,sw.isAlternate,sw.isText,
        sw.isMixed,sw.isPage2,sw.isHires,sw.isDouble,!sw.isCardROM,sw.isCardWrite,sw.isBank2,
        sw.shadow,sw.speed,sw.newVideo,sw.slots,sw.colours,sw.border,sw.vgc,sw.interrupts,sw.happened,sw.diskReg,c816.irq,mchLine & 0xFF,mchLine >> 8 };
    memcpy(to,is,sizeof(is));
    return sizeof(is);
}

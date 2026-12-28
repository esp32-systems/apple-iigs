// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      iigs_module.h
//      Purpose :   The Apple IIgs : its memory, its chips joined together, running it, and what goes in it
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "common_module.h"
#include "cpu65816.h"
#include "roms_module.h"
#include "storage_module.h"
#include "a2video_module.h"
#include "disk2_module.h"
#include "iwm_module.h"
#include "es5503_module.h"
#include "adb_module.h"
#include "rtc_module.h"
#include "scc8530_module.h"

//
//      Time is in halves of the 14.318MHz clock that everything comes from. The Mega II's side, which is an Apple IIe, runs at 1.02MHz : a
//      cycle is 28 of them, but the 65th of each line has 4 more. The processor's own are about 2.6MHz (the memory's refresh is in that).
//
#define MCH_CLOCK       (28636360)
#define MCH_SLOW        (28)
#define MCH_FAST        (11)
#define MCH_LINE        (65 * MCH_SLOW + 4)
#define MCH_LINES       (262)                                                       // 59.92 frames a second
#define MCH_FRAME       (MCH_LINE * MCH_LINES)
#define MCH_FRAME_US    ((int)((int64_t)MCH_FRAME * 1000000 / MCH_CLOCK))
#define MCH_SOUND_RATE  (44744)                                                     // Samples a second : one each 640
#define MCH_MAX_SPEED   (16)
#define MCH_PATH        "apple-iigs"                                                // The directory of its ROMs

#define VID_LINES       (200)                                                       // Of super hi-res. The other modes have 192
#define VID_ABOVE       (20)                                                        // Lines of border shown above
#define VID_ROWS        (240)                                                       // and all that are shown

enum { MODEL_ROM01,MODEL_ROM03,MODELS };
enum { ROM_03_FC,ROM_03_FE,ROM_01,ROM_CHARACTERS,ROM_03_ADB,ROM_01_ADB,MCH_ROMS };  // In main.c's order

typedef struct {
    uint64_t cycles,busy;                                                           // Time run for, and microseconds it took
    uint32_t frames,drawn;
    int outOfStep;                                                                  // With the display, in microseconds. -1 : it isn't being kept in step
} MCHSTATISTICS;

extern C816STATE c816;
//
//      Memory (iigs_memory.c)
//
uint8_t MEMPeek(uint32_t a);                                                        // What the processor sees, without touching any chip
void MEMPoke(uint32_t a,uint8_t d);
uint8_t *MEMSlow(void);                                                             // The Mega II's 128K : $E0 and $E1
uint8_t *MEMFast(uint32_t *size);                                                   // The rest
//
//      The machine (iigs_machine.c)
//
typedef struct {
    int model;                                                                      // What it is now. MCHGetModel() is what it will be
    DISK2 disk;                                                                     // Slot 6
    IWM iwm;                                                                        // Slot 5's drives, and the chip for both
    ES5503 es;
    ADB adb;
    RTC rtc;
    SCC scc;
} IIGS;
extern IIGS iigs;

bool MCHTakeMemory(void);                                                           // First of all : what should be in the board's internal memory
bool MCHInitialise(void);
void MCHSetROMs(const ROMFILE *roms);
const char *MCHMissingROMs(int model);                                              // Their names, or ""
void MCHReset(void);                                                                // Turn it off and on
void MCHPressReset(void);                                                           // Control-Reset, with whatever else is held
void MCHRunFrame(bool draw);
int64_t MCHClock(void);
int MCHGetLine(void);
void MCHSetModel(int model);
int MCHGetModel(void);
const char *MCHModelName(int model);
void MCHSetMemory(int kilobytes);                                                   // 256 to 8192. From the next reset
int MCHGetMemory(void);
void MCHSetTurbo(int on);                                                           // The processor as quick as there is time for, as with an accelerator
int MCHGetTurbo(void);
void MCHAdjustTurbo(int taken,int most);
void MCHSetPaddle(int n,int value);                                                 // 0 to 3, 0 to 255
void MCHSetButton(int n,bool isDown);                                               // 0 to 2
int MCHGetSwitches(uint8_t *to);                                                    // For control.py. How many
//
//      Running (iigs_run.c)
//
bool MCHUpdate(void);                                                               // Run a frame, if it is time for one
void MCHPause(bool on);
bool MCHIsPaused(void);
void MCHRunFrames(uint32_t frames);
uint32_t MCHFramesLeft(void);
void MCHDrawNextFrame(void);
void MCHSetSpeed(int times);                                                        // 0 is flat out
int MCHGetSpeed(void);
void MCHSetFastDisk(int on);                                                        // Flat out while a disk is being read
int SNDGetStereo(void);                                                             // Off, both sides get all of it, as without a card
void SNDSetStereo(int on);
int MCHGetFastDisk(void);
bool MCHIsFlatOut(void);
MCHSTATISTICS *MCHGetStatistics(void);
//
//      The picture (iigs_video.c)
//
enum { VID_BORDER,VID_APPLE,VID_SUPER };
typedef struct {
    int16_t row;                                                                    // 0 to VID_ROWS - 1
    uint8_t kind,border,text;                                                       // text : its colour, and what is behind it, as in $C022
    uint8_t scb;                                                                    // In super hi-res, how the line is
    bool isMono;                                                                    // (560 dots, in black and white)
    union {
        PICLINE apple;
        struct { uint8_t palette[32],pixels[160]; } super;
    } u;
} VIDROW;

bool VIDInitialise(void);
bool VIDReady(void);                                                                // Enough of the last frame is drawn for another
void VIDRow(const VIDROW *r);
void VIDEndFrame(void);
void VIDFlush(void);
void VIDRedraw(void);
void VIDSetShape(int shape);                                                        // 0 : 960 x 600, 1 : 1280 x 600
int VIDGetShape(void);
//
//      The keyboard, mouse and joysticks (iigs_keyboard.c)
//
void KEYPressed(uint8_t code,uint8_t modifiers,bool isDown);                        // From the keyboard's task
void KEYUpdate(void);                                                               // Each frame
void KEYType(const char *text);
bool KEYIsTyping(void);
int KEYGetUK(void);
void KEYSetUK(int on);
int KEYGetArrowStick(void);
void KEYSetArrowStick(int on);
void KEYHoldStick(int n,int bits);                                                  // 1 up, 2 down, 4 left, 8 right, 16 and 32 its buttons
void KEYMoveMouse(int dx,int dy,int buttons);                                       // control.py's
void KEYHold(int which);                                                            // 1 Command, 2 Option : held for a second
//
//      Disks (iigs_disk.c). 0 and 1 are slot 5's 3.5 inch drives, and 2 and 3 slot 6's 5.25 inch ones. 4 on are the hard disks (iigs_hard.c)
//
#define DSK_LARGE       (0)
#define DSK_SMALL       (2)
#define DSK_DRIVES      (4)
#define HRD_DRIVES      (4)
#define ALL_DRIVES      (DSK_DRIVES + HRD_DRIVES)

typedef struct { int kind,at,size;bool isProtected; } DSKFILE;                      // What an image is : its order, where it starts, and how long
enum { DSKFILE_DOS,DSKFILE_PRODOS,DSKFILE_NIBBLES,DSKFILE_UNKNOWN };
bool DSKReadHeader(DSKFILE *f,const uint8_t *data,int size);                        // Is there a header ?

bool MCHInsert(int drive,const char *name);                                         // Any drive. "" : take it out
const char *MCHWhere(int drive);
int MCHStart(const char *name);                                                     // In the first drive that takes one that size : which, or -1
int MCHStartData(const char *name,const uint8_t *data,int size);
bool MCHCreate(int drive,const char *name);                                         // An empty one, for that drive
bool DSKInitialise(void);
void DSKUpdate(void);                                                               // Each frame : save what has changed
void DSKFlush(void);
bool DSKIsBusy(void);                                                               // One is being read or written
//
//      The sound (iigs_sound.c)
//
bool AUDInitialise(int sampleRate);
void AUDFill(int16_t *stereo,int frames);
int AUDTake(int16_t *stereo,int most);                                              // For -samples
//
//      What is remembered (iigs_machine.c) : the battery's memory is a file for each model
//
void MCHSaveBattery(void);

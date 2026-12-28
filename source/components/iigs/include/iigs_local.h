// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      iigs_local.h
//      Purpose :   The Apple IIgs : what its own files share
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include "iigs_module.h"

#define PAGES           (256)                                                       // Of 256 bytes, in a bank
#define SLOW_SIZE       (0x20000)

typedef struct {                                                                    // Its switches
    bool is80Store,isAuxRead,isAuxWrite,isAuxZero,isInternal,isSlot3,is80Columns,isAlternate;
    bool isText,isMixed,isPage2,isHires,isDouble;
    bool isCardROM,isCardWrite,isBank2,isNearlyWrite;                               // The "language card"
    uint8_t shadow,speed,newVideo,slots,colours,border,language,mono;               // $C035 $C036 $C029 $C02D $C022 $C034 $C02B $C021
    uint8_t vgc,interrupts,happened,diskReg,dma;                                    // $C023 $C041 $C046 $C031 $C037
    uint8_t soundControl;                                                           // $C03C
} SWITCHES;
extern SWITCHES sw;

enum { SHADOW_TEXT = 1,SHADOW_HIRES1 = 2,SHADOW_HIRES2 = 4,SHADOW_SUPER = 8,SHADOW_AUX_HIRES = 16,SHADOW_TEXT2 = 32,SHADOW_IO = 64 }; // 1 : don't
enum { SPEED_FAST = 0x80,SPEED_ALL_BANKS = 0x10,SPEED_ON_BEFORE = 0x40 };
enum { VIDEO_SUPER = 0x80,VIDEO_MONO = 0x20,VIDEO_BANKS = 1 };
enum { IRQ_VGC = 1,IRQ_MEGA = 2,IRQ_SOUND = 4,IRQ_SERIAL = 8,IRQ_ADB = 16 };        // In c816.irq
//
//      Memory
//
extern uint8_t *memSlow;
bool MEMTakeMemory(void);
bool MEMInitialise(void);
bool MEMReset(int model,int kilobytes,uint8_t *const *roms);                        // roms : its banks, $FC to $FF. false : there isn't so much
void MEMMapZero(void);                                                              // These switches have changed : where bank 0's first pages are,
void MEMMapLow(void);                                                               // its $0200 to $BFFF,
void MEMMapCard(void);                                                              // and $C000 to $FFFF in the four special banks
void MEMMapAll(void);
void MEMSetHard(const uint8_t *rom);                                                // Slot 7's page of ROM, or NULL
uint8_t MEMCodeByte(int reg);                                                       // $C071 to $C07F
//
//      Time
//
int64_t MCHNow(void);                                                               // To the cycle, while the processor uses something
void MCHRunTo(int64_t t);
void MCHStretch(void);
void MCHStopBy(int64_t t);                                                          // Something is now to happen then, which may be sooner than it is being run to
void MCHChooseSpeed(void);                                                          // After $C036, or a disk's motor
void MCHSetUnit(int fast);                                                          // How long a quick cycle is : MCH_FAST, or less for turbo
void MCHInterrupt(int which,bool on);
extern int64_t mchLineAt;                                                           // When this line began
extern int mchLine;
extern bool mchIsMotorOn;                                                           // A 5.25 inch drive's
//
//      What is at $C0xx (iigs_io.c)
//
uint8_t IORead(int reg);
void IOWrite(int reg,uint8_t d);
uint8_t IOPeek(int reg);
void IOReset(void);
void IOSetVBL(void);                                                                // The picture is finished
void IOEndLine(int line);
void IOCheck(void);                                                                 // The ADB's and serial chips' interrupts
void IOUpdate(void);                                                                // Each frame
void MCHChangePicture(void);                                                        // A switch that the picture uses is about to change
//
//      Disks
//
uint8_t DSKRead(int reg,int64_t now);
void DSKWrite(int reg,uint8_t d,int64_t now);
void DSKSelect(uint8_t d);                                                          // $C031
void DSKReset(void);
extern const uint8_t hrdROM[256];
uint8_t HRDRead(int reg);                                                           // $C0F0 to $C0FF
void HRDWrite(int reg,uint8_t d);
bool HRDInsert(int drive,const char *name);
bool HRDInsertData(int drive,const char *name,const uint8_t *data,int size);
const char *HRDWhere(int drive);
bool HRDIsIn(void);
bool HRDCreate(const char *name);
bool HRDIsBusy(void);
void HRDUpdate(void);
void HRDFlush(void);
//
//      Sound
//
uint8_t SNDReadReg(int reg);                                                        // $C03C to $C03F
void SNDWriteReg(int reg,uint8_t d);
void SNDSpeaker(void);
void SNDRunTo(int64_t t);                                                           // Make what there is up to then
int64_t SNDNext(void);                                                              // When it should next be
void SNDReset(void);

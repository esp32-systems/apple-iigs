// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      iwm_module.h
//      Purpose :   The IWM disk controller, and two 3.5 inch drives
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>

#define IWM_CLOCK       (28636360)                                                  // The time that it is given is in these, each second
#define IWM_DRIVES      (2)
#define IWM_SIZE        (819200)                                                    // 800K : 80 tracks, two sides, 12 to 8 sectors of 512 bytes
#define IWM_BLOCK       (512)
#define IWM_BLOCKS      (IWM_SIZE / IWM_BLOCK)
#define IWM_CYLINDERS   (80)
#define IWM_TRACK_SIZE  (9600)                                                      // The most bytes round one, as they are on the disk

typedef struct {
    uint8_t *data;                                                                  // IWM_SIZE bytes, in ProDOS's order. NULL : no disk
    bool isProtected;
    bool isChanged[IWM_CYLINDERS];                                                  // Written to, since the machine last looked
    int cylinder;
    bool goesOut,isTurning,isSwapped;                                               // The way it will step ; it has another disk in it
    bool wantsEject;                                                                // The program has put it out
    uint8_t *side[2];                                                               // The two sides here, as they are on the disk
    bool isMade[2],isWritten[2];
    int size,at;                                                                    // Bytes round it, and the one going past
    int64_t began;                                                                  // when that began to,
    bool isRead;                                                                    // and whether it has been read
} SONY;

typedef struct {
    uint8_t phases;                                                                 // Its four lines out : CA0, CA1, CA2 and LSTRB
    bool isOn,q6,q7;
    int selected;
    uint8_t mode;
    bool isHead;                                                                    // $C031's bit 7 : SEL, which is also the head
    bool isFast;                                                                    // The next byte is there as soon as it is asked for
    int64_t written;                                                                // When a byte was last written
    SONY drive[IWM_DRIVES];
} IWM;

bool IWMInitialise(IWM *w,void *(*allocate)(int size));                             // false : there isn't the memory
void IWMReset(IWM *w);
void IWMSwitch(IWM *w,int reg);                                                     // $C0E0-F moves a switch, whichever disk drive is selected
uint8_t IWMRead(IWM *w,int reg,int64_t now);                                        // Then what a 3.5 inch drive says
void IWMWrite(IWM *w,int reg,uint8_t d,int64_t now);
void IWMInsert(IWM *w,int drive,uint8_t *data,bool isProtected);                    // It is the machine's memory. NULL : take it out
void IWMFlush(IWM *w);                                                              // Put what was written in data
bool IWMIsTurning(const IWM *w);
int GCRSectors(int cylinder);                                                       // On each of a cylinder's two tracks,
int GCRFirst(int cylinder,int side);                                                // and the first block of one

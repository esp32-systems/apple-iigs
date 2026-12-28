// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      iwm.c
//      Purpose :   The IWM disk controller, and two 3.5 inch drives
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The IWM is a Disk II's controller in one chip, with a few more registers. Its 16 addresses are 8 switches, off and on : the four
//      phases, the motor, the drive, Q6 and Q7. What is read, and where a write goes, is by the last two and the motor :
//
//          Q6 0, Q7 0      Read    The byte from the disk, once its top bit is set
//          Q6 1, Q7 0      Read    Status : the drive's answer (bit 7), if a drive is on (5), and the mode
//          Q6 0, Q7 1      Read    Whether it can take another byte (7), and has been in time for them (6)
//          Q6 1, Q7 1      Write   The mode if the motor is off, or a byte for the disk
//
//      A 3.5 inch drive isn't moved by its phases. They, and SEL ($C031), choose one of 16 questions or commands. A command is done
//      when LSTRB (phase 3) goes on. The disk is as fast as a real one, a byte each 16 microseconds, or it can be "fast" : a byte is there
//      whenever one is wanted.
//
//      The two sides of the track that the head is over are made from the sectors when they are first read. What is written goes on those,
//      and the sectors are got back from them before the head moves.
//

#include <string.h>
#include "common_module.h"
#include "iwm_module_local.h"

#define BYTE_TIME       (458)                                                       // 16 microseconds

bool IWMInitialise(IWM *w,void *(*allocate)(int size)) {
    memset(w,0,sizeof(*w));
    for (int i = 0;i < IWM_DRIVES * 2;i++) {
        uint8_t *p = allocate(IWM_TRACK_SIZE);
        if (p == NULL) return false;
        w->drive[i >> 1].side[i & 1] = p;
    }
    return true;
}

void IWMReset(IWM *w) {
    w->phases = 0;w->isOn = w->q6 = w->q7 = w->isHead = false;w->selected = 0;w->mode = 0;w->written = 0;
    for (int i = 0;i < IWM_DRIVES;i++) w->drive[i].isTurning = false;
}

static void _FlushDrive(SONY *d) {
    for (int s = 0;s < 2;s++) {
        if (!d->isWritten[s]) continue;
        d->isWritten[s] = false;
        if (d->data == NULL) continue;
        GCRTake(d->data,d->side[s],d->size,d->cylinder,s);
        d->isChanged[d->cylinder] = true;
    }
}

void IWMFlush(IWM *w) { for (int i = 0;i < IWM_DRIVES;i++) _FlushDrive(&w->drive[i]); }

void IWMInsert(IWM *w,int drive,uint8_t *data,bool isProtected) {
    SONY *d = &w->drive[drive];
    d->data = data;d->isProtected = isProtected;d->isSwapped = true;d->wantsEject = false;
    d->isMade[0] = d->isMade[1] = d->isWritten[0] = d->isWritten[1] = false;
    memset(d->isChanged,0,sizeof(d->isChanged));
}

bool IWMIsTurning(const IWM *w) { return w->drive[0].isTurning || w->drive[1].isTurning; }

// *******************************************************************************************
//
//                                         The drive
//
// *******************************************************************************************

/**
 * @brief      A command : CA1, CA0 and SEL are which, and CA2 is its value.
 */
static void _Command(IWM *w,SONY *d) {
    const bool value = w->phases & 4;
    if (w->isHead) { if (!(w->phases & 3) && value) d->isSwapped = false;return; }
    switch (w->phases & 3) {
        case 0: d->goesOut = value;break;
        case 1: {
            if (value) break;
            const int to = d->cylinder + (d->goesOut ? -1 : 1);
            if (to < 0 || to >= IWM_CYLINDERS) break;
            _FlushDrive(d);
            d->cylinder = to;d->isMade[0] = d->isMade[1] = false;
            break;
        }
        case 2: d->isTurning = !value;if (value) _FlushDrive(d);break;
        case 3: if (value) { _FlushDrive(d);d->wantsEject = d->data != NULL;d->isTurning = false; } break;
    }
}

/**
 * @brief      A question : CA2, CA1, CA0 and SEL. Most are 0 for yes.
 */
static bool _Ask(const IWM *w,const SONY *d,int64_t now) {
    switch (((w->phases & 7) << 1) | (w->isHead ? 1 : 0)) {
        case 0x0: return d->goesOut;
        case 0x1: return d->data == NULL;                                           // Is there a disk ?
        case 0x2: return true;                                                      // Is it still stepping ?
        case 0x3: return !d->isProtected;
        case 0x4: return !d->isTurning;
        case 0x5: return d->cylinder != 0;                                          // At track 0 ?
        case 0x6: return d->isSwapped;
        case 0x7: return (now / (IWM_CLOCK / 1000)) & 1;                            // Its tachometer
        case 0x8: case 0x9: return true;                                            // (The head)
        case 0xA: return false;                                                     // 0 : it isn't a 1.4M one
        case 0xB: return false;
        case 0xC: return true;                                                      // Two sides
        case 0xD: return !(d->isTurning && d->data != NULL);                        // Ready ?
        case 0xE: return false;                                                     // There is a drive
        default: return false;
    }
}

/**
 * @return     What is on the side under the head, or NULL if there is no disk, or it is still.
 */
static uint8_t *_Side(IWM *w,SONY *d) {
    if (d->data == NULL || !d->isTurning) return NULL;
    const int s = w->isHead ? 1 : 0;
    if (!d->isMade[s]) {
        d->size = GCRMake(d->side[s],d->data,d->cylinder,s);d->isMade[s] = true;    // (Both are the same size.)
        if (d->at >= d->size) d->at = 0;
    }
    return d->side[s];
}

static void KEEPINRAM(_Turn)(const IWM *w,SONY *d,int64_t now) {
    if (w->isFast) { d->at = (d->at + 1 >= d->size) ? 0 : d->at + 1;d->isRead = false;d->began = now;return; }
    if (now < d->began) d->began = now;
    int64_t many = (now - d->began) / BYTE_TIME;
    if (many == 0) return;
    d->began += many * BYTE_TIME;d->isRead = false;
    d->at = (d->at + many) % d->size;
}

static uint8_t KEEPINRAM(_ReadByte)(IWM *w,int64_t now) {
    SONY *d = &w->drive[w->selected];
    const uint8_t *side = _Side(w,d);
    if (side == NULL) return (now >> 9) & 0x7F;
    _Turn(w,d,now);
    if (d->isRead) return side[d->at] >> 4;                                         // The next hasn't come yet.
    d->isRead = true;
    return side[d->at];
}

static void _WriteByte(IWM *w,uint8_t v,int64_t now) {
    SONY *d = &w->drive[w->selected];
    uint8_t *side = _Side(w,d);
    const bool isFirst = now - w->written > BYTE_TIME * 4;
    w->written = now;
    if (side == NULL || d->isProtected) return;
    if (isFirst) _Turn(w,d,now);
    d->at = (d->at + 1) % d->size;d->began = now;d->isRead = true;
    side[d->at] = v;d->isWritten[w->isHead ? 1 : 0] = true;
}

// *******************************************************************************************
//
//                                         The chip
//
// *******************************************************************************************

void KEEPINRAM(IWMSwitch)(IWM *w,int reg) {
    const bool on = reg & 1;
    switch ((reg >> 1) & 7) {
        case 0: case 1: case 2: case 3: {
            const int bit = 1 << ((reg >> 1) & 3);
            w->phases = on ? w->phases | bit : w->phases & ~bit;
            break;
        }
        case 4: w->isOn = on;break;
        case 5: w->selected = on;break;
        case 6: w->q6 = on;break;
        case 7: w->q7 = on;break;
    }
}

uint8_t KEEPINRAM(IWMRead)(IWM *w,int reg,int64_t now) {
    if ((reg & 15) == 7) _Command(w,&w->drive[w->selected]);
    if (reg & 1) return 0;
    if (!w->q6 && !w->q7) return w->isOn ? _ReadByte(w,now) : 0xFF;
    if (w->q6 && !w->q7) return (_Ask(w,&w->drive[w->selected],now) ? 0x80 : 0) | (w->isOn ? 0x20 : 0) | w->mode;
    if (w->q7 && !w->q6) return 0x3F | ((w->isFast || now - w->written >= BYTE_TIME) ? 0x80 : 0) | ((now - w->written < BYTE_TIME * 2) ? 0x40 : 0);
    return 0;
}

void KEEPINRAM(IWMWrite)(IWM *w,int reg,uint8_t d,int64_t now) {
    if ((reg & 15) == 7) _Command(w,&w->drive[w->selected]);
    if (!w->q6 || !w->q7 || !(reg & 1)) return;
    if (w->isOn) _WriteByte(w,d,now); else w->mode = d & 0x1F;
}

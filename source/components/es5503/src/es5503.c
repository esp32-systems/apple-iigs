// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      es5503.c
//      Purpose :   Ensoniq 5503, the Digital Oscillator Chip : 32 oscillators that play from 64K of memory
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Each oscillator has a number of 24 bits, and adds its frequency to it at each sample. Some of the top bits of that are where it
//      is in its table of 256 bytes to 32K. How many depends on the table's size and its "resolution". A byte is 1 to FF, and 80 is
//      silence. 0 stops it.
//
//      At the end of its table, or at a 0, it does what its mode says :
//
//          0       Free : go round again (but a 0 stops it)
//          1       Once : stop
//          2       Sync : an even one starts the one above it again, each time that it goes round. An odd one makes no sound :
//                  it is the volume of the one above it
//          3       Swap : stop, and start its partner, which is the other of an even and odd pair
//
//      and asks for an interrupt, if it may. They are made one at a time, for all of the samples wanted, as that is quickest. One that
//      starts another that was already done does the rest of that as well. With Sync it is a sample at a time.
//

#include <string.h>
#include "common_module.h"
#include "es5503_module.h"

#define HALTED          (1)                                                         // In control
#define MODE(c)         (((c) >> 1) & 3)
#define WANTS_INTERRUPT (8)
#define ON_LEFT         (0x10)                                                      // The lowest bit of its channel. An Apple's stereo cards use only that
#define SILENCE         (0x80)

enum { FREE,ONCE,SYNC,SWAP };

static inline int _Size(uint8_t size) { return 256 << ((size >> 3) & 7); }
static inline int _Shift(uint8_t size) { return 9 + (size & 7) - ((size >> 3) & 7); }

void ESReset(ES5503 *e) {
    uint8_t *memory = e->memory;
    memset(e,0,sizeof(*e));
    e->memory = memory;e->enabled = 1;
    for (int i = 0;i < ES_OSCILLATORS;i++) { e->o[i].control = HALTED;e->o[i].data = SILENCE; }
}

bool KEEPINRAM(ESInterrupt)(const ES5503 *e) {
    for (int i = 0;i < ES_OSCILLATORS;i++) if (e->o[i].isAsking) return true;
    return false;
}

/**
 * @brief      Which oscillator wants an interrupt : bit 7 is 0 if one does. Reading it is having dealt with it.
 */
static uint8_t _ReadInterrupt(ES5503 *e) {
    for (int i = 0;i < ES_OSCILLATORS;i++) if (e->o[i].isAsking) { e->o[i].isAsking = false;return 0x41 | (i << 1); }
    return 0xC1 | ((e->enabled - 1) << 1);
}

uint8_t ESRead(ES5503 *e,int reg) {
    const ESOSCILLATOR *o = &e->o[reg & 31];
    switch (reg >> 5) {
        case 0: return o->frequency & 0xFF;
        case 1: return o->frequency >> 8;
        case 2: return o->volume;
        case 3: return o->data;
        case 4: return o->table;
        case 5: return o->control;
        case 6: return o->size;
    }
    switch (reg) {
        case 0xE0: return _ReadInterrupt(e);
        case 0xE1: return (e->enabled - 1) << 1;
        case 0xE2: return SILENCE;                                                  // The converter : nothing is plugged in
    }
    return 0;
}

uint8_t ESPeek(ES5503 *e,int reg) {
    const ES5503 was = *e;
    const uint8_t d = ESRead(e,reg);
    *e = was;
    return d;
}

void ESWrite(ES5503 *e,int reg,uint8_t d) {
    ESOSCILLATOR *o = &e->o[reg & 31];
    switch (reg >> 5) {
        case 0: o->frequency = (o->frequency & 0xFF00) | d;break;
        case 1: o->frequency = (o->frequency & 0x00FF) | (d << 8);break;
        case 2: o->volume = d;break;
        case 4: o->table = d;break;
        case 5:
            if ((o->control & HALTED) && !(d & HALTED)) o->at = 0;                  // It starts at the beginning
            o->control = d;
            break;
        case 6: o->size = d;break;
        case 7: if (reg == 0xE1) e->enabled = ((d >> 1) & 31) + 1;break;
    }
}

/**
 * @brief      One has come to its end, or to a 0.
 *
 * @return     true if it goes on.
 */
static bool KEEPINRAM(_End)(ES5503 *e,int n,bool isZero) {
    ESOSCILLATOR *o = &e->o[n],*partner = &e->o[n ^ 1];
    const int mode = MODE(o->control);
    if (o->control & WANTS_INTERRUPT) o->isAsking = true;
    if (mode == SWAP) { o->control |= HALTED;partner->control &= ~HALTED;partner->at = 0;return false; }
    if (mode == SYNC && !(n & 1) && !(partner->control & HALTED)) partner->at = 0;
    if (mode == ONCE || isZero) { o->control |= HALTED;return false; }
    o->at -= (uint32_t)_Size(o->size) << _Shift(o->size);
    return true;
}

/**
 * @brief      One oscillator, from a sample to the last.
 */
static void KEEPINRAM(_Make)(ES5503 *e,int n,int32_t *stereo,int from,int to) {
    ESOSCILLATOR *o = &e->o[n];
    const int size = _Size(o->size),shift = _Shift(o->size),step = o->frequency;
    const uint8_t *table = e->memory + ((o->table << 8) & ~(size - 1) & 0xFFFF);
    const bool isVolume = MODE(o->control) == SYNC && (n & 1);
    int32_t *p = stereo + from * 2 + ((o->control & ON_LEFT) ? 0 : 1);
    const uint32_t end = (uint32_t)size << shift;
    if (o->at >= end) o->at %= end;
    uint32_t at = o->at;
    const int volume = o->volume;
    uint8_t d = o->data;
    for (int i = from;i < to;i++) {
        d = table[at >> shift];
        if (d != 0) {
            if (isVolume) e->o[(n + 1) & 31].volume = d; else { *p += (d - SILENCE) * volume;p += 2; }
            at += step;
            if (at < end) continue;
        }
        o->at = at;o->data = d;
        const bool goesOn = _End(e,n,d == 0);
        if (MODE(o->control) == SWAP) {
            if ((n ^ 1) > n) e->o[n ^ 1].from = i + 1; else _Make(e,n ^ 1,stereo,i + 1,to); // Its partner is still to be done, or has been
        }
        if (!goesOn) return;
        at = o->at;
    }
    o->at = at;o->data = d;
}

static void KEEPINRAM(_Run)(ES5503 *e,int32_t *stereo,int samples) {
    for (int n = 0;n < e->enabled;n++) {
        const int from = e->o[n].from;
        e->o[n].from = 0;
        if (!(e->o[n].control & HALTED)) _Make(e,n,stereo,from,samples);
    }
}

void KEEPINRAM(ESRun)(ES5503 *e,int32_t *stereo,int samples) {
    bool isSync = false;                                                            // Few programs use this, where one changes another at any sample
    for (int n = 0;n < e->enabled;n++) if ((e->o[n].control & 7) == SYNC << 1) isSync = true;
    if (!isSync) { _Run(e,stereo,samples);return; }
    for (int i = 0;i < samples;i++) _Run(e,stereo + i * 2,1);
}

int KEEPINRAM(ESNext)(const ES5503 *e,int most) {
    for (int n = 0;n < e->enabled;n++) {
        const ESOSCILLATOR *o = &e->o[n];
        if ((o->control & (HALTED | WANTS_INTERRUPT)) != WANTS_INTERRUPT || o->frequency == 0) continue;
        const uint32_t end = (uint32_t)_Size(o->size) << _Shift(o->size);
        const int left = (o->at >= end) ? 1 : (int)((end - o->at + o->frequency - 1) / o->frequency);
        if (left < most) most = left;
    }
    return (most < 1) ? 1 : most;
}

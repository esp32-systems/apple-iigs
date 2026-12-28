// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      estest.c
//      Purpose :   The Ensoniq against the sums in its data sheet : its rate, pitch, tables, four modes and interrupts
//      Date :      28th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "es5503_module.h"

#define CLOCK           (7159090.0)
#define RUN             (32)                                                        // As the machine does it, a few at a time
#define MOST            (400000)

enum { FREQ_LOW = 0x00,FREQ_HIGH = 0x20,VOLUME = 0x40,DATA = 0x60,TABLE = 0x80,CONTROL = 0xA0,SIZE = 0xC0,INTERRUPT = 0xE0,ENABLE = 0xE1 };
enum { HALTED = 1,FREE = 0,ONCE = 2,SYNC = 4,SWAP = 6,ASKS = 8,LEFT = 0x10 };

static uint8_t memory[ES_MEMORY];
static ES5503 e;
static int32_t made[MOST * 2];
static int bad = 0,tests = 0;

static void _Check(const char *what,bool isRight) { tests++;if (!isRight) { bad++;printf("%s : wrong\n",what); } }

static void _Start(int enabled) { e.memory = memory;ESReset(&e);ESWrite(&e,ENABLE,(enabled - 1) << 1); }

static void _Set(int n,int frequency,int volume,int table,int size,int control) {
    ESWrite(&e,FREQ_LOW + n,frequency);ESWrite(&e,FREQ_HIGH + n,frequency >> 8);ESWrite(&e,VOLUME + n,volume);
    ESWrite(&e,TABLE + n,table);ESWrite(&e,SIZE + n,size);ESWrite(&e,CONTROL + n,control);
}

static void _Run(int samples) {
    memset(made,0,sizeof(made[0]) * 2 * samples);
    for (int i = 0;i < samples;i += RUN) ESRun(&e,made + i * 2,(samples - i < RUN) ? samples - i : RUN);
}

/**
 * @brief      How many times it goes from below 0 to above.
 */
static int _Waves(int samples,int side) {
    int n = 0;
    for (int i = 1;i < samples;i++) if (made[i * 2 - 2 + side] < 0 && made[i * 2 + side] >= 0) n++;
    return n;
}

static void _Pitches(void) {
    static const int enabled[] = { 1,2,16,31,32 };
    for (int i = 0;i < 5;i++) {
        _Start(enabled[i]);
        const double rate = CLOCK / 8 / (enabled[i] + 2);                           // The data sheet's : 894.886KHz / (oscillators + 2)
        _Check("rate",abs((int)(CLOCK / ESClocks(&e) - rate)) == 0);
        for (int size = 0;size < 8;size++) for (int resolution = 0;resolution < 8;resolution += 3) {
            const int bytes = 256 << size,samples = 100000,frequency = 0x0800;
            for (int j = 0;j < bytes;j++) memory[0x8000 + j] = (j < bytes / 2) ? 0x40 : 0xC0;
            _Start(enabled[i]);_Set(0,frequency,255,0x80,(size << 3) | resolution,FREE);_Run(samples);
            const double hertz = rate * frequency / (double)(1 << (17 + resolution)),got = _Waves(samples,1) * rate / samples; // Whatever the table's size
            _Check("pitch",got > hertz - 2 * rate / samples && got < hertz + 2 * rate / samples);
        }
    }
}

static void _Modes(void) {
    for (int j = 0;j < 256;j++) { memory[0x100 + j] = 0xC0;memory[0x200 + j] = 0x40;memory[0x300 + j] = (j < 100) ? 0xC0 : 0; }
    for (int j = 0;j < 256;j++) memory[0x400 + j] = j | 1;
    const int one = 1 << 9;                                                         // A byte for each sample, in 256
    _Start(32);_Set(3,one,100,1,0,ONCE | ASKS);
    _Check("next",ESNext(&e,1000) == 256);
    _Run(1000);
    _Check("once",made[255 * 2 + 1] == 0x40 * 100 && made[256 * 2 + 1] == 0 && made[1] == 0x40 * 100 && made[0] == 0);
    _Check("once stops",(ESRead(&e,CONTROL + 3) & HALTED) && ESInterrupt(&e));
    _Check("who asks",ESRead(&e,INTERRUPT) == (0x41 | (3 << 1)) && !ESInterrupt(&e) && (ESRead(&e,INTERRUPT) & 0x80));
    _Start(32);_Set(2,one,100,3,0,FREE | LEFT);_Run(1000);
    _Check("a 0 stops it",made[99 * 2] == 0x40 * 100 && made[100 * 2] == 0 && made[600 * 2] == 0 && (ESRead(&e,CONTROL + 2) & HALTED));
    _Check("left",made[99 * 2 + 1] == 0);
    for (int first = 0;first < 2;first++) {                                         // Swap : each in turn, with none missed, whichever starts
        _Start(32);_Set(first,one,10,1,0,SWAP | ASKS);_Set(first ^ 1,one,10,2,0,SWAP | HALTED);_Run(2000);
        int wrong = 0;
        for (int i = 0;i < 2000;i++) if (made[i * 2 + 1] != (((i / 256) & 1) ? -0x40 : 0x40) * 10) wrong++;
        _Check(first ? "swap from odd" : "swap from even",wrong == 0);
    }
    _Start(32);_Set(4,3 * one,1,4,0,SYNC);_Set(5,one,1,4,0,FREE);                    // Sync : 5 goes back to the start as 4 does, each 86 samples
    _Run(400);
    int least = 0;
    for (int i = 0;i < 400;i++) if (made[i * 2 + 1] > least) least = made[i * 2 + 1];
    _Check("sync",least > 0 && ESRead(&e,DATA + 5) < 100);
    _Start(32);_Set(7,one,0,4,0,SYNC);_Set(8,one,0,1,0,FREE);_Run(300);             // 7 is the volume of 8, and isn't heard
    _Check("volume",made[100 * 2 + 1] == 0x40 * 101 || made[100 * 2 + 1] == 0x40 * 100 || made[100 * 2 + 1] == 0x40 * 99);
    _Start(2);_Set(3,one,100,1,0,FREE);_Run(100);
    _Check("not enabled",made[50 * 2 + 1] == 0);
    _Start(32);
    for (int n = 0;n < 32;n++) _Set(n,one,255,1,0,FREE);
    _Run(10);
    _Check("all at once",made[11] == 32 * 255 * 0x40);
    _Check("registers",ESRead(&e,FREQ_HIGH + 9) == 2 && ESRead(&e,VOLUME + 9) == 255 && ESRead(&e,TABLE + 9) == 1 && ESRead(&e,ENABLE) == 62);
}

int main(void) {
    _Pitches();_Modes();
    printf("%s : %d of %d\n",bad ? "FAILED" : "PASS",tests - bad,tests);
    return bad != 0;
}

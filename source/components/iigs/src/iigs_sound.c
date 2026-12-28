// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      iigs_sound.c
//      Purpose :   The Apple IIgs's sound : the Ensoniq, the old speaker, and their way to the loudspeaker
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The processor gets at the Ensoniq through a chip with four registers : what to do ($C03C), a byte ($C03D), and where ($C03E and
//      $C03F). A byte that is read is the one that was asked for the time before.
//
//      The Ensoniq is run here, up to the time that something needs it : one of its registers is used, an oscillator may have come to its
//      end and want an interrupt, or 32 of its samples have gone by. (What is at the end isn't known sooner if it is a 0 in the memory, so
//      that interrupt can be up to a millisecond late.) What it makes is worked out again as MCH_SOUND_RATE samples a second, and the
//      speaker, which can only be in or out, is put in at the same time. Each is the average of where it was in that sample.
//
//      They wait in a ring for the sound's own task (AUDFill), on the other core, which plays them slightly quicker or slower to keep it
//      about as full as it should be. (From the SNES emulator's snes_sound.c.)
//

#include <stdlib.h>
#include <string.h>
#include "iigs_local.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define CLOCKS_EACH     (4)                                                         // Of the machine's in one of the Ensoniq's 7.159MHz
#define MOST_MADE       (32)                                                        // Samples of it at a time
#define SAMPLE_TIME     (MCH_CLOCK / MCH_SOUND_RATE)                                // 640
#define SCALE           (3)                                                         // Shift : one oscillator, at its loudest, is 1/8 of all there is
#define SPEAKER         (9000)
#define BUSY            (0x80)
enum { IS_MEMORY = 0x40,GOES_ON = 0x20,VOLUME = 0x0F };                             // $C03C

static uint8_t held = 0;                                                            // What the next read gets
static uint16_t address = 0;
static int64_t esAt = 0,nextAt = 0;                                                 // How far it has been run ; when it should be next

static int32_t esLast[2],esNow[2];                                                  // Its last two samples,
static int64_t outAt = 0;                                                           // and the time of the last one that went out
#define TOGGLES         (256)
static int64_t toggles[TOGGLES];                                                    // When the speaker moved
static int toggleCount = 0;
static bool isOut = false;
static bool isStereo = false;                                                       // It is only with a card

#define RING            (8192)                                                      // Samples, a power of 2
#define BEHIND_MS       (45)                                                        // More than two frames
#define MOST_MS         (130)                                                       // Any more, and miss some out
#define PART_BITS       (16)
#define MOST_CHANGE     (0.01f)
#define SLOW_CHANGE     (0.05f)                                                     // The same, when it can't keep up
#define SLOW            (0.97f)                                                     // Slower than this, it can't keep up
#define SLOWEST         (0.5f)                                                      // The sound goes no lower than this
#define FASTEST         (1.5f)                                                      // After a stop, it soon forgets that it caught up

#define GET(v)          __atomic_load_n(&(v),__ATOMIC_ACQUIRE)
#define SET(v,n)        __atomic_store_n(&(v),n,__ATOMIC_RELEASE)

typedef struct { int16_t left,right; } STEREO;

static STEREO *ring = NULL;
static uint32_t in = 0,out = 0;                                                     // Ever
static uint32_t part = 0,step = 1 << PART_BITS;                                     // Between two of them, and to the next
static int rate = 48000;
static STEREO last[4];                                                              // It is between the middle two

bool AUDInitialise(int sampleRate) {
    #ifdef RUNTIME
    ring = malloc(RING * sizeof(STEREO));
    #else
    ring = heap_caps_malloc(RING * sizeof(STEREO),MALLOC_CAP_SPIRAM);
    #endif
    rate = sampleRate;step = (uint32_t)(((uint64_t)MCH_SOUND_RATE << PART_BITS) / rate);
    return ring != NULL;
}

static inline int _Clip(int v) { return (v > 32767) ? 32767 : (v < -32768) ? -32768 : v; }

static void KEEPINRAM(_Output)(int left,int right) {
    if (ring == NULL || in - GET(out) >= RING) return;                              // (Full : it is running flat out.)
    ring[in % RING] = (STEREO){ _Clip(left),_Clip(right) };
    SET(in,in + 1);
}

// *******************************************************************************************
//
//                                        Making it
//
// *******************************************************************************************

/**
 * @brief      How much of a time the speaker was out in, from 0 to SPEAKER. Those toggles are used up.
 */
static int KEEPINRAM(_Speaker)(int64_t from,int64_t to,int *used) {
    int64_t at = from,out = 0;
    int n = *used;
    while (n < toggleCount && toggles[n] < to) {
        if (toggles[n] > at) { if (isOut) out += toggles[n] - at;at = toggles[n]; }
        isOut = !isOut;n++;
    }
    if (isOut) out += to - at;
    *used = n;
    return (int)(out * SPEAKER / (to - from));
}

/**
 * @brief      Make those that go out up to esAt, between the Ensoniq's last two samples.
 */
static void KEEPINRAM(_Resample)(int64_t was,int time) {
    static int lastSpeaker = 0;
    int used = 0;
    while (outAt + SAMPLE_TIME <= was + time) {
        const int speaker = _Speaker(outAt,outAt + SAMPLE_TIME,&used);
        outAt += SAMPLE_TIME;
        const int part = (int)((outAt - was) * 256 / time);
        const int volume = sw.soundControl & VOLUME;
        int left = (esLast[0] + (esNow[0] - esLast[0]) / 256 * part) >> SCALE,right = (esLast[1] + (esNow[1] - esLast[1]) / 256 * part) >> SCALE;
        if (!isStereo) left = right = left + right;
        const int s = (speaker + lastSpeaker) / 2;
        lastSpeaker = speaker;
        _Output(left * volume / VOLUME + s,right * volume / VOLUME + s);
    }
    if (used > 0) { memmove(toggles,toggles + used,(toggleCount - used) * sizeof(toggles[0]));toggleCount -= used; }
}

/**
 * @brief      Bring it up to a time.
 */
void KEEPINRAM(SNDRunTo)(int64_t t) {
    static int32_t made[MOST_MADE * 2];
    while (true) {
        const int time = ESClocks(&iigs.es) * CLOCKS_EACH;
        int count = (int)((t - esAt) / time);
        if (count <= 0) break;
        if (count > MOST_MADE) count = MOST_MADE;
        memset(made,0,count * 2 * sizeof(made[0]));
        ESRun(&iigs.es,made,count);
        for (int i = 0;i < count;i++) {
            esLast[0] = esNow[0];esLast[1] = esNow[1];esNow[0] = made[i * 2];esNow[1] = made[i * 2 + 1];
            const int64_t was = esAt;
            esAt += time;
            if (outAt + SAMPLE_TIME <= esAt) _Resample(was,time);
        }
        MCHInterrupt(IRQ_SOUND,ESInterrupt(&iigs.es));
    }
    nextAt = esAt + (int64_t)ESNext(&iigs.es,MOST_MADE) * ESClocks(&iigs.es) * CLOCKS_EACH;
}

int64_t KEEPINRAM(SNDNext)(void) { return nextAt; }

int SNDGetStereo(void) { return isStereo; }
void SNDSetStereo(int on) { isStereo = on != 0; }

void SNDSpeaker(void) {
    if (toggleCount >= TOGGLES) SNDRunTo(MCHNow());
    if (toggleCount < TOGGLES) toggles[toggleCount++] = MCHNow();
}

// *******************************************************************************************
//
//                                      Its registers
//
// *******************************************************************************************

static void KEEPINRAM(_Changed)(void) {                                             // It may now want one sooner
    SNDRunTo(MCHNow());
    MCHInterrupt(IRQ_SOUND,ESInterrupt(&iigs.es));
    MCHStopBy(nextAt);
}

uint8_t KEEPINRAM(SNDReadReg)(int reg) {
    switch (reg) {
        case 0x3C: return sw.soundControl;
        case 0x3E: return address & 0xFF;
        case 0x3F: return address >> 8;
    }
    const uint8_t d = held;
    if (sw.soundControl & IS_MEMORY) held = iigs.es.memory[address];
    else { SNDRunTo(MCHNow());held = ESRead(&iigs.es,address & 0xFF);if ((address & 0xFF) == 0xE0) _Changed(); }
    if (sw.soundControl & GOES_ON) address++;
    return d;
}

void KEEPINRAM(SNDWriteReg)(int reg,uint8_t d) {
    switch (reg) {
        case 0x3C: sw.soundControl = d & ~BUSY;return;
        case 0x3E: address = (address & 0xFF00) | d;return;
        case 0x3F: address = (address & 0x00FF) | (d << 8);return;
    }
    if (sw.soundControl & IS_MEMORY) iigs.es.memory[address] = d;
    else { SNDRunTo(MCHNow());ESWrite(&iigs.es,address & 0xFF,d);_Changed(); }
    if (sw.soundControl & GOES_ON) address++;
}

void SNDReset(void) {
    ESReset(&iigs.es);
    held = 0;address = 0;esAt = outAt = nextAt = MCHNow();toggleCount = 0;
    MCHInterrupt(IRQ_SOUND,false);
}

// *******************************************************************************************
//
//                                        Playing it
//
// *******************************************************************************************

static inline int _Between(int a,int b,int c,int d,int t) {                         // t is 0 to 32767, from b to c
    const int c1 = (c - a) >> 1,c2 = a - ((5 * b) >> 1) + 2 * c - (d >> 1),c3 = ((d - a) >> 1) + ((3 * (b - c)) >> 1);
    int v = (int)(((int64_t)c3 * t) >> 15) + c2;
    v = (int)(((int64_t)v * t) >> 15) + c1;
    v = (int)(((int64_t)v * t) >> 15) + b;
    return _Clip(v);
}

static bool _Next(int16_t *stereo,uint32_t by) {
    while (part >= 1 << PART_BITS) {
        if (out == GET(in)) return false;
        last[0] = last[1];last[1] = last[2];last[2] = last[3];last[3] = ring[out % RING];
        SET(out,out + 1);part -= 1 << PART_BITS;
    }
    const int t = part >> (PART_BITS - 15);
    stereo[0] = _Between(last[0].left,last[1].left,last[2].left,last[3].left,t);
    stereo[1] = _Between(last[0].right,last[1].right,last[2].right,last[3].right,t);
    part += by;
    return true;
}

int AUDTake(int16_t *stereo,int most) {
    int count = 0;
    while (count < most && _Next(stereo,step)) { stereo += 2;count++; }
    return count;
}

/**
 * @brief      Fill the display's sound buffer. If the machine is too slow, it is played as slowly as it is made, so it is
 *             lower but doesn't break up.
 */
void AUDFill(int16_t *stereo,int frames) {
    static float average = 0.0f,left = 0.0f,right = 0.0f,latest = 1.0f,speed = 1.0f;
    static uint32_t inBefore = 0;
    static bool isWaiting = true;
    const int usual = MCH_SOUND_RATE * BEHIND_MS / 1000;
    const int ready = GET(in) - out;
    if (ready > MCH_SOUND_RATE * MOST_MS / 1000) { SET(out,out + ready - usual);average = usual; } // Faster than real
    if (isWaiting && ready >= usual) { isWaiting = false;average = usual; }
    average += ((float)ready - average) * 0.02f;
    const uint32_t inNow = GET(in);
    const float made = (float)(inNow - inBefore) * (1 << PART_BITS) / ((float)frames * step);
    inBefore = inNow;
    if (!isWaiting) {                                                               // Twice smoothed, as it is made in bursts
        latest += (made - latest) * 8.0f * frames / rate;
        latest = (latest > FASTEST) ? FASTEST : latest;
        speed += (latest - speed) * 8.0f * frames / rate;
    }
    const bool isSlow = speed < SLOW;
    const float most = isSlow ? SLOW_CHANGE : MOST_CHANGE;
    float change = (average - usual) / usual * most * 2;
    change = (change > most) ? most : (change < -most) ? -most : change;
    const uint32_t by = (float)step * (1.0f + change) * (!isSlow ? 1.0f : (speed < SLOWEST) ? SLOWEST : speed);
    for (;frames > 0;frames--,stereo += 2) {
        if (!isWaiting && _Next(stereo,by)) { left = stereo[0];right = stereo[1];continue; }
        isWaiting = true;left *= 0.995f;right *= 0.995f;                            // (Stopped : it goes quietly.)
        stereo[0] = left;stereo[1] = right;
    }
}

// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      iigs_video.c
//      Purpose :   The Apple IIgs's picture, on the display
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A line's bytes and colours are copied as it goes by, and go in a queue. On the board they are drawn by the worker, on core 1, a
//      row at a time in internal memory. The PC does it at once. A line that is the same as it did in the last frame isn't drawn.
//
//      There are 240 rows, of three lines each : 20 of border, the picture's 200, and 20 more. Super hi-res is 640 dots across and the
//      old modes 560, in the middle of that. Two dots are three pixels, or four in the other shape.
//

#include <string.h>
#include <stdlib.h>
#include "iigs_local.h"
#include "display_module.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define ROW_LINES       (DSP_HEIGHT / VID_ROWS)
#define SUPER_DOTS      (640)
#define SUPER_BYTES     (160)

static volatile bool redraw = true;                                                 // The next frame, all of it
static volatile int shape = 0;
static struct { uint32_t a,b; } *seen;                                              // A checksum of each row that is there

typedef uint32_t __attribute__((aligned(1),may_alias)) ANY32;                       // At any address

#define TURN(x,n)       (((x) << (n)) | ((x) >> (32 - (n))))                        // A multiply only changes the bits above it
#define MIXED(a,b)      (((a) & (b)) + ((((a) ^ (b)) & 0xFEFEFE) >> 1))
#define PUT(c)          { *(ANY32 *)p = (c);p += 3; }

static const uint32_t colours[16] = {                                               // The sixteen that text and the border can be
    0x000000,0xDD0033,0x000099,0xDD22DD,0x007722,0x555555,0x2222FF,0x66AAFF,0x885500,0xFF6600,0xAAAAAA,0xFF9988,0x11DD00,0xFFFF00,0x44FF99,0xFFFFFF
};

static uint32_t _Grey(uint32_t c) {
    const uint32_t g = (((c >> 16) & 0xFF) * 77 + ((c >> 8) & 0xFF) * 151 + (c & 0xFF) * 28) >> 8;
    return g * 0x010101;
}

/**
 * @brief      Is it to be drawn ? Not if it is what is there already. It is known by a checksum.
 */
static bool KEEPINRAM(_IsWanted)(const VIDROW *r) {
    static bool all = false;
    if (r->row == VID_ABOVE) { all = redraw;redraw = false; }                       // (The first of a frame.)
    uint32_t a = r->border | (r->text << 8) | (r->scb << 16) | (r->kind << 24) | ((uint32_t)r->isMono << 28),b = 1,w;
    if (r->kind == VID_BORDER) a = r->border;
    const uint8_t *p = (r->kind == VID_APPLE) ? r->u.apple.kind : (const uint8_t *)&r->u.super;
    const int size = (r->kind == VID_APPLE) ? PIC_COLUMNS * 3 : (r->kind == VID_SUPER) ? (int)sizeof(r->u.super) : 0;
    for (int i = 0;i < size;i += 4) { memcpy(&w,p + i,4);a = TURN(a ^ w,13) * 0x9E3779B1u;b = TURN(b ^ w,17) * 0x85EBCA6Bu; }
    if (!all && seen[r->row].a == a && seen[r->row].b == b) return false;
    seen[r->row].a = a;seen[r->row].b = b;
    return true;
}

static inline uint8_t *_Fill(uint8_t *p,uint32_t c,int count) {
    uint32_t w[3] = { c | (c << 24),(c >> 8) | (c << 16),(c >> 16) | (c << 8) };
    for (;count >= 4;count -= 4,p += 12) memcpy(p,w,12);
    for (;count > 0;count--) { p[0] = c;p[1] = c >> 8;p[2] = c >> 16;p += 3; }
    return p;
}

/**
 * @brief      Dots, two at a time, as three pixels or four.
 */
static uint8_t *KEEPINRAM(_Dots)(uint8_t *p,const uint32_t *dots,int count,bool isWide) {
    if (isWide) for (int x = 0;x < count;x++) { const uint32_t a = dots[x];PUT(a);PUT(a); }
    else for (int x = 0;x < count;x += 2) { const uint32_t a = dots[x],b = dots[x + 1];PUT(a);PUT(MIXED(a,b));PUT(b); }
    return p;
}

static uint8_t *KEEPINRAM(_Super)(uint8_t *p,const VIDROW *r,bool isWide) {
    static uint32_t dots[SUPER_DOTS];
    uint32_t palette[16];
    const uint8_t *from = r->u.super.pixels;
    for (int i = 0;i < 16;i++) {
        const int c = r->u.super.palette[i * 2] | (r->u.super.palette[i * 2 + 1] << 8);
        palette[i] = (((c >> 8) & 15) << 16 | ((c >> 4) & 15) << 8 | (c & 15)) * 0x11;
        if (r->isMono) palette[i] = _Grey(palette[i]);
    }
    if (r->scb & 0x80) {
        uint32_t *to = dots;
        for (int i = 0;i < SUPER_BYTES;i++) {                                       // Each of the four has its own four colours.
            const uint8_t d = from[i];
            *to++ = palette[8 + (d >> 6)];*to++ = palette[12 + ((d >> 4) & 3)];*to++ = palette[(d >> 2) & 3];*to++ = palette[4 + (d & 3)];
        }
        return _Dots(p,dots,SUPER_DOTS,isWide);
    }
    uint32_t last = palette[0];
    const bool fills = r->scb & 0x20;                                               // Colour 0 is the same as the one before
    for (int i = 0;i < SUPER_BYTES;i++) {
        const int l = from[i] >> 4,h = from[i] & 15;
        const uint32_t a = (fills && l == 0) ? last : palette[l],b = (fills && h == 0) ? a : palette[h];
        last = b;
        PUT(a);PUT(a);PUT(a);
        if (isWide) PUT(a);
        PUT(b);PUT(b);PUT(b);
        if (isWide) PUT(b);
    }
    return p;
}

/**
 * @brief      Draw a row. (4 bytes are put for each 3, so the right border goes on after, and one more than is wanted is there.)
 */
static void KEEPINRAM(_Do)(const VIDROW *r) {
    static uint32_t dots[PIC_DOTS];
    static uint8_t *spare = NULL;
    const bool isWide = shape != 0;
    const int across = (r->kind == VID_SUPER) ? SUPER_DOTS : PIC_DOTS,width = isWide ? across * 2 : across * 3 / 2,left = (DSP_WIDTH - width) / 2;
    const int monitor = PICGetMonitor();
    uint32_t border = colours[r->border];
    if (r->isMono && monitor == PIC_COLOUR) border = _Grey(border);
    uint8_t *buffer = DSPRowBuffer();
    if (r->kind == VID_BORDER) _Fill(buffer,border,DSP_WIDTH);
    else {
        uint8_t *p = _Fill(buffer,border,left);
        if (r->kind == VID_APPLE) {
            if (r->isMono && monitor == PIC_COLOUR) PICSetMonitor(PIC_WHITE);
            PICSetText(colours[r->text >> 4],colours[r->text & 15]);
            PICMake(dots,&r->u.apple);
            if (PICGetMonitor() != monitor) PICSetMonitor(monitor);
            _Dots(p,dots,PIC_DOTS,isWide);
        } else if (left > 0) _Super(p,r,isWide);
        else {                                                                      // It is as wide as the display : the last can't be put over its end.
            if (spare == NULL) spare = malloc(DSP_STRIDE + 4);
            if (spare != NULL) { _Super(spare,r,isWide);memcpy(p,spare,DSP_STRIDE); }
        }
        _Fill(buffer + (left + width) * DSP_BYTES_PER_PIXEL,border,DSP_WIDTH - left - width);
    }
    DSPRowOutput(buffer,0,DSP_STRIDE,r->row * ROW_LINES,ROW_LINES);
}

// *******************************************************************************************
//
//                                          The queue
//
// *******************************************************************************************

#define JOBS            (256)                                                       // More than a frame, and a power of 2
#define MOST_LEFT       (64)                                                        // Of the last frame, for another to be drawn
#define WAKE_AT         (8)                                                         // Waking the worker costs more than queueing.

static VIDROW *jobs;
static uint32_t added = 0,taken = 0;                                                // Ever
static bool hasWorker = false;

#define GET(v)      __atomic_load_n(&(v),__ATOMIC_ACQUIRE)
#define SET(v,n)    __atomic_store_n(&(v),n,__ATOMIC_RELEASE)

static void KEEPINRAM(_Work)(void) { while (taken != GET(added)) { _Do(&jobs[taken % JOBS]);SET(taken,taken + 1); } }

void KEEPINRAM(VIDRow)(const VIDROW *r) {
    if (!_IsWanted(r)) return;
    if (!hasWorker) { _Do(r);return; }
    if (added - GET(taken) >= JOBS) { COMWakeWorker();while (added - GET(taken) >= JOBS) { } }
    jobs[added % JOBS] = *r;
    SET(added,added + 1);
    if (added % WAKE_AT == 0) COMWakeWorker();
}

void VIDEndFrame(void) { if (hasWorker && GET(taken) != added) COMWakeWorker(); }

/**
 * @return     true if another frame can be drawn, as nearly all of the last one is.
 */
bool KEEPINRAM(VIDReady)(void) { return !hasWorker || added - GET(taken) < MOST_LEFT; }

/**
 * @brief      Wait until everything queued is drawn, as the frame buffer is wanted.
 */
void VIDFlush(void) {
    if (!hasWorker) return;
    COMWakeWorker();COMFinishWorker();
}

void VIDRedraw(void) { redraw = true; }
void VIDSetShape(int s) { shape = s != 0;redraw = true; }
int VIDGetShape(void) { return shape; }

bool VIDInitialise(void) {
    seen = COMFastMemory(VID_ROWS * sizeof(seen[0]));jobs = COMFastMemory(JOBS * sizeof(VIDROW));
    if (seen == NULL || jobs == NULL) return false;
    memset(seen,0,VID_ROWS * sizeof(seen[0]));
    hasWorker = COMStartWorker(_Work);
    #ifndef RUNTIME
    DSPSetWait(VIDFlush);
    #endif
    return true;
}

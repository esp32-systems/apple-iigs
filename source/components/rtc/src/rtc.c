// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      rtc.c
//      Purpose :   The Apple's clock, and its 256 bytes of battery RAM
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A byte at a time goes to it or comes from it. The first says what is wanted :
//
//          R000ss01                A byte of the time, ss being which. R is 1 to read it
//          R0111aaa  0aaaaa00      A byte of the memory
//          R010aa01  R1aaaa01      The same, for 20 of them, as the first Macintosh had
//          00110001  00110101      For testing it, and for protecting it from being written to. They do nothing here
//
//      The time starts as the PC's or the board's. If a program sets it, it is that far from it until the machine is turned off.
//

#include <string.h>
#include "rtc_module.h"

enum { IDLE,SECOND_BYTE,DATA };
enum { TIME,MEMORY,NOTHING };

void RTCReset(RTC *r) { r->state = IDLE;r->offset = 0; }

static uint32_t _Now(const RTC *r) { return ((r->seconds != NULL) ? r->seconds() : 0) + r->offset; }

static void _Command(RTC *r,uint8_t d) {
    r->isRead = d & 0x80;r->state = DATA;r->what = NOTHING;
    if ((d & 0x78) == 0x38) { r->what = MEMORY;r->at = (d & 7) << 5;r->state = SECOND_BYTE; }
    else if ((d & 0x73) == 0x01) {
        r->what = TIME;r->at = (d >> 2) & 3;
        if (r->at == 0) r->held = _Now(r);
    }
    else if ((d & 0x73) == 0x21) { r->what = MEMORY;r->at = 0x10 + ((d >> 2) & 3); }
    else if ((d & 0x43) == 0x41) { r->what = MEMORY;r->at = (d >> 2) & 15; }
}

void RTCControl(RTC *r,uint8_t d) {
    if (!(d & 0x80)) return;
    const bool isRead = d & 0x40;
    switch (r->state) {
        case IDLE: if (!isRead) _Command(r,r->data);break;
        case SECOND_BYTE: r->at |= (r->data >> 2) & 0x1F;r->state = DATA;break;
        case DATA:
            if (isRead) r->data = (r->what == TIME) ? r->held >> (r->at * 8) : (r->what == MEMORY) ? r->memory[r->at] : 0;
            else if (r->what == MEMORY && r->memory[r->at] != r->data) { r->memory[r->at] = r->data;r->isChanged = true; }
            else if (r->what == TIME) {
                const uint32_t now = _Now(r),wanted = (now & ~(0xFFu << (r->at * 8))) | ((uint32_t)r->data << (r->at * 8));
                r->offset += wanted - now;r->held = wanted;
            }
            r->state = IDLE;
            break;
    }
}

// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      rtc_module.h
//      Purpose :   The Apple's clock, and its 256 bytes of battery RAM
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>

#define RTC_MEMORY      (256)

typedef struct {
    uint8_t memory[RTC_MEMORY];
    bool isChanged;                                                                 // The memory has been, since the machine last looked
    uint32_t (*seconds)(void);                                                      // The time : from the start of 1904
    uint32_t offset;                                                                // What to add to it, once a program has set it
    uint32_t held;                                                                  // The time, as it was when its first byte was asked for
    uint8_t data;
    int state,what,at;
    bool isRead;
} RTC;

void RTCReset(RTC *r);
static inline uint8_t RTCGetData(const RTC *r) { return r->data; }                  // $C033
static inline void RTCSetData(RTC *r,uint8_t d) { r->data = d; }
void RTCControl(RTC *r,uint8_t d);                                                  // $C034 : bit 7 moves a byte, bit 6 is which way

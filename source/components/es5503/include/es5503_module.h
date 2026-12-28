// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      es5503_module.h
//      Purpose :   Ensoniq 5503, the Digital Oscillator Chip : 32 oscillators that play from 64K of memory
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>

#define ES_OSCILLATORS  (32)
#define ES_MEMORY       (0x10000)

typedef struct {
    uint16_t frequency;
    uint8_t volume,data,table,control,size;                                         // As its registers. data is the last byte it played
    uint32_t at;                                                                    // How far through its table, in steps of the frequency
    int from;                                                                       // In this lot of samples, the first that is its : its partner started it
    bool isAsking;                                                                  // For an interrupt
} ESOSCILLATOR;

typedef struct {
    ESOSCILLATOR o[ES_OSCILLATORS];
    int enabled;                                                                    // 1 to 32
    uint8_t *memory;                                                                // The machine's
} ES5503;

void ESReset(ES5503 *e);
uint8_t ESRead(ES5503 *e,int reg);                                                  // 0 to FF
uint8_t ESPeek(ES5503 *e,int reg);                                                  // The same, but nothing changes
void ESWrite(ES5503 *e,int reg,uint8_t d);
bool ESInterrupt(const ES5503 *e);
//
//      A sample takes ESClocks() cycles of its clock, which is 7.159MHz in an Apple : more oscillators make it slower.
//
static inline int ESClocks(const ES5503 *e) { return (e->enabled + 2) * 8; }
void ESRun(ES5503 *e,int32_t *stereo,int samples);                                  // Make some, adding to left, right pairs
int ESNext(const ES5503 *e,int most);                                               // How many until one may want an interrupt

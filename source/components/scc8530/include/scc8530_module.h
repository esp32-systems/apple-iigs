// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      scc8530_module.h
//      Purpose :   Zilog 8530, the two serial ports
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>

#define SCC_CHANNELS    (2)                                                         // 0 is A (the printer's socket), and 1 is B (the modem's)
#define SCC_WAITING     (256)                                                       // Bytes that can wait to be read. (A real one has 3.) A power of 2

typedef struct {
    uint8_t wr[16];
    int pointer;                                                                    // The register that is next
    uint8_t in[SCC_WAITING];
    uint32_t added,taken;
    bool isSent;                                                                    // It wants an interrupt as it can send another
} SCCCHANNEL;

typedef struct {
    SCCCHANNEL channel[SCC_CHANNELS];
    void (*send)(int channel,uint8_t d);                                            // Or NULL
} SCC;

void SCCReset(SCC *s);
uint8_t SCCReadControl(SCC *s,int channel);
void SCCWriteControl(SCC *s,int channel,uint8_t d);
uint8_t SCCReadData(SCC *s,int channel);
void SCCWriteData(SCC *s,int channel,uint8_t d);
int SCCGetFormat(const SCC *s,int channel,int clock,int *bits,int *parity);         // Its rate, from what its crystal is. Parity is 0 none, 1 odd, 2 even
bool SCCReceive(SCC *s,int channel,uint8_t d);                                      // One has come. false : there is no room
bool SCCHasRoom(const SCC *s,int channel);
bool SCCInterrupt(const SCC *s);

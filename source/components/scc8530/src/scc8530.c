// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      scc8530.c
//      Purpose :   Zilog 8530, the two serial ports
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Enough of it for bytes to be sent and received, with interrupts or without. It sends at once, so it is always ready for another.
//      Its speed, parity and so on are kept but do nothing, and it has only the asynchronous mode. AppleTalk needs the other.
//

#include <string.h>
#include "scc8530_module.h"

enum { MASTER_ENABLE = 0x08,LOOP_BACK = 0x10,RECEIVE_INTERRUPT = 0x18,SEND_INTERRUPT = 0x02 };

static inline bool _HasByte(const SCCCHANNEL *c) { return c->added != c->taken; }

static void _ResetChannel(SCCCHANNEL *c) { memset(c,0,sizeof(*c));c->wr[11] = 0x08;c->wr[14] = 0x30;c->wr[15] = 0xF8; }

void SCCReset(SCC *s) { for (int i = 0;i < SCC_CHANNELS;i++) _ResetChannel(&s->channel[i]); }

static int _Asking(const SCC *s) {                                                  // As RR3 : B's are the low three bits
    int asking = 0;
    for (int i = 0;i < SCC_CHANNELS;i++) {
        const SCCCHANNEL *c = &s->channel[i];
        const int bits = ((_HasByte(c) && (c->wr[1] & RECEIVE_INTERRUPT)) ? 4 : 0) | ((c->isSent && (c->wr[1] & SEND_INTERRUPT)) ? 2 : 0);
        asking |= (i == 0) ? bits << 3 : bits;
    }
    return asking;
}

bool SCCInterrupt(const SCC *s) { return (s->channel[0].wr[9] & MASTER_ENABLE) && _Asking(s) != 0; }

uint8_t SCCReadControl(SCC *s,int channel) {
    SCCCHANNEL *c = &s->channel[channel];
    const int reg = c->pointer;
    c->pointer = 0;
    switch (reg) {
        case 0: case 4: return 0x04 | 0x08 | 0x20 | (_HasByte(c) ? 1 : 0);          // It can send, and somebody is there
        case 1: case 5: return 0x07;                                                // All has gone
        case 2: case 6: {
            if (channel == 0) return c->wr[2];
            const int a = _Asking(s);                                               // B's says which, in its vector
            const int which = (a & 0x20) ? 6 : (a & 0x10) ? 4 : (a & 4) ? 2 : (a & 2) ? 0 : 3;
            return (s->channel[0].wr[2] & 0xF1) | (which << 1);
        }
        case 3: case 7: return (channel == 0) ? _Asking(s) : 0;
        case 8: return SCCReadData(s,channel);
        case 10: case 14: return 0;
        case 12: return c->wr[12];
        case 13: return c->wr[13];
        case 15: case 11: return c->wr[15];
    }
    return 0;
}

void SCCWriteControl(SCC *s,int channel,uint8_t d) {
    SCCCHANNEL *c = &s->channel[channel];
    if (c->pointer == 0) {
        c->pointer = d & 7;
        switch ((d >> 3) & 7) {
            case 1: c->pointer |= 8;break;
            case 5: c->isSent = false;break;
        }
        return;
    }
    const int reg = c->pointer;
    c->pointer = 0;
    if (reg == 8) { SCCWriteData(s,channel,d);return; }
    c->wr[reg] = d;
    if (reg == 2 || reg == 9) s->channel[0].wr[reg] = s->channel[1].wr[reg] = d;    // There is only one of these.
    if (reg == 9) {
        if ((d & 0xC0) == 0xC0) SCCReset(s);
        else if ((d & 0xC0) == 0x80) _ResetChannel(&s->channel[0]);
        else if ((d & 0xC0) == 0x40) _ResetChannel(&s->channel[1]);
    }
}

uint8_t SCCReadData(SCC *s,int channel) {
    SCCCHANNEL *c = &s->channel[channel];
    c->pointer = 0;
    return _HasByte(c) ? c->in[c->taken++ % SCC_WAITING] : c->in[(c->taken - 1) % SCC_WAITING];
}

void SCCWriteData(SCC *s,int channel,uint8_t d) {
    SCCCHANNEL *c = &s->channel[channel];
    c->pointer = 0;c->isSent = true;
    if (c->wr[14] & LOOP_BACK) SCCReceive(s,channel,d);
    else if (s->send != NULL) s->send(channel,d);
}

bool SCCHasRoom(const SCC *s,int channel) { return s->channel[channel].added - s->channel[channel].taken < SCC_WAITING; }

bool SCCReceive(SCC *s,int channel,uint8_t d) {
    SCCCHANNEL *c = &s->channel[channel];
    if (!SCCHasRoom(s,channel)) return false;
    c->in[c->added++ % SCC_WAITING] = d;
    return true;
}

int SCCGetFormat(const SCC *s,int channel,int clock,int *bits,int *parity) {
    static const uint8_t sizes[4] = { 5,7,6,8 },times[4] = { 1,16,32,64 };
    const uint8_t *wr = s->channel[channel].wr;
    const bool isDivided = (wr[11] & 0x60) == 0x40;                                 // By its own generator, or else the crystal is what it receives with
    *bits = sizes[(wr[5] >> 5) & 3];*parity = (wr[4] & 1) ? ((wr[4] & 2) ? 2 : 1) : 0;
    return clock / times[wr[4] >> 6] / (isDivided ? 2 * ((wr[12] | (wr[13] << 8)) + 2) : 1);
}

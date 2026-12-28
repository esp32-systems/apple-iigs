// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      adb.c
//      Purpose :   The keyboard and mouse, as the Apple's ADB microcontroller and its interface chip have them
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The real one is a small processor that talks to the keyboard and mouse, and a chip between it and the Apple. This does what
//      they do together, and doesn't run the small processor's program. The Apple sees :
//
//          $C000   The last key, with bit 7 until $C010 is used
//          $C024   The mouse : how far across, then how far down, each with a button in bit 7 (0 when it is pressed)
//          $C025   Shift, Control and so on
//          $C026   Commands to it, and their answers
//          $C027   What is ready to be read, and what interrupts
//
//      A command is a byte, and perhaps some more. Answers are of two kinds : bytes alone, or a byte with bit 7 on that says how many
//      follow. The second is for what a device said, and that byte is also how it says that Control-Command-Escape was pressed.
//

#include <string.h>
#include "adb_module.h"

enum {                                                                              // $C027
    MOUSE_READY = 0x80,MOUSE_INTERRUPT = 0x40,DATA_READY = 0x20,DATA_INTERRUPT = 0x10,KEY_READY = 0x08,KEY_INTERRUPT = 0x04,IS_MOUSE_Y = 0x02,IS_BUSY = 0x01
};
enum { ANSWERS = 0x80,DESK_MANAGER = 0x20,FLUSHED = 0x10,ASKS = 0x08 };             // $C026
enum { KEYBOARD = 2,MOUSE = 3 };                                                    // Their addresses
#define MOST_MOVED      (63)

void ADBReset(ADB *a) {
    memset(a->memory,0,sizeof(a->memory));
    a->key = a->mode = a->status = a->message = 0;a->modifiers = 0;a->isKeyDown = false;
    a->config[0] = (KEYBOARD << 4) | MOUSE;a->config[1] = 0;a->config[2] = 0x23;
    a->mouseX = a->mouseY = 0;a->isMouseReady = a->isMouseY = false;a->buttonsSeen = a->buttons;
    a->wanted = a->given = 0;a->answers = a->answerAt = 0;
}

void ADBKey(ADB *a,uint8_t character,uint8_t modifiers) { a->key = character | 0x80;a->modifiers = modifiers; }

void ADBDeskManager(ADB *a) { a->message |= DESK_MANAGER; }

void ADBMouse(ADB *a,int dx,int dy,uint8_t buttons) {
    a->mouseX += dx;a->mouseY += dy;a->buttons = buttons;
    if (dx != 0 || dy != 0 || buttons != a->buttonsSeen) a->isMouseReady = true;
}

bool ADBInterrupt(const ADB *a) {
    return (a->isMouseReady && (a->status & MOUSE_INTERRUPT)) || ((a->answerAt < a->answers || a->message != 0) && (a->status & DATA_INTERRUPT))
        || ((a->key & 0x80) && (a->status & KEY_INTERRUPT));
}

static void _Answer(ADB *a,int count,int b0,int b1,int b2) {
    a->answer[0] = b0;a->answer[1] = b1;a->answer[2] = b2;a->answers = count;a->answerAt = 0;
}

static void _Said(ADB *a,int count,int b0,int b1) { _Answer(a,count + 1,ANSWERS | ((count > 0) ? count - 1 : 0),b0,b1); }

/**
 * @brief      How many more bytes a command has.
 */
static int _Wants(const ADB *a,uint8_t c) {
    switch (c) {
        case 0x04: case 0x05: case 0x11: return 1;
        case 0x06: return 3;
        case 0x07: return (a->version >= 6) ? 8 : 4;
        case 0x08: case 0x09: case 0x12: case 0x13: return 2;
    }
    return ((c & 0xC0) == 0x80 || (c & 0xF8) == 0x48) ? 2 : 0;
}

static uint8_t _Look(const ADB *a,int at) {
    if (at < 0x100) return (at == 0x0B) ? a->modifiers : a->memory[at];
    const int from = 0x2000 - a->romSize;
    return (a->rom != NULL && at >= from && at < 0x2000) ? a->rom[at - from] : 0;
}

/**
 * @brief      A device is asked for a register : 0 is what it has to say, which is never anything, as it was said already. 3 is what it is.
 */
static void _Talk(ADB *a,int address,int reg) {
    const bool isThere = address == KEYBOARD || address == MOUSE;
    if (isThere && reg == 3) _Said(a,2,0x60 | address,(address == MOUSE) ? 0x01 : 0x02); else _Said(a,0,0,0);
    if (!isThere || reg != 3) a->answers = 1;
}

static void _Do(ADB *a) {
    const uint8_t *g = a->arguments;
    const int c = a->command;
    switch (c) {
        case 0x01: a->answers = a->answerAt = 0;break;                              // Forget it
        case 0x02: a->mode = 0;break;
        case 0x03: a->key &= 0x7F;break;
        case 0x04: a->mode |= g[0];break;
        case 0x05: a->mode &= ~g[0];break;
        case 0x06: memcpy(a->config,g,3);break;
        case 0x07: a->mode = g[0];memcpy(a->config,g + 1,3);break;
        case 0x08: a->memory[g[0]] = g[1];break;
        case 0x09: _Answer(a,1,_Look(a,g[0] | (g[1] << 8)),0,0);break;
        case 0x0A: _Answer(a,1,a->mode,0,0);break;
        case 0x0B: _Answer(a,3,a->config[0],a->config[1],a->config[2]);break;
        case 0x0C: _Answer(a,1,0,0,0);break;
        case 0x0D: _Answer(a,1,a->version,0,0);break;
        case 0x0E: case 0x0F: _Answer(a,2,1,0,0);break;                             // One character set, and one layout, both 0
        default: if (c >= 0xC0) _Talk(a,c & 15,(c >> 4) & 3);break;
    }
}

uint8_t ADBRead(ADB *a,int reg) {
    switch (reg) {
        case 0x24: {
            if (a->isMouseY) { a->isMouseY = false;return a->held; }
            int x = a->mouseX,y = a->mouseY;
            x = (x > MOST_MOVED) ? MOST_MOVED : (x < -MOST_MOVED) ? -MOST_MOVED : x;
            y = (y > MOST_MOVED) ? MOST_MOVED : (y < -MOST_MOVED) ? -MOST_MOVED : y;
            a->mouseX -= x;a->mouseY -= y;a->buttonsSeen = a->buttons;
            a->held = (y & 0x7F) | ((a->buttons & 1) ? 0 : 0x80);a->isMouseY = true;
            a->isMouseReady = a->mouseX != 0 || a->mouseY != 0;
            return (x & 0x7F) | ((a->buttons & 2) ? 0 : 0x80);
        }
        case 0x25: return a->modifiers;
        case 0x26: {
            if (a->answerAt < a->answers) return a->answer[a->answerAt++];
            const uint8_t d = a->message;
            a->message = 0;
            return d;
        }
        case 0x27:
            return a->status | ((a->isMouseReady || a->isMouseY) ? MOUSE_READY : 0) | ((a->answerAt < a->answers || a->message != 0) ? DATA_READY : 0)
                | ((a->key & 0x80) ? KEY_READY : 0) | (a->isMouseY ? IS_MOUSE_Y : 0);
    }
    return 0;
}

void ADBWrite(ADB *a,int reg,uint8_t d) {
    if (reg == 0x27) { a->status = d & (MOUSE_INTERRUPT | DATA_INTERRUPT | KEY_INTERRUPT);return; }
    if (reg != 0x26) return;
    if (a->given < a->wanted) a->arguments[a->given++] = d;
    else { a->command = d;a->wanted = _Wants(a,d);a->given = 0; }
    if (a->given == a->wanted) { a->wanted = a->given = 0;_Do(a); }
}

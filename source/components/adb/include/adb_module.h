// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      adb_module.h
//      Purpose :   The keyboard and mouse, as the Apple's ADB microcontroller and its interface chip have them
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>

enum {                                                                              // The keys that change others : $C025
    ADB_COMMAND = 0x80,ADB_OPTION = 0x40,ADB_KEYPAD = 0x10,ADB_REPEAT = 0x08,ADB_CAPS = 0x04,ADB_CONTROL = 0x02,ADB_SHIFT = 0x01
};

#define ADB_ANSWER      (16)

typedef struct {
    int version;                                                                    // 5 in a ROM 01, 6 in a ROM 03
    const uint8_t *rom;                                                             // Its own program, for the self test's sum, or NULL
    int romSize;
    uint8_t memory[256];
    uint8_t key,modifiers,mode,status;                                              // $C000, $C025. status is the enables in $C027
    uint8_t config[3];
    bool isKeyDown;
    int mouseX,mouseY;                                                              // Moved, and not yet read
    bool isMouseReady,isMouseY;                                                     // There is something to read, and its second half is next
    uint8_t buttons,buttonsSeen;
    uint8_t held;                                                                   // Y, while X is being read
    int command,wanted,given;                                                       // A command that is still to have some of its bytes
    uint8_t arguments[8];
    uint8_t answer[ADB_ANSWER];                                                     // Bytes to be read from $C026
    int answers,answerAt;
    uint8_t message;                                                                // or a message, if there are none
} ADB;

void ADBReset(ADB *a);                                                               // Its memory stays, which is how the machine knows a restart from being turned on
uint8_t ADBRead(ADB *a,int reg);                                                    // $C024 to $C027
void ADBWrite(ADB *a,int reg,uint8_t d);
void ADBKey(ADB *a,uint8_t character,uint8_t modifiers);                            // A key has been pressed, and gives this
void ADBDeskManager(ADB *a);                                                        // Control-Command-Escape has been
void ADBMouse(ADB *a,int dx,int dy,uint8_t buttons);
bool ADBInterrupt(const ADB *a);
static inline uint8_t ADBReadKey(const ADB *a) { return a->key; }                   // $C000
static inline uint8_t ADBClearKey(ADB *a) { a->key &= 0x7F;return a->key | (a->isKeyDown ? 0x80 : 0); } // $C010

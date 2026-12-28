// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      input.h
//      Purpose :   The keyboard's handler, and what isn't the Apple's
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>

void INPInitialise(void);
void INPUpdate(void);                                                               // Call it all the time
void INPFrame(void);                                                                // and this after each frame
void INPRestart(void);
void INPTypeWhenReady(const char *text);                                            // Once it has started. \n is RETURN
void INPSetActions(const char *text);                                               // -do : things to do at frames. See input.c

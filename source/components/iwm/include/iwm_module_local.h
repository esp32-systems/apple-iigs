// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      iwm_module_local.h
//      Purpose :   The IWM : how a track is, shared by its own files
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include "iwm_module.h"

int GCRMake(uint8_t *to,const uint8_t *data,int cylinder,int side);                 // A track from its sectors. How many bytes it has
int GCRTake(uint8_t *data,const uint8_t *from,int size,int cylinder,int side);      // The other way. How many sectors were there

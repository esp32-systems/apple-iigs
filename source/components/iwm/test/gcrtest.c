// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      gcrtest.c
//      Purpose :   Every track of a 3.5 inch disk, made from its sectors and got back, and one read and written through the IWM
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "iwm_module_local.h"

static void *Allocate(int size) { return calloc(1,size); }

int main(void) {
    uint8_t *disk = malloc(IWM_SIZE),*back = calloc(1,IWM_SIZE),*track = malloc(IWM_TRACK_SIZE);
    int bad = 0,most = 0,blocks = 0;
    srand(6502);
    for (int i = 0;i < IWM_SIZE;i++) disk[i] = rand() >> 7;
    for (int c = 0;c < IWM_CYLINDERS;c++) for (int s = 0;s < 2;s++) {
        const int size = GCRMake(track,disk,c,s);
        if (size > most) most = size;
        if (GCRFirst(c,s) != blocks) bad++;
        blocks += GCRSectors(c);
        if (GCRTake(back,track,size,c,s) != GCRSectors(c)) bad++;
    }
    if (blocks != IWM_BLOCKS || most > IWM_TRACK_SIZE || memcmp(disk,back,IWM_SIZE) != 0) bad++;
    printf("tracks : %d bytes at most, %d blocks, %s\n",most,blocks,bad ? "WRONG" : "right");

    static IWM w;                                                                   // Now by the chip : turn on, step in 3, read a track's worth, and find D5 AA 96
    int64_t now = 0;
    IWMInitialise(&w,Allocate);IWMInsert(&w,0,disk,false);
    #define TOUCH(r)    (IWMSwitch(&w,r),IWMRead(&w,r,now += 100))
    #define COMMAND(ca) { TOUCH(((ca) & 1) ? 1 : 0);TOUCH(((ca) & 2) ? 3 : 2);TOUCH(((ca) & 4) ? 5 : 4);TOUCH(7);TOUCH(6); }
    TOUCH(9);COMMAND(2);COMMAND(0);COMMAND(1);COMMAND(1);COMMAND(1);
    if (w.drive[0].cylinder != 3 || !w.drive[0].isTurning) { bad++;printf("it doesn't step\n"); }
    TOUCH(12);TOUCH(14);
    int marks = 0,seen = 0;
    uint32_t last = 0;
    for (int64_t until = now + (int64_t)IWM_CLOCK / 5;now < until;) {
        IWMSwitch(&w,12);
        const uint8_t d = IWMRead(&w,12,now += 60);
        if (!(d & 0x80)) continue;
        seen++;last = (last << 8) | d;
        if ((last & 0xFFFFFF) == 0xD5AA96) marks++;
    }
    printf("%d bytes and %d sectors in a fifth of a second\n",seen,marks);
    if (seen < 12400 || seen > 12600 || marks < 14 || marks > 17) bad++;
    return bad != 0;
}

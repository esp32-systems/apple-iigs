// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      gcr.c
//      Purpose :   A 3.5 inch disk's tracks, as they are on the disk
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A track has 12 sectors at the edge and 8 in the middle, as the disk turns more slowly for those outside. Each is :
//
//          D5 AA 96, track, sector, side, format, sum, DE AA
//          D5 AA AD, sector, 699 bytes that are 524, 4 that are their sum, DE AA
//
//      All but the marks are 6 bits each, as a byte from a table, like a Disk II's. The 524 are 12 that a Macintosh used and 512 of data.
//      Three at a time are mixed with a sum of three bytes, and their top two bits go together before the rest of them.
//

#include <string.h>
#include "common_module.h"
#include "iwm_module_local.h"

#define TAGS            (12)
#define GROUPS          (175)                                                       // Of three bytes. The last has two
#define FORMAT          (0x24)                                                      // Two sides, and four sectors on from one to the next
#define APART           (2)                                                         // How many places along the next sector really is
#define SYNC            (0xFF)
#define LEADER          (54)

static const uint8_t codes[64] = {
    0x96,0x97,0x9A,0x9B,0x9D,0x9E,0x9F,0xA6,0xA7,0xAB,0xAC,0xAD,0xAE,0xAF,0xB2,0xB3,0xB4,0xB5,0xB6,0xB7,0xB9,0xBA,0xBB,0xBC,
    0xBD,0xBE,0xBF,0xCB,0xCD,0xCE,0xCF,0xD3,0xD6,0xD7,0xD9,0xDA,0xDB,0xDC,0xDD,0xDE,0xDF,0xE5,0xE6,0xE7,0xE9,0xEA,0xEB,0xEC,
    0xED,0xEE,0xEF,0xF2,0xF3,0xF4,0xF5,0xF6,0xF7,0xF9,0xFA,0xFB,0xFC,0xFD,0xFE,0xFF
};
static uint8_t back[256];

int GCRSectors(int cylinder) { return 12 - (cylinder >> 4); }

int GCRFirst(int cylinder,int side) {
    int first = 0;
    for (int c = 0;c < cylinder;c++) first += GCRSectors(c) * 2;
    return first + side * GCRSectors(cylinder);
}

typedef struct { uint32_t a,b,c; } SUMS;

static inline void _Roll(SUMS *s) { s->c = (s->c & 0xFF) << 1;s->c |= s->c >> 8;if (s->c & 0x100) s->a++;s->c &= 0xFF; }

static uint8_t *_Fill(uint8_t *p,int count) { memset(p,SYNC,count);return p + count; }

static uint8_t *_MakeSector(uint8_t *p,const uint8_t *data,int cylinder,int side,int sector) {
    const int sides = (side << 5) | (cylinder >> 6);
    *p++ = 0xD5;*p++ = 0xAA;*p++ = 0x96;
    *p++ = codes[cylinder & 63];*p++ = codes[sector];*p++ = codes[sides];*p++ = codes[FORMAT];
    *p++ = codes[((cylinder & 63) ^ sector ^ sides ^ FORMAT) & 63];
    *p++ = 0xDE;*p++ = 0xAA;
    p = _Fill(p,6);
    *p++ = 0xD5;*p++ = 0xAA;*p++ = 0xAD;*p++ = codes[sector];
    uint8_t all[GROUPS * 3];
    memset(all,0,sizeof(all));memcpy(all + TAGS,data,IWM_BLOCK);
    SUMS s = { 0,0,0 };
    for (int i = 0;i < GROUPS;i++) {
        const uint8_t *in = all + i * 3;
        _Roll(&s);
        s.a += in[0];const uint32_t x = (in[0] ^ s.c) & 0xFF;
        s.b += in[1] + (s.a >> 8);s.a &= 0xFF;const uint32_t y = (in[1] ^ s.a) & 0xFF;
        uint32_t z = 0;
        if (i < GROUPS - 1) { s.c += in[2] + (s.b >> 8);z = (in[2] ^ (s.b & 0xFF)) & 0xFF; }
        s.b &= 0xFF;
        *p++ = codes[((x >> 2) & 0x30) | ((y >> 4) & 0x0C) | (z >> 6)];
        *p++ = codes[x & 63];*p++ = codes[y & 63];
        if (i < GROUPS - 1) *p++ = codes[z & 63];
    }
    s.c &= 0xFF;
    *p++ = codes[((s.a >> 2) & 0x30) | ((s.b >> 4) & 0x0C) | (s.c >> 6)];
    *p++ = codes[s.a & 63];*p++ = codes[s.b & 63];*p++ = codes[s.c & 63];
    *p++ = 0xDE;*p++ = 0xAA;*p++ = 0xFF;
    return p;
}

/**
 * @brief      A track, with what is left of it filled. A program that formats one writes more than it holds, and counts on how much it does.
 */
int GCRMake(uint8_t *to,const uint8_t *data,int cylinder,int side) {
    static const uint16_t sizes[] = { 9517,8741,7945,7143,6356 };                   // 16 microseconds each, at 394 to 590 turns a minute
    const int count = GCRSectors(cylinder);
    const uint8_t *from = data + GCRFirst(cylinder,side) * IWM_BLOCK;
    int8_t order[12];
    memset(order,-1,sizeof(order));
    for (int s = 0,at = 0;s < count;s++) {
        while (order[at] >= 0) at = (at + 1) % count;
        order[at] = s;at = (at + APART) % count;
    }
    uint8_t *p = to;
    for (int i = 0;i < count;i++) p = _MakeSector(_Fill(p,LEADER),from + order[i] * IWM_BLOCK,cylinder,side,order[i]);
    memset(p,SYNC,to + sizes[cylinder >> 4] - p);
    return sizes[cylinder >> 4];
}

/**
 * @brief      The data of one, from after its mark and sector's number.
 *
 * @return     false if its sum is wrong.
 */
static bool _TakeSector(uint8_t *data,const uint8_t *from,int size,int at) {
    #define NEXT()  (back[from[at++ % size]])
    uint8_t all[GROUPS * 3];
    SUMS s = { 0,0,0 };
    for (int i = 0;i < GROUPS;i++) {
        const int top = NEXT(),x6 = NEXT(),y6 = NEXT(),z6 = (i < GROUPS - 1) ? NEXT() : 0;
        const uint32_t x = ((top << 2) & 0xC0) | x6,y = ((top << 4) & 0xC0) | y6,z = ((top << 6) & 0xC0) | z6;
        uint8_t *out = all + i * 3;
        _Roll(&s);
        out[0] = x ^ s.c;s.a += out[0];
        s.b += (s.a >> 8);s.a &= 0xFF;out[1] = y ^ s.a;s.b += out[1];
        if (i < GROUPS - 1) { s.c += (s.b >> 8);s.b &= 0xFF;out[2] = z ^ s.b;s.c += out[2]; }
        else s.b &= 0xFF;                                                           // (What is over isn't added to the third.)
    }
    const int top = NEXT(),a = NEXT(),b = NEXT(),c = NEXT();
    if ((((top << 2) & 0xC0) | a) != (int)s.a || (((top << 4) & 0xC0) | b) != (int)s.b || (((top << 6) & 0xC0) | c) != (int)(s.c & 0xFF)) return false;
    memcpy(data,all + TAGS,IWM_BLOCK);
    return true;
}

int GCRTake(uint8_t *data,const uint8_t *from,int size,int cylinder,int side) {
    if (back[0x97] == 0) for (int i = 0;i < 64;i++) back[codes[i]] = i;
    #define AT(n)   (from[(n) % size])
    uint8_t *to = data + GCRFirst(cylinder,side) * IWM_BLOCK;
    uint32_t found = 0;
    int sector = -1;
    for (int i = 0;i < size + 1500;i++) {                                           // (One can be across the join.)
        if (from[i % size] != 0xD5 || AT(i + 1) != 0xAA) continue;
        if (AT(i + 2) == 0x96) {
            sector = back[AT(i + 4)];
            if (back[AT(i + 3)] != (cylinder & 63) || sector >= GCRSectors(cylinder)) sector = -1;
        } else if (AT(i + 2) == 0xAD && sector >= 0) {
            if (_TakeSector(to + sector * IWM_BLOCK,from,size,i + 4)) found |= 1u << sector;
            sector = -1;
        }
    }
    return __builtin_popcount(found);
}

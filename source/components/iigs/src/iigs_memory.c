// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      iigs_memory.c
//      Purpose :   The Apple IIgs's memory, the processor in it, and time
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      There are two kinds of memory. The quick is banks $00 on. The slow is an Apple IIe's 128K, in banks $E0 and $E1, and it is what
//      the picture is made from. What is written to some parts of banks $00 and $01 is written to $E0 or $E1 as well ("shadowing"), and
//      $C000 to $CFFF is the IIe's in all four of them.
//
//      Most of it is in the processor's own pages (cpu65816.h), 4K each. What isn't : where there is shadowing, a switch, a chip, or the
//      slow memory. _ReadAt() and _WriteAt() do those, and have a table of pages of 256 bytes for the four special banks. The IIe's
//      switches change that table, and then the 4K pages are worked out from it. The direct page and stack have a table of their own.
//
//      Time : the processor counts cycles, and "unit" is how long one is. base is the time when it will have none left. Something slow
//      waits for the start of a slow cycle, and takes all of it.
//
//      The first $D000 to $DFFF of the "language card" is at $C000 of the RAM. A program there can run on into $E000, which isn't after
//      it, or branch back. So near there it is only let run for as long as it can't have got to the join, and then where it is is looked at
//      again.
//

#include <string.h>
#include <stdlib.h>
#include "iigs_local.h"
#ifdef CPU_DEBUGGER
#include "c816_debugger.h"
#endif
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define BANKS           (4)                                                         // The special ones : 00, 01, E0 and E1
#define BANK            (0x10000)
#define FAST_FIRST      (0x20000)                                                   // Banks 00 and 01 are apart, as they may be in internal memory
#define MOST_FAST       (8192 * 1024)
#define ROM_BANKS       (4)
#define SMALL           (C816_PAGE_BITS - 8)                                        // 256 byte pages in one of the processor's, as a shift

typedef struct { const uint8_t *read;uint8_t *write,*shadow; } PLACE;               // Of a page's first byte. NULL : nothing, or a chip

C816STATE c816;
uint8_t *memSlow = NULL;
SWITCHES sw;
static C816PAGE *reads,*writes;                                                     // The processor's pages
static C816PAGE lowReads[PAGES],lowWrites[PAGES];
static PLACE *places;                                                               // PAGES for each of the BANKS
static uint8_t *first,*more = NULL;                                                 // Banks 00 and 01, and the rest
static int fastBanks = 0,model = MODEL_ROM03;
static const uint8_t *romBanks[ROM_BANKS],*hardROM = NULL;                          // $FC to $FF

int64_t mchLineAt = 0;
static int64_t base = 0,target = 0;
static int unit = MCH_FAST,fastUnit = MCH_FAST;

#define NOW()           (base - (int64_t)(c816.left + c816.kept + c816.apart) * unit)

static uint32_t _ReadAt(C816STATE *c,uint32_t a);
static void _WriteAt(C816STATE *c,uint32_t a,uint8_t d);
static uintptr_t _CodeBase(C816STATE *c,uint32_t a);

#define SPECIAL(bank)   ((bank) < 2 || ((bank) & 0xFE) == 0xE0)
#define WHICH(bank)     (((bank) & 1) | (((bank) & 0x80) >> 6))                     // 0 to 3

#define C816_NAME(x)    MCH##x
#define C816_READS      reads
#define C816_WRITES     writes
#define C816_LOW_READS  lowReads
#define C816_LOW_WRITES lowWrites
#define C816_READ_AT    _ReadAt
#define C816_WRITE_AT   _WriteAt
#define C816_CODE_BASE  _CodeBase
#define C816_FETCH(a)   (((a) >> 17) == 0x70 ? slowFetch : 1)                       // Three cycles, near enough, in $E0 and $E1
#define C816_VECTOR(v,a) { const uint32_t vector_a = (a);if (sw.shadow & SHADOW_IO) LOW16(v,vector_a) else { v = *(const C816ANY16 *)(romBanks[3] + vector_a);left -= 2; } }
#ifdef RUNTIME
#define C816_FAST
#define C816_SLOW       __attribute__((noinline))
#else
#define C816_FAST       __attribute__((hot)) IRAM_ATTR
#define C816_SLOW       __attribute__((noinline))
#endif
static int slowFetch = 3;
#include "c816_execute.h"

// *******************************************************************************************
//
//                                          Time
//
// *******************************************************************************************

int64_t KEEPINRAM(MCHNow)(void) { return NOW(); }
int64_t MCHClock(void) { return NOW(); }

/**
 * @brief      The processor is to stop by this time, or soon after it. In an instruction, it stops at the end of that one.
 */
static void KEEPINRAM(_Aim)(int64_t now,int64_t to) {
    target = to;
    if (c816.apart != 0) { base = now + (int64_t)(c816.left + c816.kept + c816.apart) * unit;return; } // (Only a step, for the debugger)
    const int cycles = (to > now) ? (int)((to - now + unit - 1) / unit) : 0;
    c816.left = 0;c816.kept = cycles;base = now + (int64_t)cycles * unit;
}

void KEEPINRAM(MCHStopBy)(int64_t t) { if (t < target) _Aim(NOW(),t); }

void KEEPINRAM(MCHChooseSpeed)(void) {
    const bool isFast = (sw.speed & SPEED_FAST) && !(mchIsMotorOn && (sw.speed & 4)); // Bit 2 is for a disk in slot 6
    const int wanted = isFast ? fastUnit : MCH_SLOW;
    if (wanted == unit) return;
    const int64_t now = NOW();
    unit = wanted;slowFetch = isFast ? (MCH_SLOW + unit / 2) / unit : 1;
    _Aim(now,target);
    c816.moved = true;                                                              // (So that it asks how long code takes)
}

void MCHSetUnit(int fast) { fastUnit = fast;MCHChooseSpeed(); }

/**
 * @brief      Something in the slow half is used : wait for its next cycle to start, and then for that.
 */
static inline __attribute__((always_inline)) void _Slow(C816STATE *c) {
    if (unit == MCH_SLOW) { c->left--;return; }
    const uint32_t in = (uint32_t)(NOW() - mchLineAt) % MCH_SLOW;
    const int time = MCH_SLOW + ((in == 0) ? 0 : MCH_SLOW - in),cycles = time / unit;
    c->left -= cycles;base += time - cycles * unit;
}

void KEEPINRAM(MCHInterrupt)(int which,bool on) {
    if (!on) { c816.irq &= ~which;return; }
    if (c816.irq & which) return;
    c816.irq |= which;C816Look(&c816);
}

void KEEPINRAM(MCHRunTo)(int64_t t) {
    while (true) {
        const int64_t now = NOW(),sound = SNDNext();
        if (now >= sound) { SNDRunTo(now);continue; }
        if (now >= t) return;
        _Aim(now,(sound < t) ? sound : t);
        c816.left = c816.kept;c816.kept = 0;
        #ifdef CPU_DEBUGGER
        DBGExecute(&c816);
        if (c816.left > 0 && !COMAppRunning()) { c816.left = 0;return; }
        #else
        MCHExecute(&c816);
        #endif
    }
}

/**
 * @brief      The last slow cycle of a line is longer than the rest, so that there are 65 of them.
 */
void KEEPINRAM(MCHStretch)(void) { if (unit == MCH_SLOW) base += MCH_LINE - 65 * MCH_SLOW; }

// *******************************************************************************************
//
//                                    What isn't in a page
//
// *******************************************************************************************

static inline bool _IsIO(int which) { return which >= 2 || !(sw.shadow & SHADOW_IO); }

/**
 * @brief      $C0xx. The processor's half has a few of its own, which are quick.
 */
static uint32_t KEEPINRAM(_ReadIO)(C816STATE *c,int reg) {
    if (reg >= 0x71 && reg < 0x80) { c->left--;return MEMCodeByte(reg); }
    if (reg == 0x35 || reg == 0x36 || reg == 0x37 || reg == 0x68) c->left--; else _Slow(c);
    return IORead(reg);
}

static uint32_t KEEPINRAM(_ReadAt)(C816STATE *c,uint32_t a) {
    const int bank = a >> 16,page = (a >> 8) & 0xFF;
    if (!SPECIAL(bank)) { c->left--;return bank; }
    const int which = WHICH(bank);
    if (page == 0xC0 && _IsIO(which)) return _ReadIO(c,a & 0xFF);
    if (which >= 2) _Slow(c); else c->left--;
    const uint8_t *p = places[which * PAGES + page].read;
    return (p != NULL) ? p[a & 0xFF] : 0;
}

/**
 * @brief      Where a bank that isn't special is shadowed to, when all of them are. NULL : it isn't.
 */
static uint8_t *_Shadow(int isOdd,int page) {
    bool isShadowed = false;
    if (page >= 0x04 && page < 0x08) isShadowed = !(sw.shadow & SHADOW_TEXT);
    else if (page >= 0x08 && page < 0x0C) isShadowed = model == MODEL_ROM03 && !(sw.shadow & SHADOW_TEXT2);
    else if (page >= 0x20 && page < 0x60) {
        isShadowed = !(sw.shadow & ((page < 0x40) ? SHADOW_HIRES1 : SHADOW_HIRES2)) && !(isOdd && (sw.shadow & SHADOW_AUX_HIRES));
        if (isOdd && !(sw.shadow & SHADOW_SUPER)) isShadowed = true;
    }
    else if (page >= 0x60 && page < 0xA0) isShadowed = isOdd && !(sw.shadow & SHADOW_SUPER);
    return isShadowed ? memSlow + (isOdd ? BANK : 0) + page * 256 : NULL;
}

static void KEEPINRAM(_WriteAt)(C816STATE *c,uint32_t a,uint8_t d) {
    const int bank = a >> 16,page = (a >> 8) & 0xFF;
    if (!SPECIAL(bank)) {
        c->left--;
        if (bank >= fastBanks) return;
        more[a - FAST_FIRST] = d;
        uint8_t *s = _Shadow(bank & 1,page);
        if (s != NULL) s[a & 0xFF] = d;
        return;
    }
    const int which = WHICH(bank);
    if (page == 0xC0 && _IsIO(which)) {
        const int reg = a & 0xFF;
        if (reg == 0x35 || reg == 0x36 || reg == 0x37 || reg == 0x68) c->left--; else _Slow(c);
        IOWrite(reg,d);
        return;
    }
    const PLACE *p = &places[which * PAGES + page];
    if (p->shadow != NULL) { _Slow(c);p->shadow[a & 0xFF] = d; }
    else if (which >= 2) _Slow(c); else c->left--;
    if (p->write != NULL) p->write[a & 0xFF] = d;
}

/**
 * @brief      A program that isn't in a page. A byte takes at least a cycle, and nothing goes on by more than 44 bytes in each.
 */
#define MOST_A_CYCLE    (44)
#define JOIN            (16)
static inline void _Careful(C816STATE *c,int most) {
    const int n = (most < 1) ? 1 : most;
    if (c->left > n) { c->kept += c->left - n;c->left = n; }
    c->moved = true;
}

static uintptr_t KEEPINRAM(_CodeBase)(C816STATE *c,uint32_t a) {
    const int bank = a >> 16,at = a & 0xFFFF;
    if (!SPECIAL(bank)) return 0;
    const uint8_t *p = places[WHICH(bank) * PAGES + (at >> 8)].read;
    if (p == NULL) return (at >= 0xC071 && at < 0xC080) ? (uintptr_t)romBanks[3] - (a & 0xFF0000) : 0;
    const bool isSplit = !sw.isCardROM && !sw.isBank2 && _IsIO(WHICH(bank));
    if (isSplit && (at & 0xF000) == 0xE000) _Careful(c,(at - 0xE000) / MOST_A_CYCLE); // (A branch can go back.)
    if (isSplit && (at & 0xF000) == 0xD000) {
        static uint8_t join[JOIN + 8];                                              // The last few bytes, and those that are really after them
        _Careful(c,(0xE000 - JOIN - at) / MOST_A_CYCLE);
        if (at >= 0xE000 - JOIN) {
            memcpy(join,p + 0x100 - JOIN,JOIN);memcpy(join + JOIN,places[WHICH(bank) * PAGES + 0xE0].read,8);
            return (uintptr_t)join - ((a & 0xFF0000) | (0xE000 - JOIN));
        }
    }
    return (uintptr_t)p - (a & ~0xFFu);
}

uint8_t MEMCodeByte(int reg) { return romBanks[3][0xC000 + reg]; }

// *******************************************************************************************
//
//                                          The map
//
// *******************************************************************************************

/**
 * @brief      One of the processor's pages, from the 16 that are in it.
 */
static void KEEPINRAM(_Join)(int which,int large) {
    const PLACE *p = &places[(which * PAGES) + (large << SMALL)];
    const uint32_t a = (((uint32_t)(which & 1) | ((which & 2) ? 0xE0 : 0)) << 16) | (large << C816_PAGE_BITS);
    const int bank = a >> 16,at = (bank << 4) | large;
    const uint8_t *r = p->read;
    uint8_t *w = p->write;
    if (which >= 2) return;                                                         // (All of those are slow.)
    for (int i = 0;i < 1 << SMALL;i++) {
        if (r != NULL && p[i].read != r + i * 256) r = NULL;
        if (w != NULL && (p[i].write != w + i * 256 || p[i].shadow != NULL)) w = NULL;
    }
    if ((large == 0xD || large == 0xE) && !sw.isCardROM && !sw.isBank2 && _IsIO(which)) r = NULL;     // (Where code can't run on)
    reads[at] = (r != NULL) ? (uintptr_t)r - a : 0;
    writes[at] = (w != NULL) ? (uintptr_t)w - a : 0;
    if (which == 0) {
        reads[C816_PAGES - 16 + large] = (r != NULL) ? (uintptr_t)r - a - 0x1000000 : 0; // Past the end is the start again.
        writes[C816_PAGES - 16 + large] = (w != NULL) ? (uintptr_t)w - a - 0x1000000 : 0;
    }
}

static inline void _Place(int which,int page,const uint8_t *r,uint8_t *w,uint8_t *s) {
    places[which * PAGES + page] = (PLACE){ r,w,(w != NULL) ? s : NULL };
    if (which == 0) {
        lowReads[page] = (r != NULL) ? (uintptr_t)r - (page << 8) : 0;
        lowWrites[page] = (w != NULL && s == NULL) ? (uintptr_t)w - (page << 8) : 0;
    }
}

static uint8_t *_Ram(int which) { return ((which >= 2) ? memSlow : first) + ((which & 1) ? BANK : 0); }

/**
 * @brief      Some pages of bank 0, which can be bank 1's
 */
static void KEEPINRAM(_Zero)(int from,int to,int readOdd,int writeOdd) {
    for (int page = from;page < to;page++)
        _Place(0,page,first + readOdd * BANK + page * 256,first + writeOdd * BANK + page * 256,_Shadow(writeOdd,page));
}

static void KEEPINRAM(_JoinLow)(int from,int to) { for (int i = from;i <= to;i++) _Join(0,i); }

void KEEPINRAM(MEMMapZero)(void) {
    _Zero(0,2,sw.isAuxZero,sw.isAuxZero);
    _Join(0,0);
    c816.moved = true;C816Look(&c816);
}

void KEEPINRAM(MEMMapLow)(void) {
    const int r = sw.isAuxRead,w = sw.isAuxWrite,p = sw.isPage2;
    _Zero(0x02,0xC0,r,w);
    if (sw.is80Store) { _Zero(0x04,0x08,p,p);if (sw.isHires) _Zero(0x20,0x40,p,p); }
    _JoinLow(0,0xB);
    c816.moved = true;C816Look(&c816);
}

/**
 * @brief      $C000 to $FFFF, in one of the four. The IIe's ROM is at the end of the last bank's.
 */
static void KEEPINRAM(_Card)(int which) {
    const uint8_t *rom = romBanks[3];
    uint8_t *ram = _Ram((which == 0 && sw.isAuxZero) ? 1 : which);
    if (!_IsIO(which)) {
        for (int page = 0xC0;page < 0x100;page++) _Place(which,page,ram + page * 256,ram + page * 256,NULL);
    } else {
        _Place(which,0xC0,NULL,NULL,NULL);
        for (int page = 0xC1;page < 0xD0;page++) {
            const int slot = page & 15;
            bool isHere = sw.isInternal || slot >= 8 || ((slot == 3) ? !sw.isSlot3 : !(sw.slots & (1 << slot)));
            const uint8_t *r = isHere ? rom + page * 256 : NULL;
            if (slot == 7 && hardROM != NULL && !sw.isInternal) r = hardROM;
            _Place(which,page,r,NULL,NULL);
        }
        const int low = sw.isBank2 ? 0 : -16;                                       // Bank 1 is at $C000.
        for (int page = 0xD0;page < 0x100;page++) {
            uint8_t *m = ram + ((page < 0xE0) ? page + low : page) * 256;
            _Place(which,page,sw.isCardROM ? rom + page * 256 : m,sw.isCardWrite ? m : NULL,NULL);
        }
    }
    for (int i = 0xC;i < 0x10;i++) _Join(which,i);
}

void KEEPINRAM(MEMMapCard)(void) {
    for (int i = 0;i < BANKS;i++) _Card(i);
    c816.moved = true;C816Look(&c816);
}

void MEMMapAll(void) {
    for (int which = 1;which < BANKS;which++) {
        for (int page = 0;page < 0xC0;page++) {
            uint8_t *m = _Ram(which) + page * 256;
            _Place(which,page,m,m,(which == 1) ? _Shadow(1,page) : NULL);
        }
        for (int i = 0;i < 0xC;i++) _Join(which,i);
    }
    const bool isAll = sw.speed & SPEED_ALL_BANKS;
    for (int bank = 2;bank < fastBanks;bank++) {
        const uintptr_t m = (uintptr_t)more - FAST_FIRST;
        for (int i = 0;i < 16;i++) { reads[(bank << 4) | i] = m;writes[(bank << 4) | i] = (isAll && i < 0xA) ? 0 : m; }
    }
    MEMMapZero();MEMMapLow();MEMMapCard();
}

void MEMSetHard(const uint8_t *rom) { hardROM = rom;if (romBanks[3] != NULL) MEMMapCard(); }

// *******************************************************************************************
//
//                                         Starting
//
// *******************************************************************************************

/**
 * @brief      What should be in the board's internal memory. main() asks for it before the display and SD card take theirs.
 */
bool MEMTakeMemory(void) {
    if (first != NULL) return true;
    first = COMFastMemory(FAST_FIRST);
    reads = COMFastMemory(C816_PAGES * sizeof(C816PAGE));writes = COMFastMemory(C816_PAGES * sizeof(C816PAGE));
    places = COMFastMemory(BANKS * PAGES * sizeof(PLACE));
    return first != NULL && reads != NULL && writes != NULL && places != NULL;
}

static uint8_t *_Large(uint32_t size) {
    #ifdef RUNTIME
    return malloc(size);
    #else
    return heap_caps_malloc(size,MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    #endif
}

bool MEMInitialise(void) {
    if (!MEMTakeMemory()) return false;
    memSlow = _Large(SLOW_SIZE);more = _Large(MOST_FAST - FAST_FIRST);
    if (memSlow == NULL || more == NULL) return false;
    memset(reads,0,C816_PAGES * sizeof(C816PAGE));memset(writes,0,C816_PAGES * sizeof(C816PAGE));
    #ifdef CPU_DEBUGGER
    DBGSetCPU(MCHExecute,MCHStep);
    #endif
    return true;
}

bool MEMReset(int newModel,int kilobytes,uint8_t *const *roms) {
    model = newModel;fastBanks = kilobytes / 64;
    memset(first,0,FAST_FIRST);memset(memSlow,0,SLOW_SIZE);memset(more,0,fastBanks * BANK - FAST_FIRST);
    memset(reads,0,C816_PAGES * sizeof(C816PAGE));memset(writes,0,C816_PAGES * sizeof(C816PAGE));
    for (int b = 0;b < ROM_BANKS;b++) {
        romBanks[b] = roms[b];
        for (int i = 0;i < 16 && roms[b] != NULL;i++) reads[((0xFC + b) << 4) | i] = (uintptr_t)roms[b] - ((uint32_t)(0xFC + b) << 16);
    }
    return true;
}

// *******************************************************************************************
//
//                                       Looking at it
//
// *******************************************************************************************

uint8_t *MEMSlow(void) { return memSlow; }
uint8_t *MEMFast(uint32_t *size) { *size = fastBanks * BANK;return first; }         // (Only the first 128K are there.)

uint8_t MEMPeek(uint32_t a) {
    a &= 0xFFFFFF;
    const C816PAGE p = reads[a >> C816_PAGE_BITS];
    if (p != 0) return *(const uint8_t *)(p + a);
    const int bank = a >> 16,page = (a >> 8) & 0xFF;
    if (!SPECIAL(bank)) return 0;
    if (page == 0xC0 && _IsIO(WHICH(bank))) return ((a & 0xFF) >= 0x71 && (a & 0xFF) < 0x80) ? MEMCodeByte(a & 0xFF) : IOPeek(a & 0xFF);
    const uint8_t *q = places[WHICH(bank) * PAGES + page].read;
    return (q != NULL) ? q[a & 0xFF] : 0;
}

void MEMPoke(uint32_t a,uint8_t d) {
    a &= 0xFFFFFF;
    const C816STATE was = c816;
    const int64_t wasBase = base;
    const C816PAGE p = writes[a >> C816_PAGE_BITS];
    if (p != 0) { *(uint8_t *)(p + a) = d;return; }
    _WriteAt(&c816,a,d);
    const bool moved = c816.moved;
    const uint8_t irq = c816.irq;
    if (((a >> 8) & 0xFF) != 0xC0) { c816 = was;base = wasBase; }                   // (A register can change the speed, so that stands.)
    c816.moved = moved;c816.irq = irq;
}

// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      iigs_hard.c
//      Purpose :   Up to four hard disks, in slot 7
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      It isn't any card that was made. Its ROM is below, and is a "SmartPort" one, which has two ways in. ProDOS's reads or writes a
//      block, and uses $42 to $47. The other is called with what to do and where its numbers are after the JSR. Both ask for it by a
//      write to $C0F0, or $C0F3 (the stack pointer), and the block is moved to or from memory at once.
//
//          $C0F0 the mistake, or 0             $C0F1-2 what goes in X and Y : usually how many bytes there were, or blocks
//
//          .hdv .po        Blocks of 512 bytes, up to 32M of them
//          .2mg            The same, after a header
//

#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include "iigs_local.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define BLOCK           (512)
#define MOST_BLOCKS     (65535)
#define NEW_BLOCKS      (65535)                                                     // Of a new one : 32M
#define ENTRY_SIZE      (39)                                                        // In a ProDOS directory
#define DIRECTORY_BLOCK (2)
#define DIRECTORY_END   (5)
#define MAP_BLOCK       (6)
#define START_SIZE      (128)                                                       // Enough of a file for its header
#define SAVE_AFTER      (MCH_CLOCK)
#define BUSY_FOR        (MCH_CLOCK / 10)

enum { DO_STATUS,DO_READ,DO_WRITE,DO_FORMAT,DO_CONTROL,DO_INIT };
enum { ERR_NONE = 0,ERR_CALL = 0x01,ERR_COUNT = 0x04,ERR_UNIT = 0x11,ERR_CODE = 0x21,ERR_IO = 0x27,ERR_NO_DEVICE = 0x28,ERR_PROTECTED = 0x2B,ERR_BLOCK = 0x2D };

typedef struct {
    char where[FS_MAXFILENAMESIZE+1];
    int32_t file;                                                                   // It stays open,
    uint8_t *data;                                                                  // or it was read already (-load)
    int first,blocks;                                                               // Where its blocks start
    bool isIn,isProtected;
} HARD;

static HARD hard[HRD_DRIVES] = { { .file = -1 },{ .file = -1 },{ .file = -1 },{ .file = -1 } };
static uint8_t error = 0,answerX = 0,answerY = 0;
static int64_t writtenAt = 0,usedAt = 0;

const uint8_t hrdROM[256] = {
    0xA2,0x20,0xA2,0x00,0xA2,0x03,0xA2,0x00,                                        // LDX # : what the monitor and ProDOS know one by
    0xA9,0x01,0x85,0x42,0xA9,0x70,0x85,0x43,                                        // Read block 0 of the first to $0800
    0xA9,0x00,0x85,0x44,0x85,0x46,0x85,0x47,0xA9,0x08,0x85,0x45,
    0x20,0x40,0xC7,0xB0,0x0F,                                                       // JSR $C740 : BCS $C730
    0xAD,0x00,0x08,0xC9,0x01,0xD0,0x08,                                             // It should start with 1.
    0xA2,0x70,0x4C,0x01,0x08,0x00,0x00,0x00,                                        // LDX #$70 : JMP $0801
    0xA5,0x00,0xD0,0x09,0xA5,0x01,0xC9,0xC7,0xD0,0x03,0x4C,0xBA,0xFA,               // It can't : if the monitor is looking, on to the next slot,
    0x4C,0x00,0xE0,                                                                 // or to BASIC
    0x4C,0x50,0xC7,0x4C,0x60,0xC7,                                                  // $C740 ProDOS's way in, and $C743 the other
    [0x50] = 0xD8,0x8D,0xF0,0xC0,0x4C,0x65,0xC7,                                    // CLD : STA $C0F0 : JMP $C765
    [0x60] = 0xD8,0xBA,0x8E,0xF3,0xC0,                                              // CLD : TSX : STX $C0F3
    0xAE,0xF1,0xC0,0xAC,0xF2,0xC0,0xAD,0xF0,0xC0,0xC9,0x01,0x60,                    // LDX $C0F1 : LDY $C0F2 : LDA $C0F0 : CMP #1 : RTS
    [0xFB] = 0x80,[0xFE] = 0xBF,0x40                                                // Has the longer calls. Four drives. Where to call
};

const char *HRDWhere(int drive) { return hard[drive].where; }

bool HRDIsIn(void) {
    for (int i = 0;i < HRD_DRIVES;i++) if (hard[i].isIn) return true;
    return false;
}

bool HRDIsBusy(void) { return usedAt != 0 && MCHNow() - usedAt < BUSY_FOR; }

static void _Eject(HARD *h) {
    if (h->file >= 0) FSClose(h->file);
    free(h->data);
    memset(h,0,sizeof(*h));
    h->file = -1;
}

/**
 * @brief      Work out what it is from its start and size.
 */
static bool _Measure(HARD *h,const char *name,const uint8_t *start,int size) {
    DSKFILE f = { DSKFILE_PRODOS };
    const char *type = strrchr(name,'.');
    if (type == NULL) return false;
    if (DSKReadHeader(&f,start,size)) {
        if (f.kind != DSKFILE_PRODOS) return false;
        h->first = f.at;size = f.size;h->isProtected = f.isProtected;
    } else if (strcasecmp(type,".2mg") == 0) return false;
    h->blocks = size / BLOCK;
    if (h->blocks > MOST_BLOCKS) h->blocks = MOST_BLOCKS;
    return h->blocks > MAP_BLOCK;
}

static bool _Insert(int drive,const char *name,HARD *new) {
    _Eject(&hard[drive]);
    hard[drive] = *new;
    hard[drive].isIn = name[0] != '\0';
    snprintf(hard[drive].where,sizeof(hard[drive].where),"%s",name);
    MEMSetHard(HRDIsIn() ? hrdROM : NULL);
    return true;
}

bool HRDInsertData(int drive,const char *name,const uint8_t *data,int size) {
    HARD new = { .file = -1 };
    if (!_Measure(&new,name,data,size)) return false;
    #ifdef RUNTIME
    new.data = malloc(size);
    #else
    new.data = heap_caps_malloc(size,MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    #endif
    if (new.data == NULL) return false;
    memcpy(new.data,data,size);
    return _Insert(drive,name,&new);
}

bool HRDInsert(int drive,const char *name) {
    HARD new = { .file = -1 };
    if (name[0] == '\0') return _Insert(drive,name,&new);
    if (!STGIsAvailable()) return false;
    for (int i = 0;i < HRD_DRIVES;i++) if (i != drive && strcmp(name,hard[i].where) == 0) return false; // (Not in two.)
    if (strcmp(name,hard[drive].where) == 0) _Eject(&hard[drive]);
    FSOBJECTINFO info;
    const bool isLocked = FSStatus((char *)name,&info) == 0 && info.isProtected;
    new.file = FSOpenMode((char *)name,isLocked ? FSMODE_READ : FSMODE_READ | FSMODE_WRITE);
    if (new.file < 0) return false;
    uint8_t start[START_SIZE] = { 0 };
    if (FSRead(new.file,start,sizeof(start)) <= 0 || !_Measure(&new,name,start,FSSize(new.file))) { FSClose(new.file);return false; }
    FSFastSeek(new.file);
    new.isProtected |= isLocked;
    return _Insert(drive,name,&new);
}

/**
 * @brief      Make an empty one's file : a ProDOS volume, that doesn't start.
 */
bool HRDCreate(const char *name) {
    static uint8_t block[BLOCK * 8];                                                // Eight at a time
    int32_t file = STGIsAvailable() ? FSOpenMode((char *)name,FSMODE_CREATE | FSMODE_WRITE) : -1;
    bool ok = file >= 0;
    const int maps = (NEW_BLOCKS + BLOCK * 8 - 1) / (BLOCK * 8),used = MAP_BLOCK + maps;
    for (int at = 0;at < NEW_BLOCKS && ok;at += 8) {
        memset(block,0,sizeof(block));
        for (int b = at;b < at + 8;b++) {
            uint8_t *p = block + (b - at) * BLOCK;
            if (b >= DIRECTORY_BLOCK && b <= DIRECTORY_END) { p[0] = (b == DIRECTORY_BLOCK) ? 0 : b - 1;p[2] = (b == DIRECTORY_END) ? 0 : b + 1; }
            if (b == DIRECTORY_BLOCK) {                                             // Its header : the name, who can do what, and how big
                memcpy(p + 4,"\xF4HARD",5);
                p[0x22] = 0xC3;p[0x23] = ENTRY_SIZE;p[0x24] = (BLOCK - 4) / ENTRY_SIZE;
                p[0x27] = MAP_BLOCK;p[0x29] = NEW_BLOCKS & 0xFF;p[0x2A] = NEW_BLOCKS >> 8;
            }
            if (b >= MAP_BLOCK && b < used) {                                       // A bit for each block, 1 if it's free
                memset(p,0xFF,BLOCK);
                for (int i = 0;i < used && b == MAP_BLOCK;i++) p[i >> 3] &= ~(0x80 >> (i & 7));
                if (b == used - 1) for (int i = NEW_BLOCKS % (BLOCK * 8);i != 0 && i < BLOCK * 8;i++) p[i >> 3] &= ~(0x80 >> (i & 7));
            }
        }
        const int size = ((NEW_BLOCKS - at < 8) ? NEW_BLOCKS - at : 8) * BLOCK;
        ok = FSWrite(file,block,size) == size;
    }
    if (file >= 0) ok = FSClose(file) >= 0 && ok;
    return ok;
}

// *******************************************************************************************
//
//                                       Doing what is asked
//
// *******************************************************************************************

/**
 * @brief      Read or write a block.
 *
 * @return     ERR_xxx
 */
static uint8_t _Move(HARD *h,bool isWrite,uint32_t number,uint32_t memory) {
    static uint8_t block[BLOCK];
    usedAt = MCHNow();
    if (!h->isIn) return ERR_NO_DEVICE;
    if (isWrite && h->isProtected) return ERR_PROTECTED;
    if (number >= (uint32_t)h->blocks) return ERR_BLOCK;
    const int at = h->first + number * BLOCK;
    if (h->file >= 0 && FSSeek(h->file,at) < 0) return ERR_IO;
    if (!isWrite) {
        if (h->file < 0) memcpy(block,h->data + at,BLOCK); else if (FSRead(h->file,block,BLOCK) != BLOCK) return ERR_IO;
        for (int i = 0;i < BLOCK;i++) MEMPoke(memory + i,block[i]);
        return ERR_NONE;
    }
    for (int i = 0;i < BLOCK;i++) block[i] = MEMPeek(memory + i);
    if (h->file < 0) memcpy(h->data + at,block,BLOCK); else if (FSWrite(h->file,block,BLOCK) != BLOCK) return ERR_IO;
    if (h->file >= 0) writtenAt = usedAt;
    return ERR_NONE;
}

static void _Answer(int n) { answerX = n;answerY = n >> 8; }

static uint8_t _ProDOS(void) {
    const uint8_t what = MEMPeek(0x42),unit = MEMPeek(0x43);
    HARD *h = &hard[(unit >> 7) + ((((unit >> 4) & 7) != 7) ? 2 : 0)];              // (The third and fourth are given to another slot.)
    _Answer(h->blocks);
    if (!h->isIn) return ERR_NO_DEVICE;
    if (what > DO_FORMAT) return ERR_CALL;
    if (what >= DO_WRITE && h->isProtected) return ERR_PROTECTED;
    if (what == DO_STATUS || what == DO_FORMAT) return ERR_NONE;                    // (There is nothing to format. ProDOS writes its blocks after.)
    const uint8_t result = _Move(h,what == DO_WRITE,MEMPeek(0x46) | (MEMPeek(0x47) << 8),MEMPeek(0x44) | (MEMPeek(0x45) << 8));
    return (result == ERR_BLOCK) ? ERR_IO : result;
}

static uint32_t _Take(uint32_t a,int bytes) {
    uint32_t n = 0;
    for (int i = 0;i < bytes;i++) n |= (uint32_t)MEMPeek(a + i) << (i * 8);
    return n;
}

/**
 * @brief      A status call : how it is, or (code 3) what it is too.
 */
static uint8_t _Status(int unit,uint32_t to,int code,bool isLong) {
    uint8_t list[32] = { 0 };
    int size = 0,highest = 0;
    for (int i = 0;i < HRD_DRIVES;i++) if (hard[i].isIn) highest = i + 1;
    if (unit == 0) {
        if (code != 0) return ERR_CODE;
        list[0] = highest;list[1] = 0x40;size = 8;
    } else {
        const HARD *h = &hard[unit - 1];
        if (code != 0 && code != 3) return ERR_CODE;
        list[size++] = 0xE8 | (h->isIn ? 0x10 : 0) | (h->isProtected ? 0x04 : 0);   // Blocks, writes, reads, is there, and formats
        list[size++] = h->blocks;list[size++] = h->blocks >> 8;list[size++] = 0;
        if (isLong) list[size++] = 0;
        if (code == 3) {
            list[size++] = 9;memcpy(list + size,"HARD DISK        ",16);list[size + 9] = ' ';size += 16;
            list[size++] = 0x02;list[size++] = 0x20;list[size++] = 0x00;list[size++] = 0x01; // A hard disk, and which version
        }
    }
    for (int i = 0;i < size;i++) MEMPoke(to + i,list[i]);
    _Answer(size);
    return ERR_NONE;
}

/**
 * @brief      The other way in. What to do and where its list is are after the JSR, whose address is on the stack.
 */
static uint8_t _SmartPort(uint8_t s) {
    static const uint8_t counts[] = { 3,3,3,1,3,1 };
    #define STACK(n) (0x100 | ((s + (n)) & 0xFF))                                   // (It is always called from bank 0, in emulation mode.)
    const uint32_t after = (MEMPeek(STACK(1)) | (MEMPeek(STACK(2)) << 8)) + 1;
    const uint8_t what = MEMPeek(after & 0xFFFF);
    const bool isLong = what & 0x40;
    const int wide = isLong ? 4 : 2;
    const uint32_t back = after + wide,at = _Take((after + 1) & 0xFFFF,wide) & 0xFFFFFF;
    MEMPoke(STACK(1),back);MEMPoke(STACK(2),back >> 8);
    _Answer(0);
    const int call = what & 0x3F;
    if (call > DO_INIT) return ERR_CALL;
    if (MEMPeek(at) != counts[call]) return ERR_COUNT;
    const int unit = MEMPeek(at + 1);
    if (unit > HRD_DRIVES || (unit == 0 && call != DO_STATUS && call != DO_INIT)) return ERR_UNIT;
    const uint32_t memory = _Take(at + 2,wide) & 0xFFFFFF;
    switch (call) {
        case DO_STATUS: return _Status(unit,memory,MEMPeek(at + 2 + wide),isLong);
        case DO_READ: case DO_WRITE: {
            const uint8_t result = _Move(&hard[unit - 1],call == DO_WRITE,_Take(at + 2 + wide,isLong ? 4 : 3),memory);
            if (result == ERR_NONE) _Answer(BLOCK);
            return result;
        }
        case DO_FORMAT: return !hard[unit - 1].isIn ? ERR_NO_DEVICE : hard[unit - 1].isProtected ? ERR_PROTECTED : ERR_NONE;
    }
    return ERR_NONE;
}

uint8_t HRDRead(int reg) { return (reg == 0) ? error : (reg == 1) ? answerX : (reg == 2) ? answerY : 0; }

void HRDWrite(int reg,uint8_t d) {
    if (reg == 0) error = _ProDOS();
    if (reg == 3) error = _SmartPort(d);
}

/**
 * @brief      Make sure that what was written is on the storage.
 */
static void _Save(void) {
    writtenAt = 0;
    for (int i = 0;i < HRD_DRIVES;i++) {
        HARD *h = &hard[i];
        if (h->file >= 0 && !h->isProtected) FSSync(h->file);
    }
}

void HRDUpdate(void) { if (writtenAt != 0 && MCHNow() - writtenAt > SAVE_AFTER) _Save(); }
void HRDFlush(void) { if (writtenAt != 0) _Save(); }

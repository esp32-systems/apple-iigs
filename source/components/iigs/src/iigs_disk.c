// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      iigs_disk.c
//      Purpose :   The files that are the Apple IIgs's floppy disks
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//          .2mg            Blocks, sectors or bytes, after a header that says which
//          .po             Blocks of 512 bytes : 800K for a 3.5 inch disk, 140K for a 5.25 inch one
//          .do .dsk        The same, but 140K is in DOS 3.3's order
//          .nib            35 tracks of 6656 bytes, as they are on the disk
//          .woz            The bits that are on a 5.25 inch disk. It can't be written to
//          .dc .img .image An 800K disk as DiskCopy made it on a Macintosh, or only its blocks
//
//      Any other size is a hard disk. Many have the wrong name : if there is a ProDOS directory, where it is says which it is.
//      (Most of the 5.25 inch half is from the Apple II emulator's apple2_disk.c.)
//

#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include "iigs_local.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define SECTORS_SIZE    (D2_TRACKS * D2_TRACK_DATA)                                 // 140K
#define SHORT_BY        (256)                                                       // A copy can lack less than this, a sector
#define NIBBLES_SIZE    (D2_TRACKS * D2_TRACK_SIZE)
#define MOST_FILE       (1024 * 1024)                                               // A .woz has the most
#define SAVE_AFTER      (MCH_CLOCK)
#define IDLE_AFTER      (MCH_CLOCK / 4)
#define USUAL_VOLUME    (254)
#define DOS_DIRECTORY   (17)
#define PRODOS_IN_ITS_OWN (0x400)                                                   // Where a ProDOS directory is, in each order
#define PRODOS_IN_DOS   (0xB00)
#define COPY_HEADER     (84)                                                        // DiskCopy's
#define MAC_HEADER      (128)
#define CALLS           (0x0A)                                                      // Phases that aren't next to each other, both on
#define WRITING         (64 * MCH_SLOW)                                             // It has none left to write after this
#define TO_SLOW(t)      ((t) / MCH_SLOW)

static const uint8_t orders[2][D2_SECTORS] = {                                      // Which of the file's each sector of the disk is
    { 0,7,14,6,13,5,12,4,11,3,10,2,9,1,8,15 },{ 0,8,1,9,2,10,3,11,4,12,5,13,6,14,7,15 }
};
static char where[DSK_DRIVES][FS_MAXFILENAMESIZE+1];
static int kinds[DSK_DRIVES],starts[DSK_DRIVES];                                    // starts : after any header
static uint8_t *large[IWM_DRIVES];                                                  // A 3.5 inch disk's blocks
static int64_t lastUsed = 0,lastData = 0;

static void *_Allocate(int size) {
    #ifdef RUNTIME
    return calloc(1,size);
    #else
    return heap_caps_calloc(1,size,MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    #endif
}

// *******************************************************************************************
//
//                                     The chip's addresses
//
// *******************************************************************************************

static bool _IsLarge(void) { return sw.diskReg & 0x40; }

void DSKSelect(uint8_t d) { iigs.iwm.isHead = d & 0x80; }

/**
 * @brief      The drives in slot 6 are a Disk II's, but the chip has a few more registers than that did.
 */
static uint8_t KEEPINRAM(_Small)(int reg,bool isWrite,uint8_t v,int64_t now) {
    IWM *w = &iigs.iwm;
    DISK2 *d = &iigs.disk;
    d->q6 = w->q6;d->q7 = w->q7;d->selected = w->selected;
    if (w->q6 && w->q7 && !w->isOn) { if (isWrite && (reg & 1)) w->mode = v & 0x1F;v = 0; } // That is its mode, not a byte for the disk.
    else v = D2Access(d,reg,isWrite,v,TO_SLOW(now));
    const bool isOn = D2IsTurning(d,TO_SLOW(now));
    if (isOn != mchIsMotorOn) { mchIsMotorOn = isOn;MCHChooseSpeed(); }
    if (isOn && (w->phases & CALLS) != CALLS) lastUsed = lastData = now;
    if (isWrite && w->q6 && w->q7 && w->isOn) w->written = now;
    if (reg & 1) return v;
    if (w->q7 && !w->q6) return 0xBF | ((now - w->written < WRITING) ? 0x40 : 0);   // It can always take another.
    if (w->q6 && !w->q7 && (w->phases & CALLS) == CALLS) v = 0x80;                  // A drive with its own processor is being called : none answers.
    if (w->q6 && !w->q7) return (v & 0x80) | (w->isOn ? 0x20 : 0) | w->mode;
    if (!w->q6 && !w->q7 && !isOn) return 0xFF;
    return v;
}

uint8_t KEEPINRAM(DSKRead)(int reg,int64_t now) {
    IWMSwitch(&iigs.iwm,reg);
    if (!_IsLarge()) return _Small(reg,false,0,now);
    if (iigs.iwm.isOn && reg == 12) lastUsed = lastData = now;
    return IWMRead(&iigs.iwm,reg,now);
}

void KEEPINRAM(DSKWrite)(int reg,uint8_t v,int64_t now) {
    IWMSwitch(&iigs.iwm,reg);
    if (!_IsLarge()) { _Small(reg,true,v,now);return; }
    lastUsed = lastData = now;
    IWMWrite(&iigs.iwm,reg,v,now);
}

bool DSKIsBusy(void) { return (lastData != 0 && MCHNow() - lastData < IDLE_AFTER) || HRDIsBusy(); }

// *******************************************************************************************
//
//                                          Saving
//
// *******************************************************************************************

static void _SaveLarge(int drive) {
    SONY *d = &iigs.iwm.drive[drive];
    int32_t h = -1;
    bool ok = true;
    if (d->data == NULL) return;
    for (int c = 0;c < IWM_CYLINDERS && ok;c++) {
        if (!d->isChanged[c]) continue;
        d->isChanged[c] = false;
        if (h < 0) h = FSOpenMode(where[drive],FSMODE_READ | FSMODE_WRITE);
        const int at = GCRFirst(c,0) * IWM_BLOCK,size = GCRSectors(c) * 2 * IWM_BLOCK;
        ok = h >= 0 && FSSeek(h,starts[drive] + at) >= 0 && FSWrite(h,d->data + at,size) == size;
    }
    if (h >= 0 && FSClose(h) < 0) ok = false;
    if (!ok) { LOG("Can't write to %s",where[drive]);d->isProtected = true; }
}

static void _SaveSmall(int drive) {
    D2DRIVE *d = &iigs.disk.drive[drive - DSK_SMALL];
    static uint8_t sectors[D2_TRACK_DATA],inOrder[D2_TRACK_DATA];
    bool ok = true;
    int32_t h = -1;
    for (int t = 0;t < D2_TRACKS && d->data != NULL && d->bits == NULL && ok;t++) {
        if (!d->isChanged[t]) continue;
        d->isChanged[t] = false;
        if (h < 0) h = FSOpenMode(where[drive],FSMODE_READ | FSMODE_WRITE);
        if (h < 0) { ok = false;break; }
        uint8_t *track = d->data + t * D2_TRACK_SIZE;
        if (kinds[drive] == DSKFILE_NIBBLES) { ok = FSSeek(h,starts[drive] + t * D2_TRACK_SIZE) >= 0 && FSWrite(h,track,D2_TRACK_SIZE) == D2_TRACK_SIZE;continue; }
        FSSeek(h,starts[drive] + t * D2_TRACK_DATA);
        memset(inOrder,0,D2_TRACK_DATA);
        if (FSRead(h,inOrder,D2_TRACK_DATA) <= D2_TRACK_DATA - SHORT_BY) { ok = false;break; }
        for (int s = 0;s < D2_SECTORS;s++) memcpy(sectors + s * 256,inOrder + orders[kinds[drive]][s] * 256,256);
        if (!D2TakeTrack(sectors,track,d->trackSize,t)) LOG("Track %d has sectors that can't be saved",t);
        for (int s = 0;s < D2_SECTORS;s++) memcpy(inOrder + orders[kinds[drive]][s] * 256,sectors + s * 256,256);
        ok = FSSeek(h,starts[drive] + t * D2_TRACK_DATA) >= 0 && FSWrite(h,inOrder,D2_TRACK_DATA) == D2_TRACK_DATA;
    }
    if (h >= 0 && FSClose(h) < 0) ok = false;
    if (!ok) { LOG("Can't write to %s",where[drive]);d->isProtected = true; }
}

static void _Save(int drive) { if (drive < DSK_SMALL) _SaveLarge(drive); else _SaveSmall(drive); }

static void _SaveAll(void) { IWMFlush(&iigs.iwm);for (int i = 0;i < DSK_DRIVES;i++) _Save(i); }

void DSKFlush(void) { _SaveAll();HRDFlush(); }

// *******************************************************************************************
//
//                                      Putting one in
//
// *******************************************************************************************

static bool _HasProDOS(const uint8_t *directory) {                                  // A volume's first block : none before, the next is 3, and its name
    return directory[0] == 0 && directory[1] == 0 && directory[2] == 3 && directory[3] == 0 && (directory[4] & 0xF0) == 0xF0;
}

static uint32_t _Long(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }

/**
 * @brief      Look for a header.
 */
bool DSKReadHeader(DSKFILE *f,const uint8_t *data,int size) {
    enum { IMAGE_HEADER = 64,KIND = 0x0C,FLAGS = 0x10,BLOCKS = 0x14,AT = 0x18,LENGTH = 0x1C };
    if (size >= IMAGE_HEADER && (memcmp(data,"2IMG",4) == 0 || memcmp(data,"GMI2",4) == 0)) { // (One program had it backwards,
        const uint32_t kind = _Long(data + KIND),at = _Long(data + AT),blocks = _Long(data + BLOCKS);
        uint32_t length = _Long(data + LENGTH);
        if (kind > DSKFILE_NIBBLES || at < IMAGE_HEADER || at >= (uint32_t)size) return false;
        if (kind == DSKFILE_PRODOS && blocks > 0 && blocks < 0x10000) length = blocks * IWM_BLOCK;  // and others have the length wrong.)
        f->kind = kind;f->at = at;f->size = (length == 0 || length > size - at) ? size - at : length;
        f->isProtected = data[FLAGS + 3] & 0x80;
        return true;
    }
    if (size % 256 == MAC_HEADER && data[0] == 0 && data[1] > 0 && data[1] < 64) {  // It has been on a Mac, and starts with its name there.
        f->at = MAC_HEADER;f->size = size - MAC_HEADER;f->isProtected = false;      // (Its kind is as it was, from its name.)
        return true;
    }
    if (size >= COPY_HEADER + IWM_SIZE && data[0] < 64 && data[82] == 1 && data[83] == 0 && data[64] == 0 && ((data[65] << 16) | (data[66] << 8) | data[67]) == IWM_SIZE) {
        f->kind = DSKFILE_PRODOS;f->at = COPY_HEADER;f->size = IWM_SIZE;f->isProtected = true; // (Its header has a sum of it all.)
        return true;
    }
    return false;
}

static bool _IsKind(const char *name,const char *kinds) {                           // kinds : each with its dot, and a space after it
    const char *type = strrchr(name,'.');
    const int n = (type == NULL) ? 0 : strlen(type);
    for (const char *p = kinds;n > 0 && *p != '\0';p = strchr(p,' ') + 1) if (strncasecmp(p,type,n) == 0 && p[n] == ' ') return true;
    return false;
}

/**
 * @return     The first drive that takes one of this size, or -1.
 */
static int _Suits(const char *name,const uint8_t *start,int size) {
    DSKFILE f = { DSKFILE_DOS,0,size,false };
    if (_IsKind(name,".woz .nib ")) return DSK_SMALL;
    if (!_IsKind(name,".2mg .po .do .dsk .hdv .dc .img .image ")) return -1;
    if (!DSKReadHeader(&f,start,size) && _IsKind(name,".2mg ")) return -1;
    if (f.kind == DSKFILE_NIBBLES) return DSK_SMALL;
    if (f.size == IWM_SIZE) return DSK_LARGE;
    if (f.size <= NIBBLES_SIZE && f.size > SECTORS_SIZE - SHORT_BY) return DSK_SMALL;
    return (f.size > SECTORS_SIZE) ? DSK_DRIVES : -1;
}

static bool _InsertLarge(int drive,const char *name,const uint8_t *data,int size,bool isLocked) {
    DSKFILE f = { DSKFILE_PRODOS,0,size,false };
    uint8_t *new = NULL;
    if (name[0] != '\0') {
        DSKReadHeader(&f,data,size);
        if (f.size != IWM_SIZE) return false;
        new = _Allocate(IWM_SIZE);
        if (new == NULL) return false;
        memcpy(new,data + f.at,IWM_SIZE);
    }
    _SaveAll();
    IWMInsert(&iigs.iwm,drive,new,f.isProtected || isLocked);
    free(large[drive]);
    large[drive] = new;starts[drive] = f.at;
    return true;
}

/**
 * @return     The volume that each sector says it is of. DOS starts by reading the rest of itself, and asks for the volume that it was put
 *             on. Its catalog can say another, if it was changed or copied from elsewhere.
 */
static int _Volume(const uint8_t *data,bool isDOS) {
    enum { START_AT = 0x100,TABLE_AT = START_AT + 0xE8 };                           // What DOS has at $B700, and in that, what it asks RWTS for
    const uint8_t *table = data + TABLE_AT;
    if (!isDOS) return USUAL_VOLUME;
    if (data[START_AT] == 0x8E && data[START_AT + 1] == 0xE9 && table[0] == 1 && table[1] == 0x60 && table[3] != 0) return table[3];
    const int volume = data[DOS_DIRECTORY * D2_TRACK_DATA + 6];
    return (volume != 0) ? volume : USUAL_VOLUME;
}

/**
 * @brief      A 5.25 inch disk's sectors, as they are on the disk.
 */
static uint8_t *_MakeTracks(const uint8_t *data,int size,int *kind) {
    static uint8_t sectors[D2_TRACK_DATA];
    uint8_t *tracks = _Allocate(NIBBLES_SIZE),*whole = _Allocate(SECTORS_SIZE);
    if (tracks == NULL || whole == NULL) { free(tracks);free(whole);return NULL; }
    memcpy(whole,data,(size > SECTORS_SIZE) ? SECTORS_SIZE : size);                 // (A copy that lost its last few bytes : they are 0.)
    if (_HasProDOS(whole + PRODOS_IN_ITS_OWN)) *kind = DSKFILE_PRODOS;
    else if (_HasProDOS(whole + PRODOS_IN_DOS)) *kind = DSKFILE_DOS;
    const uint8_t *dos = whole + DOS_DIRECTORY * D2_TRACK_DATA;                     // Its first catalog sector, and its version
    const bool isDOS = *kind == DSKFILE_DOS && dos[1] == DOS_DIRECTORY && dos[2] < D2_SECTORS && dos[3] == 3;
    const int volume = _Volume(whole,isDOS);
    for (int t = 0;t < D2_TRACKS;t++) {
        for (int s = 0;s < D2_SECTORS;s++) memcpy(sectors + s * 256,whole + t * D2_TRACK_DATA + orders[*kind][s] * 256,256);
        D2MakeTrack(tracks + t * D2_TRACK_SIZE,sectors,volume,t);
    }
    free(whole);
    return tracks;
}

static bool _InsertSmall(int drive,const char *name,const uint8_t *data,int size,bool isLocked) {
    D2DRIVE *d = &iigs.disk.drive[drive - DSK_SMALL];
    uint8_t *tracks = NULL;
    D2BITS *bits = NULL;
    DSKFILE f = { _IsKind(name,".nib ") ? DSKFILE_NIBBLES : _IsKind(name,".po ") ? DSKFILE_PRODOS : DSKFILE_DOS,0,size,false };
    if (name[0] != '\0' && _IsKind(name,".woz ")) {
        bits = _Allocate(sizeof(*bits));tracks = _Allocate(size);
        if (bits == NULL || tracks == NULL || !D2ReadWoz(bits,data,size)) { free(bits);free(tracks);return false; }
        memcpy(tracks,data,size);
        f.isProtected = true;
    } else if (name[0] != '\0') {
        DSKReadHeader(&f,data,size);
        if (f.size == NIBBLES_SIZE) f.kind = DSKFILE_NIBBLES;
        if (f.size > NIBBLES_SIZE || f.size < ((f.kind == DSKFILE_NIBBLES) ? NIBBLES_SIZE : SECTORS_SIZE - SHORT_BY + 1)) return false;
        if (f.kind != DSKFILE_NIBBLES) tracks = _MakeTracks(data + f.at,f.size,&f.kind);
        else if ((tracks = _Allocate(NIBBLES_SIZE)) != NULL) memcpy(tracks,data + f.at,NIBBLES_SIZE);
        if (tracks == NULL) return false;
    }
    _Save(drive);
    free(d->data);free(d->bits);
    const int halfTrack = d->halfTrack;
    memset(d,0,sizeof(*d));
    d->halfTrack = halfTrack;d->data = tracks;d->bits = bits;d->isProtected = f.isProtected || isLocked;
    d->trackSize = (f.kind == DSKFILE_NIBBLES) ? D2_TRACK_SIZE : D2_BUILT_SIZE;
    kinds[drive] = f.kind;starts[drive] = f.at;
    return true;
}

static bool _InsertData(int drive,const char *name,const uint8_t *data,int size,bool isLocked) {
    if (!((drive < DSK_SMALL) ? _InsertLarge(drive,name,data,size,isLocked) : _InsertSmall(drive,name,data,size,isLocked))) return false;
    snprintf(where[drive],sizeof(where[drive]),"%s",name);
    return true;
}

const char *MCHWhere(int drive) { return (drive < DSK_DRIVES) ? where[drive] : HRDWhere(drive - DSK_DRIVES); }

bool MCHInsert(int drive,const char *name) {
    if (drive >= DSK_DRIVES) return HRDInsert(drive - DSK_DRIVES,name);
    if (name[0] == '\0') return _InsertData(drive,"",NULL,0,false);
    if (strcmp(name,where[drive]) != 0) for (int i = 0;i < DSK_DRIVES;i++) if (strcmp(name,where[i]) == 0) return false; // (Not in two.)
    if (where[drive][0] != '\0') _SaveAll();
    int32_t h = STGIsAvailable() ? FSOpenMode((char *)name,FSMODE_READ) : -1;
    if (h < 0) return false;
    const int32_t size = FSSize(h);
    uint8_t *data = (size > 0 && size <= MOST_FILE) ? _Allocate(size) : NULL;
    const bool ok = data != NULL && FSRead(h,data,size) == size;
    FSClose(h);
    FSOBJECTINFO info;
    const bool isLocked = FSStatus((char *)name,&info) == 0 && info.isProtected;
    const bool isIn = ok && _Suits(name,data,size) / 2 * 2 == drive / 2 * 2 && _InsertData(drive,name,data,size,isLocked);
    free(data);
    return isIn;
}

int MCHStart(const char *name) {
    uint8_t start[128] = { 0 };
    int32_t h = STGIsAvailable() ? FSOpenMode((char *)name,FSMODE_READ) : -1;
    if (h < 0) return -1;
    const int size = FSSize(h);
    FSRead(h,start,sizeof(start));FSClose(h);
    const int drive = _Suits(name,start,size);
    return (drive >= 0 && MCHInsert(drive,name)) ? drive : -1;
}

int MCHStartData(const char *name,const uint8_t *data,int size) {
    const int drive = _Suits(name,data,size);
    if (drive < 0) return -1;
    return ((drive >= DSK_DRIVES) ? HRDInsertData(0,name,data,size) : _InsertData(drive,name,data,size,true)) ? drive : -1;
}

/**
 * @brief      Make an empty disk's file. It has no volume on it, so the IIgs offers to initialise it, but a 5.25 inch one is DOS 3.3's.
 */
bool MCHCreate(int drive,const char *name) {
    enum { FREE_AT = 0x38,VOLUME_AT = 6,PAIRS_AT = 0x27,LAST_AT = 0x30,SIZE_AT = 0x34 };
    if (drive >= DSK_DRIVES) return HRDCreate(name);
    const bool isLarge = drive < DSK_SMALL;
    uint8_t *track = calloc(1,D2_TRACK_DATA);
    int32_t h = (STGIsAvailable() && track != NULL) ? FSOpenMode((char *)name,FSMODE_CREATE | FSMODE_WRITE) : -1;
    bool ok = h >= 0;
    for (int t = 0;t < (isLarge ? IWM_SIZE / D2_TRACK_DATA : D2_TRACKS) && ok;t++) {
        memset(track,0,D2_TRACK_DATA);
        if (t == DOS_DIRECTORY && !isLarge) {
            track[1] = DOS_DIRECTORY;track[2] = D2_SECTORS - 1;track[3] = 3;track[VOLUME_AT] = USUAL_VOLUME;track[PAIRS_AT] = 122;
            track[LAST_AT] = DOS_DIRECTORY;track[LAST_AT + 1] = 1;track[SIZE_AT] = D2_TRACKS;track[SIZE_AT + 1] = D2_SECTORS;track[SIZE_AT + 3] = 1;
            for (int i = 1;i < D2_TRACKS;i++) if (i != DOS_DIRECTORY) track[FREE_AT + i * 4] = track[FREE_AT + i * 4 + 1] = 0xFF;
            for (int s = 2;s < D2_SECTORS;s++) { track[s * 256 + 1] = DOS_DIRECTORY;track[s * 256 + 2] = s - 1; }
        }
        ok = FSWrite(h,track,D2_TRACK_DATA) == D2_TRACK_DATA;
    }
    free(track);
    if (h >= 0) ok = FSClose(h) >= 0 && ok;
    return ok;
}

bool DSKInitialise(void) { return true; }

void DSKReset(void) { _SaveAll();D2Reset(&iigs.disk);IWMReset(&iigs.iwm);sw.diskReg = 0; }

void DSKUpdate(void) {
    HRDUpdate();
    for (int i = 0;i < IWM_DRIVES;i++) if (iigs.iwm.drive[i].wantsEject) MCHInsert(i,"");
    if (lastUsed == 0 || MCHNow() - lastUsed < SAVE_AFTER) return;
    lastUsed = 0;
    _SaveAll();
}

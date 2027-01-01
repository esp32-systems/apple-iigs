// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      menu.c
//      Purpose :   The menu : resetting, programs, cards, cartridges, and the settings.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Print Screen opens it, over the Apple's display, and the Apple stops (and is silent) while it is open.
//
//          Up, down                        Move
//          Return                          Do what is chosen, or change it
//          Left, right                     Change it
//          Print Screen or Escape          Close it
//
//      The keyboard's handler only puts keys in a queue. They are used by the task that runs the Apple, so
//      nothing changes in the middle of a frame. (From the Spectrum Next emulator's next_menu.c.)
//

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "menu.h"
#include "input.h"
#include "iigs_module.h"
#include "display_module.h"
#include "sound_module.h"
#include "storage_module.h"
#include "usb_keycodes.h"

#define COLUMNS         (40)                                                        // Characters across
#define ROWS            (28)                                                        // and down
#define FIRST_ROW       (2)                                                         // Of the items
#define VALUE_COLUMN    (24)                                                        // Where their values are
#define LIST_ROWS       (ROWS - FIRST_ROW - 2)                                      // Of the list of files
#define MAX_ENTRIES     (512)
#define SCALE           (3)                                                         // Pixel size
#define CELL_WIDTH      (6 * SCALE)                                                 // A character's size
#define CELL_HEIGHT     (8 * SCALE)
#define BOX_WIDTH       ((COLUMNS + 2) * CELL_WIDTH)                                // With a character's border
#define BOX_HEIGHT      ((ROWS + 2) * CELL_HEIGHT)
#define BOX_X           ((DSP_WIDTH - BOX_WIDTH) / 2)
#define BOX_Y           ((DSP_HEIGHT - BOX_HEIGHT) / 2)
#define KEYS            (16)                                                        // In the queue, a power of 2

#define COLOUR_BORDER   (0x404040)
#define COLOUR_PAPER    (0x101018)
#define COLOUR_INK      (0xFFFFFF)
#define COLOUR_TITLE    (0xFFD800)
#define COLOUR_OTHER    (0x808080)

typedef struct {
    const char *name;                                                               // NULL for a gap
    void (*value)(char *buffer,int size);                                           // What it is now, or NULL
    void (*change)(int direction);                                                  // Left (-1) or right (1), or NULL
    void (*choose)(void);                                                           // Return, or NULL : the same as right
} ITEM;

typedef struct {
    char name[FS_MAXFILENAMESIZE+1];
    bool isDirectory;
    bool isOther;                                                                   // Not one that this can use
} ENTRY;

static bool open = false;
static bool changed = false;                                                        // It needs drawing.
static bool settingsChanged = false;                                                // They need saving.
static bool wasPaused = false;                                                      // Before it was opened
static int selected = 0;
static uint8_t keyQueue[KEYS];                                                      // From the keyboard's handler
static uint32_t keysIn = 0,keysOut = 0;
static bool browsing = false;                                                       // Choosing a file
#define HARD            (DSK_DRIVES)
static int browsingFor = 0;                                                         // This drive, or HARD on
static ENTRY *entries = NULL;                                                       // What is in the directory
static int entryCount,entry,top;                                                    // How many, the one chosen, the first shown
static char directory[FS_MAXFILENAMESIZE+1] = "";                                   // Where it is looking
static char message[COLUMNS+1] = "";                                                // Said until the next key
static char text[ROWS][COLUMNS+1];                                                  // What is shown
static char shown[ROWS][COLUMNS];                                                   // What is on the display already
static uint8_t shownLit[ROWS];                                                         // and the row that is chosen
static bool drawBox = true;                                                         // None of it is

/**
 * @brief      A list that would start at the top of the storage starts in the computer's own directory, if there is one.
 */
static void _StartAtHome(void) {
    FSOBJECTINFO info;
    if (strcmp(directory,"/") == 0 && FSStatus("/software/apple-iigs",&info) >= 0 && info.isDirectory) strcpy(directory,"/software/apple-iigs");
}

static void _Open(void);
static void _Close(void);

// *******************************************************************************************
//
//                                      What it can do
//
// *******************************************************************************************

#define MEN_OWN_Print
static void _ChooseEntry(void);
static void _Draw(void);
static void _Open(void);
static void _Close(void);
static void _MenuKey(uint8_t code);
#include "menu_shared.h"

static void _Reset(void) { _Close();INPRestart(); }
static void _PressReset(void) { _Close();KEYHold(0);MCHPressReset(); }
static void _Panel(void) { _Close();ADBDeskManager(&iigs.adb); }

static void _DiskIn(int drive,char *buffer,int size) { snprintf(buffer,size,"%s",MCHWhere(drive)[0] ? _Last(MCHWhere(drive)) : "Empty"); }
static void _In0(char *buffer,int size) { _DiskIn(0,buffer,size); }
static void _In1(char *buffer,int size) { _DiskIn(1,buffer,size); }
static void _In2(char *buffer,int size) { _DiskIn(2,buffer,size); }
static void _In3(char *buffer,int size) { _DiskIn(3,buffer,size); }
static void _In4(char *buffer,int size) { _DiskIn(4,buffer,size); }
static void _In5(char *buffer,int size) { _DiskIn(5,buffer,size); }

static void _Speed(char *buffer,int size) {
    const int speed = MCHGetSpeed();
    if (speed > 1) snprintf(buffer,size,"%d times",speed);                          // (-speed or control.py)
    else snprintf(buffer,size,"%s",(speed == 0) ? "Flat out" : "Normal");
}
static void _ChangeSpeed(int direction) { MCHSetSpeed(MCHGetSpeed() == 1 ? 0 : 1); }

static void _Stereo(char *buffer,int size) { snprintf(buffer,size,"%s",SNDGetStereo() ? "Stereo" : "Mono"); }
static void _ChangeStereo(int direction) { SNDSetStereo(!SNDGetStereo()); }

static void _FastDisk(char *buffer,int size) { snprintf(buffer,size,"%s",MCHGetFastDisk() ? "Fast" : "Real"); }
static void _ChangeFastDisk(int direction) { MCHSetFastDisk(!MCHGetFastDisk()); }

static void _Monitor(char *buffer,int size) {
    static const char *names[PIC_MONITORS] = { "Colour","White","Green","Amber" };
    snprintf(buffer,size,"%s",names[PICGetMonitor()]);
}
static void _ChangeMonitor(int direction) { PICSetMonitor((PICGetMonitor() + direction + PIC_MONITORS) % PIC_MONITORS);VIDRedraw(); }

static void _Arrows(char *buffer,int size) { snprintf(buffer,size,"%s",KEYGetArrowStick() ? "Joystick" : "Keys"); }
static void _ChangeArrows(int direction) { KEYSetArrowStick(!KEYGetArrowStick()); }
static void _Keyboard(char *buffer,int size) { snprintf(buffer,size,"%s",KEYGetUK() ? "UK" : "US"); }
static void _ChangeKeyboard(int direction) { KEYSetUK(!KEYGetUK()); }

static void _Browse(int what);
static void _Browse0(void) { _Browse(0); }
static void _Browse1(void) { _Browse(1); }
static void _Browse2(void) { _Browse(2); }
static void _Browse3(void) { _Browse(3); }
static void _Browse4(void) { _Browse(4); }
static void _Browse5(void) { _Browse(5); }
static void _Turbo(char *buffer,int size) { snprintf(buffer,size,"%s",MCHGetTurbo() ? "Turbo" : "Real"); }
static void _ChangeTurbo(int direction) { MCHSetTurbo(!MCHGetTurbo()); }
static void _Model(char *buffer,int size) { snprintf(buffer,size,"%s",MCHModelName(MCHGetModel())); }

/**
 * @brief      Go on to the next model that has its ROMs, and say if one was passed over.
 */
static void _ChangeModel(int direction) {
    int model = MCHGetModel(),without = -1;
    do {
        model = (model + direction + MODELS) % MODELS;
        if (MCHMissingROMs(model)[0] == '\0') break;
        if (without < 0) without = model;
    } while (model != MCHGetModel());
    MCHSetModel(model);
    if (without >= 0) _Say("%s needs %s",MCHModelName(without),MCHMissingROMs(without)); else _Say("Restart it now");
}

static void _Memory(char *buffer,int size) {
    const int k = MCHGetMemory();
    if (k % 1024 == 0) snprintf(buffer,size,"%dM",k / 1024); else snprintf(buffer,size,"%dK",k);
}
static void _ChangeMemory(int direction) {
    static const int sizes[] = { 256,512,1024,1280,2048,4096,8192 };
    enum { SIZES = sizeof(sizes) / sizeof(sizes[0]) };
    int i = 0;
    while (i < SIZES - 1 && sizes[i] < MCHGetMemory()) i++;
    const int was = MCHGetMemory();
    do { i = (i + direction + SIZES) % SIZES;MCHSetMemory(sizes[i]); } while (MCHGetMemory() == was);
    _Say("Restart it now");
}

static void _Shape(char *buffer,int size) { snprintf(buffer,size,"%s",VIDGetShape() ? "Wide" : "Normal"); }
static void _ChangeShape(int direction) { VIDSetShape(!VIDGetShape()); }

static const ITEM items[] = {
    { "Restart",NULL,NULL,_Reset },
    { "Model",_Model,_ChangeModel,NULL },
    { "Memory",_Memory,_ChangeMemory,NULL },
    { "Control-Reset",NULL,NULL,_PressReset },
    { "Control Panel",NULL,NULL,_Panel },
    { NULL,NULL,NULL,NULL },
    { "3.5\" drive 1",_In0,NULL,_Browse0 },
    { "3.5\" drive 2",_In1,NULL,_Browse1 },
    { "5.25\" drive 1",_In2,NULL,_Browse2 },
    { "5.25\" drive 2",_In3,NULL,_Browse3 },
    { "Hard disk 1",_In4,NULL,_Browse4 },
    { "Hard disk 2",_In5,NULL,_Browse5 },
    { "Disk speed",_FastDisk,_ChangeFastDisk,NULL },
    { NULL,NULL,NULL,NULL },
    { "CPU",_Turbo,_ChangeTurbo,NULL },
    { "Speed",_Speed,_ChangeSpeed,NULL },
    { "Volume",_Volume,_ChangeVolume,NULL },
    { "Sound",_Stereo,_ChangeStereo,NULL },
    { "Monitor",_Monitor,_ChangeMonitor,NULL },
    { "Shape",_Shape,_ChangeShape,NULL },
    { NULL,NULL,NULL,NULL },
    { "Arrow keys",_Arrows,_ChangeArrows,NULL },
    { "PC keyboard",_Keyboard,_ChangeKeyboard,NULL },
    { "Close",NULL,NULL,_Close }
};

#define ITEMS           ((int)(sizeof(items) / sizeof(ITEM)))

// *******************************************************************************************
//
//                                       Choosing a file
//
// *******************************************************************************************

//
//      It lists the directories, the disks, "(none)", and a new one. The IIgs isn't reset.
//
#define NOTHING_IN      "(none)"
#define NEW_ONE         "(make an empty one here)"

static bool _IsWanted(const char *name) {
    static const char *large[] = { ".2mg",".po",".dsk",".do",".dc",".img",".image",NULL },*small[] = { ".dsk",".do",".po",".nib",".2mg",".woz",NULL };
    static const char *hard[] = { ".hdv",".po",".2mg",".img",".image",NULL };
    const char *type = strrchr(name,'.');
    for (const char **t = (browsingFor >= HARD) ? hard : (browsingFor >= DSK_SMALL) ? small : large;type != NULL && *t != NULL;t++) if (strcasecmp(type,*t) == 0) return true;
    return false;
}

static void _ReadDirectory(void) {
    entryCount = entry = top = 0;
    _AddEntry(NOTHING_IN,false);_AddEntry(NEW_ONE,false);
    if (strcmp(directory,"/") != 0) _AddEntry("..",true);
    int first = entryCount;
    int32_t h = FSOpenDirectory(directory);
    if (h < 0) return;
    FSOBJECTINFO info;
    int32_t e;
    while (entryCount < MAX_ENTRIES && ((e = FSReadDirectory(h,&info)) == 0 || e == FSERR_BADNAME)) {
        if (e != 0 || info.name[0] == '.' || info.isHidden) continue;
        _AddFound(info.name,info.isDirectory,_IsWanted(info.name));
    }
    FSCloseDirectory(h);
    qsort(entries + first,entryCount - first,sizeof(ENTRY),_Compare);
}

static void _Browse(int what) {
    if (!STGIsAvailable()) { _Say("There is no storage");return; }
    if (entries == NULL) entries = malloc(sizeof(ENTRY) * MAX_ENTRIES);
    if (entries == NULL) { _Say("There is no memory for it");return; }
    const char *last = MCHWhere(what);
    for (int i = 0;i < ALL_DRIVES && last[0] == '\0';i++) last = MCHWhere(i);
    snprintf(directory,sizeof(directory),"%s",(last[0] == '/') ? last : "/");       // It starts where the last one is.
    char *slash = strrchr(directory,'/');
    slash[(slash == directory) ? 1 : 0] = '\0';
    _StartAtHome();
    browsing = true;browsingFor = what;
    _ReadDirectory();
}

/**
 * @brief      Make an empty disk or hard disk in this directory. Its name is new.dsk, or new2.dsk and so on if that is there.
 */
static bool _Create(char *name) {
    FSOBJECTINFO info;
    for (int n = 1;n < 100;n++) {
        char number[4] = "";
        if (n > 1) snprintf(number,sizeof(number),"%d",n);
        const int length = snprintf(name,FS_MAXFILENAMESIZE+1,"%s/new%s%s",directory[1] ? directory : "",number,(browsingFor >= HARD) ? ".hdv" : (browsingFor >= DSK_SMALL) ? ".dsk" : ".po");
        if (length > FS_MAXFILENAMESIZE) return false;
        if (FSStatus(name,&info) == 0) continue;
        return MCHCreate(browsingFor,name);
    }
    return false;
}

/**
 * @brief      Return, on the list.
 */
static void _ChooseEntry(void) {
    if (entryCount == 0) return;
    ENTRY *e = &entries[entry];
    if (e->isOther) { _Say("That file can't be used here");return; }
    char name[FS_MAXFILENAMESIZE+1];
    if (e->isDirectory && strcmp(e->name,"..") == 0) {                              // Up a directory
        char *slash = strrchr(directory,'/');
        slash[slash == directory ? 1 : 0] = '\0';
        _ReadDirectory();
        return;
    }
    if (strlen(directory) + strlen(e->name) + 1 > FS_MAXFILENAMESIZE) { _Say("The name is too long");return; }
    strcpy(name,directory);
    if (name[1] != '\0') strcat(name,"/");
    strcat(name,e->name);
    if (e->isDirectory) { strcpy(directory,name);_ReadDirectory();return; }         // Into one
    if (strcmp(e->name,NOTHING_IN) == 0) name[0] = '\0';
    if (strcmp(e->name,NEW_ONE) == 0 && !_Create(name)) { _Say("It can't be made");return; }
    if (!MCHInsert(browsingFor,name)) { _Say("It can't be used");return; }
    settingsChanged = true;browsing = false;
}

// *******************************************************************************************
//
//                                         Drawing
//
// *******************************************************************************************

static void _Print(int row,int column,const char *s) {
    for (;*s != '\0' && column < COLUMNS;column++) text[row][column] = *s++;
}

/**
 * @brief      Work out what is shown, and draw it.
 */
static void _Draw(void) {
    static const char *titles[] = { "3.5\" drive 1","3.5\" drive 2","5.25\" drive 1","5.25\" drive 2","Hard disk 1","Hard disk 2" };
    const char *title = browsing ? titles[browsingFor] : "Apple IIgs";
    memset(text,' ',sizeof(text));
    for (int row = 0;row < ROWS;row++) text[row][COLUMNS] = '\0';
    _Print(0,(COLUMNS - (int)strlen(title)) / 2,title);
    if (browsing) {
        _Print(1,0,directory);
        if (entry < top) top = entry;
        if (entry >= top + LIST_ROWS) top = entry - LIST_ROWS + 1;
        for (int i = 0;i < LIST_ROWS && top + i < entryCount;i++) {
            _Print(FIRST_ROW + i,1,entries[top + i].name);
            int length = strlen(entries[top + i].name);
            if (entries[top + i].isDirectory) _Print(FIRST_ROW + i,length + 1,"/");
        }
        if (entryCount == 0) _Print(FIRST_ROW,1,"Nothing here");
    }
    for (int i = 0;i < ITEMS && !browsing;i++) {
        if (items[i].name == NULL) continue;
        _Print(FIRST_ROW + i,1,items[i].name);
        if (items[i].value != NULL) {
            char value[COLUMNS+1];
            items[i].value(value,sizeof(value));
            int column = COLUMNS - (int)strlen(value),first = strlen(items[i].name) + 2;
            if (column > VALUE_COLUMN) column = VALUE_COLUMN;                       // A long one starts further left
            _Print(FIRST_ROW + i,column < first ? first : column,value);
        }
    }
    _Print(ROWS - 2,(COLUMNS - (int)strlen(message)) / 2,message);
    const char *prompt = browsing ? "RETURN chooses, ESC goes back" : "RETURN or arrows change, ESC closes";
    _Print(ROWS - 1,(COLUMNS - (int)strlen(prompt)) / 2,prompt);

    uint8_t *fb = DSPGetFrameBuffer();
    if (fb == NULL) return;
    if (drawBox) DSPFillRect(BOX_X,BOX_Y,BOX_WIDTH,BOX_HEIGHT,COLOUR_BORDER);
    for (int row = 0;row < ROWS;row++) {                                            // Only what has changed, or it flashes
        const bool lit = row == FIRST_ROW + (browsing ? entry - top : selected);
        const bool isOther = _IsOther(row);
        const uint8_t look = lit | (isOther << 1);
        if (!drawBox && look == shownLit[row] && memcmp(shown[row],text[row],COLUMNS) == 0) continue;
        memcpy(shown[row],text[row],COLUMNS);shownLit[row] = look;
        const uint32_t ink = isOther ? COLOUR_OTHER : lit ? COLOUR_PAPER : (row == 0) ? COLOUR_TITLE : COLOUR_INK,paper = lit ? COLOUR_INK : COLOUR_PAPER;
        for (int column = 0;column < COLUMNS;column++) _DrawCharacter(fb,column,row,text[row][column],ink,paper);
        if (!drawBox) DSPFlush(BOX_Y + (row + 1) * CELL_HEIGHT,CELL_HEIGHT);
    }
    if (drawBox) DSPFlush(BOX_Y,BOX_HEIGHT);
    drawBox = false;
}

// *******************************************************************************************
//
//                              Opening, closing, and its keys
//
// *******************************************************************************************

static void _Open(void) {
    if (open) return;
    open = changed = drawBox = true;browsing = false;selected = 0;message[0] = '\0';
    wasPaused = MCHIsPaused();
    MCHPause(true);SNDMute(true);
}

static void _Close(void) {
    if (!open) return;
    open = browsing = false;
    if (settingsChanged && !SETSave()) LOG("Can't save the settings");
    settingsChanged = false;
    MCHPause(wasPaused);SNDMute(wasPaused);
    if (DSPGetFrameBuffer() != NULL) {                                              // (The picture may not cover it.)
        DSPFillRect(BOX_X,BOX_Y,BOX_WIDTH,BOX_HEIGHT,0);
        DSPFlush(BOX_Y,BOX_HEIGHT);
    }
    MCHDrawNextFrame();                                                            // (All of it)
}

static void _Close(void);
#include "menu_keys_shared.h"

void MENClose(void) { _Close(); }


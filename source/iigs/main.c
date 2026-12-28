// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   Apple IIgs emulator
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The options are in help.txt, which --help shows.
//

#include "iigs.h"
#include "iigs_module.h"
#include "control_module.h"
#include "network_module.h"
#include "input.h"
#include "menu.h"
#ifdef CPU_DEBUGGER
#include "c816_debugger.h"
#endif
#include <string.h>
#include <strings.h>
#include <stdlib.h>

#define FLAT_OUT_US     (14000)
#define REPORT_FRAMES   (500)
#define MOST_LOADED     (33 * 1024 * 1024)

static ROMFILE roms[MCH_ROMS + 1] = {                                               // In iigs_module.h's order, with MAME's names. Which are needed depends on the model
    { "341-0728",0x20000,true },{ "341-0748",0x20000,true },{ "342-0077-b",0x20000,true },{ "344s0047.bin",0x4000,true },
    { "341s0632-2.bin",0x1000,true },{ "341s0345.bin",0xC00,true },{ NULL }
};
static bool isModelAsked = false;                                                   // With -model
static int speed = -1;
static FILE *samples = NULL;                                                        // -samples
static uint32_t framesWanted = 0;
static const char *pictureFile = NULL,*dumpFile = NULL,*loadFile = NULL,*startFile = NULL,*text = NULL;
static bool wantsState = false;                                                     // -state
static int shotsEach = 0;                                                           // -shots
static const char *shotsFile = NULL;

static void _SetModel(const char *name) {
    static const char *names[MODELS] = { "rom01","rom03" };
    for (int i = 0;i < MODELS;i++) if (strcasecmp(name,names[i]) == 0) { MCHSetModel(i);isModelAsked = true;return; }
    LOG("There is no %s : it can be rom01 or rom03",name);
}

static void _Options(void) {
    static const char *const drives[ALL_DRIVES] = { "-1","-2","-s1","-s2","-h1","-h2","-h3","-h4" };
    for (int i = 0;i < COMArgumentCount();i++) {
        const char *option = COMArgument(i),*value = COMArgument(i + 1);
        #ifdef CPU_DEBUGGER
        if (strcmp(option,"-debug") == 0) DBGStartStopped();
        #endif
        if (strcmp(option,"-turbo") == 0) MCHSetTurbo(true);
        if (strcmp(option,"-realdisk") == 0) MCHSetFastDisk(false);
        if (strcmp(option,"-stereo") == 0) SNDSetStereo(true);
        if (strcmp(option,"-state") == 0) wantsState = true;
        if (value == NULL) continue;
        if (strcmp(option,"-model") == 0) _SetModel(value);
        if (strcmp(option,"-memory") == 0) MCHSetMemory(atoi(value));
        if (strcmp(option,"-shape") == 0) VIDSetShape(atoi(value));
        if (strcmp(option,"-shots") == 0) { shotsEach = atoi(value);shotsFile = COMArgument(i + 2); }
        if (strcmp(option,"-speed") == 0) speed = atoi(value);
        if (strcmp(option,"-frames") == 0) framesWanted = atoi(value);
        if (strcmp(option,"-screenshot") == 0) pictureFile = value;
        if (strcmp(option,"-dump") == 0) dumpFile = value;
        if (strcmp(option,"-type") == 0) text = value;
        if (strcmp(option,"-do") == 0) INPSetActions(value);
        if (strcmp(option,"-load") == 0) loadFile = value;
        if (strcmp(option,"-start") == 0) startFile = value;
        if (strcmp(option,"-samples") == 0) samples = fopen(value,"wb");
        for (int d = 0;d < ALL_DRIVES;d++) if (strcmp(option,drives[d]) == 0 && !MCHInsert(d,value)) LOG("%s can't be used there",value);
    }
}

/**
 * @brief      -load : a disk from the PC.
 */
static bool _Load(void) {
    FILE *f = fopen(loadFile,"rb");
    uint8_t *data = (f == NULL) ? NULL : malloc(MOST_LOADED);
    const int size = (data == NULL) ? 0 : (int)fread(data,1,MOST_LOADED,f);
    if (f != NULL) fclose(f);
    const char *name = strrchr(loadFile,'/');
    const bool ok = size > 0 && MCHStartData((name == NULL) ? loadFile : name + 1,data,size) >= 0;
    free(data);
    return ok;
}

/**
 * @brief      Only the ROMs of the model that is chosen have to be there. If they aren't, use the other if it has its own, unless this
 *             one was asked for. If there is none, wait for them.
 *
 * @return     false : they aren't coming.
 */
static bool _CheckROMs(void) {
    if (MCHMissingROMs(MCHGetModel())[0] == '\0') return true;
    const int other = 1 - MCHGetModel();
    if (!isModelAsked && MCHMissingROMs(other)[0] == '\0') { LOG("There are no ROMs for the %s",MCHModelName(MCHGetModel()));MCHSetModel(other);return true; }
    const char *missing = MCHMissingROMs(MCHGetModel());
    for (int i = 0;i < MCH_ROMS;i++) if (strstr(missing,roms[i].name) != NULL) roms[i].isOptional = false;
    CTLSetWaiting(true);
    if (!ROMLoad(MCH_PATH,roms,CTLUpdate)) return false;
    MCHSetROMs(roms);
    CTLSetWaiting(false);
    return true;
}

static void _ShowState(void) {
    printf("A %04X X %04X Y %04X S %04X D %04X DBR %02X P %02X E %d%s%s line %d\n",c816.a,c816.x,c816.y,c816.s,c816.d,c816.dbr,c816.p,c816.e,
           c816.waiting ? " waiting" : "",c816.stopped ? " stopped" : "",MCHGetLine());
    uint32_t a = (c816.pbr << 16) | c816.pc;
    int flags = c816.p;
    for (int i = 0;i < 12;i++) {
        char line[48];
        const int size = C816Disassemble(a,&flags,MEMPeek,line);
        printf("%06X %s\n",(unsigned)a,line);
        a = (a & 0xFF0000) | ((a + size) & 0xFFFF);
    }
    printf("Stack");
    for (int i = 1;i < 24;i++) printf(" %02X",MEMPeek((c816.s + i) & 0xFFFF));
    uint8_t switches[64];
    const int count = MCHGetSwitches(switches);
    printf("\nSwitches");
    for (int i = 0;i < count;i++) printf(" %02X",switches[i]);
    printf("\n");
    for (int line = 0;line < 24;line++) {                                           // What is on the text screen
        for (int i = 0;i < 80;i++) {
            const int at = 0x400 + (line & 7) * 0x80 + (line >> 3) * 40 + ((switches[6]) ? i / 2 : i);
            if (!switches[6] && i >= 40) break;
            uint8_t c = MEMSlow()[at + ((switches[6] && !(i & 1)) ? 0x10000 : 0)] & 0x7F;
            putchar((c < 0x20) ? c + 0x40 : (c == 0x7F) ? ' ' : c);
        }
        putchar('\n');
    }
}

static bool _WritePicture(const char *name) {
    FILE *f = fopen(name,"wb");
    if (f == NULL) { LOG("Can't write %s",name);return false; }
    fprintf(f,"P6\n%d %d\n255\n",DSP_WIDTH,DSP_HEIGHT);
    const uint8_t *p = DSPGetFrameBuffer();
    for (int i = 0;i < DSP_WIDTH * DSP_HEIGHT;i++,p += 3) { fputc(p[2],f);fputc(p[1],f);fputc(p[0],f); }
    return fclose(f) == 0;
}

static bool _SavePicture(void) {
    VIDRedraw();MCHRunFrame(true);
    return _WritePicture(pictureFile);
}

static void _Shots(uint32_t frame) {                                                // -shots : the one after this is drawn too
    if (shotsFile == NULL || shotsEach <= 0) return;
    if ((frame + 1) % shotsEach == 0) MCHDrawNextFrame();
    if (frame % shotsEach != 0) return;
    char name[256];
    const char *place = strchr(shotsFile,'%');
    if (place == NULL) return;
    snprintf(name,sizeof(name),"%.*s%u%s",(int)(place - shotsFile),shotsFile,(unsigned)frame,place + 1);
    _WritePicture(name);
}

static bool _SaveMemory(void) {
    FILE *f = fopen(dumpFile,"wb");
    uint32_t size;
    if (f == NULL) { LOG("Can't write %s",dumpFile);return false; }
    fwrite(MEMFast(&size),1,0x20000,f);fwrite(MEMSlow(),1,0x20000,f);
    return fclose(f) == 0;
}

static void _SaveSamples(void) {                                                    // -samples : a frame's
    static int16_t *buffer = NULL;
    if (buffer == NULL) buffer = malloc(2 * 2048 * sizeof(int16_t));
    for (int count = (buffer != NULL);count > 0;) { count = AUDTake(buffer,2048);fwrite(buffer,4,count,samples); }
}

int MAINPROGRAM(void) {
    MCHTakeMemory();                                                                // (First. MCHInitialise() says if it failed.)
    STGInitialise();
    DSPInitialise();
    HIDInitialise();
    SNDInitialise();
    NETInitialise();
    if (!MCHInitialise()) { LOG("Not enough memory");return 1; }
    if (!ROMLoad(MCH_PATH,roms,CTLUpdate)) return 1;
    MCHSetROMs(roms);
    const bool hasSound = AUDInitialise(SNDGetSampleFrequency());
    INPInitialise();
    #ifdef CPU_DEBUGGER
    DBGSetIdle(CTLUpdate);
    #endif
    SETSetVolume(SETGetVolume());
    SETLoad();
    _Options();
    if (hasSound && samples == NULL) SNDSetSource(AUDFill);
    if (loadFile != NULL && !_Load()) { LOG("%s can't be used",loadFile);return 1; }
    if (startFile != NULL && MCHStart(startFile) < 0) { LOG("%s can't be started",startFile);if (framesWanted != 0) return 1; }
    if (!_CheckROMs()) return 1;
    INPRestart();
    if (text != NULL) INPTypeWhenReady(text);
    if (speed >= 0) MCHSetSpeed(speed);
    LOG("Apple IIgs started");
    MCHSTATISTICS *s = MCHGetStatistics(),last = *s;
    while (COMAppRunning()) {
        const uint64_t from = COMClockMicroseconds();
        bool enough = false;
        CTLUpdate();
        if (CTLHasStarted()) MENClose();
        if (MENUpdate()) { COMUpdate();continue; }
        INPUpdate();
        while (MCHUpdate()) {
            INPFrame();
            _Shots(s->frames);
            if (samples != NULL) _SaveSamples();
            enough = framesWanted != 0 && s->frames >= framesWanted;
            if (s->frames % REPORT_FRAMES == 0 && framesWanted == 0) {
                LOG("%d%% busy, %d of %d drawn, %dus out of step",
                    (int)((s->busy - last.busy) * 100 / ((uint64_t)REPORT_FRAMES * MCH_FRAME_US)),
                    (int)(s->drawn - last.drawn),REPORT_FRAMES,s->outOfStep);
                last = *s;
            }
            if (enough || !MCHIsFlatOut() || COMClockMicroseconds() - from >= FLAT_OUT_US) break;
        }
        if (enough) break;
        COMUpdate();
    }
    DSKFlush();MCHSaveBattery();
    if (samples != NULL) fclose(samples);
    if (wantsState) _ShowState();
    if (pictureFile != NULL && !_SavePicture()) return 1;
    if (dumpFile != NULL && !_SaveMemory()) return 1;
    return 0;
}

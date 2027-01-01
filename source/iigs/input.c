// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      input.c
//      Purpose :   The keyboard's handler, and what isn't the Apple's
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Ctrl-F11        The menu
//      Ctrl-Escape     Turn it off and on (with Left Alt too, it is the IIgs's own way to the Control Panel)
//      Ctrl-F12        Turbo
//
//      -do is for tests : "300:t/PRINT 1 400:m/20,-5 410:b/1 420:b/0" types at frame 300, moves the mouse at 400, and presses its
//      button at 410. The rest are p (the Control Panel), k/<code> (types that character, in hex), j/<bits> (the joystick),
//      r/<bits> (Control-Reset, with 1 Command and 2 Option) and h/<bits> (holds those for a second). In what is typed _ is a space,
//      and | is Return.
//

#include <stdlib.h>
#include <string.h>
#include "iigs.h"
#include "iigs_module.h"
#include "usb_keycodes.h"
#include "input.h"
#include "menu.h"
#ifdef CPU_DEBUGGER
#include "c816_debugger.h"
#endif

#define CTRL            (0x11)                                                      // Either
#define ALT             (0x04)                                                      // The left one
#define READY_FRAMES    (240)                                                       // It is at the prompt by now.

static volatile bool resetWanted = false,turboWanted = false;
static char *toType = NULL;
static int waitFrames = 0;
static const char *actions = NULL;                                                  // What is left of -do

/**
 * @brief      A key has gone down or up. (This is in the keyboard's task.)
 */
static void _KeyChanged(uint8_t code,uint8_t modifiers,bool isDown) {
    if (isDown && MENKey(code)) return;
    #ifdef CPU_DEBUGGER
    if (isDown) DBGKeyPressed(code);
    #endif
    if (code == KEY_ESC && (modifiers & CTRL) && !(modifiers & ALT)) { resetWanted |= isDown;return; }
    if (code == KEY_F12 && (modifiers & CTRL)) { turboWanted |= isDown;return; }
    KEYPressed(code,modifiers,isDown);
}

void INPInitialise(void) { KBDSetKeyHandler(_KeyChanged); }

void INPTypeWhenReady(const char *text) {
    free(toType);
    toType = strdup(text);
    waitFrames = 0;
    char *to = toType;
    for (const char *p = text;*p != '\0' && toType != NULL;p++) if (p[0] == '\\' && p[1] == 'n') { *to++ = '\n';p++; } else *to++ = *p;
    if (toType != NULL) *to = '\0';
}

void INPRestart(void) { free(toType);toType = NULL;MCHReset(); }

void INPSetActions(const char *text) { actions = text; }

/**
 * @brief      Do one of -do's.
 */
static void _Do(char what,const char *with) {
    static int buttons = 0;
    int a = strtol(with,NULL,(what == 'k') ? 16 : 0),b = (strchr(with,',') != NULL) ? atoi(strchr(with,',') + 1) : 0;
    char text[128];
    switch (what) {
        case 't': {
            snprintf(text,sizeof(text),"%s",with);
            for (char *p = text;*p != '\0';p++) if (*p == '_') *p = ' '; else if (*p == '|') *p = '\n';
            KEYType(text);
            break;
        }
        case 'k': text[0] = a;text[1] = '\0';KEYType(text);break;
        case 'm': KEYMoveMouse(a,b,buttons);break;
        case 'b': buttons = a;KEYMoveMouse(0,0,a);break;
        case 'j': KEYHoldStick(0,a);break;
        case 'p': ADBDeskManager(&iigs.adb);break;
        case 'h': KEYHold(a);break;
        case 'r': KEYHold(a);MCHPressReset();break;
        default: LOG("-do has no %c",what);
    }
}

static void _Actions(uint32_t frame) {
    while (actions != NULL && *actions != '\0') {
        char *p,with[128];
        const uint32_t at = strtoul(actions,&p,10);
        if (*p != ':' || p[1] == '\0') { LOG("-do makes no sense at %s",actions);actions = NULL;return; }
        if (frame < at) return;
        const char what = p[1];
        const char *end = strchr(p,' '),*from = (p[2] == '/') ? p + 3 : p + 2;
        if (end == NULL) end = p + strlen(p);
        snprintf(with,sizeof(with),"%.*s",(int)(end - from),from);
        _Do(what,with);
        actions = (*end == ' ') ? end + 1 : end;
    }
}

void INPFrame(void) {
    _Actions(MCHGetStatistics()->frames);
    if (toType == NULL || ++waitFrames < READY_FRAMES) return;
    KEYType(toType);
    free(toType);toType = NULL;
}

void INPUpdate(void) {
    if (turboWanted) { turboWanted = false;MCHSetTurbo(!MCHGetTurbo()); }
    if (resetWanted) { resetWanted = false;INPRestart(); }
}

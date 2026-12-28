// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      iigs_keyboard.c
//      Purpose :   The Apple IIgs's keyboard and mouse, and its joysticks
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A PC's keys give what is on them, and :
//
//          Left Alt        Command (Open Apple), the first button      F12     RESET (it is always Control-Reset)
//          Right Alt       Option, the second                          F11     Control-Command-Escape : the Control Panel
//          Backspace       Delete                                      Caps Lock starts off
//

#include <string.h>
#include "iigs_local.h"
#include "keyboard_module.h"
#include "hid_module.h"
#include "usb_keycodes.h"

#define MOD_CTRL        (0x11)
#define MOD_SHIFT       (0x22)
#define MOD_COMMAND     (0x04)
#define MOD_OPTION      (0x40)
#define QUEUE           (16)                                                        // A power of 2
#define REPEAT_AFTER    (32)                                                        // Frames
#define REPEAT_EACH     (4)
#define TYPE_WAIT       (3)                                                         // Frames between the last one being read and the next
#define STICKS          (2)
#define MIDDLE          (127)
#define DEAD            (12)                                                        // Of a stick's 127
#define ESCAPE          (27)
#define HOLD_FRAMES     (60)

static const struct { uint8_t key,normal,shifted[2]; } keyMap[] = {                 // shifted on a US keyboard, and a UK one
    { KEY_1,'1',{ '!','!' } },{ KEY_2,'2',{ '@','"' } },{ KEY_3,'3',{ '#','#' } },{ KEY_4,'4',{ '$','$' } },{ KEY_5,'5',{ '%','%' } },
    { KEY_6,'6',{ '^','^' } },{ KEY_7,'7',{ '&','&' } },{ KEY_8,'8',{ '*','*' } },{ KEY_9,'9',{ '(','(' } },{ KEY_0,'0',{ ')',')' } },
    { KEY_MINUS,'-',{ '_','_' } },{ KEY_EQUAL,'=',{ '+','+' } },{ KEY_LEFTBRACE,'[',{ '{','{' } },{ KEY_RIGHTBRACE,']',{ '}','}' } },
    { KEY_SEMICOLON,';',{ ':',':' } },{ KEY_APOSTROPHE,'\'',{ '"','@' } },{ KEY_GRAVE,'`',{ '~','~' } },{ KEY_BACKSLASH,'\\',{ '|','|' } },
    { KEY_HASHTILDE,'#',{ '~','~' } },{ KEY_102ND,'\\',{ '|','|' } },{ KEY_COMMA,',',{ '<','<' } },{ KEY_DOT,'.',{ '>','>' } },
    { KEY_SLASH,'/',{ '?','?' } },{ KEY_SPACE,' ',{ ' ',' ' } },{ KEY_ENTER,13,{ 13,13 } },{ KEY_ESC,ESCAPE,{ ESCAPE,ESCAPE } },
    { KEY_TAB,9,{ 9,9 } },{ KEY_BACKSPACE,127,{ 127,127 } },{ KEY_DELETE,127,{ 127,127 } },
    { KEY_LEFT,8,{ 8,8 } },{ KEY_RIGHT,21,{ 21,21 } },{ KEY_UP,11,{ 11,11 } },{ KEY_DOWN,10,{ 10,10 } }
};
#define KEYS            ((int)(sizeof(keyMap) / sizeof(keyMap[0])))

static const struct { uint8_t key,is; } padMap[] = {                                // The number pad's
    { KEY_KP0,'0' },{ KEY_KP1,'1' },{ KEY_KP2,'2' },{ KEY_KP3,'3' },{ KEY_KP4,'4' },{ KEY_KP5,'5' },{ KEY_KP6,'6' },{ KEY_KP7,'7' },{ KEY_KP8,'8' },
    { KEY_KP9,'9' },{ KEY_KPDOT,'.' },{ KEY_KPPLUS,'+' },{ KEY_KPMINUS,'-' },{ KEY_KPASTERISK,'*' },{ KEY_KPSLASH,'/' },{ KEY_KPENTER,13 }
};
#define PAD_KEYS        ((int)(sizeof(padMap) / sizeof(padMap[0])))

static struct { uint8_t code,modifiers; } queue[QUEUE];                             // From the keyboard's task
static uint32_t in = 0,out = 0;
static bool isCaps = false;
static int isUK = true,isArrowStick = false,alsoHeld = 0,holdFrames = 0;

int KEYGetUK(void) { return isUK; }
void KEYSetUK(int on) { isUK = on; }
int KEYGetArrowStick(void) { return isArrowStick; }
void KEYSetArrowStick(int on) { isArrowStick = on; }
void KEYHold(int which) { alsoHeld = which;holdFrames = HOLD_FRAMES; }

void KEYPressed(uint8_t code,uint8_t modifiers,bool isDown) {
    if (!isDown || in - __atomic_load_n(&out,__ATOMIC_ACQUIRE) >= QUEUE) return;
    queue[in % QUEUE].code = code;queue[in % QUEUE].modifiers = modifiers;
    __atomic_store_n(&in,in + 1,__ATOMIC_RELEASE);
}

static bool _IsArrow(uint8_t code) { return code == KEY_LEFT || code == KEY_RIGHT || code == KEY_UP || code == KEY_DOWN; }

static bool _IsOnPad(uint8_t code) {
    for (int i = 0;i < PAD_KEYS;i++) if (padMap[i].key == code) return true;
    return false;
}

/**
 * @return     The character that a key gives, or -1.
 */
static int _Character(uint8_t code,uint8_t modifiers) {
    const bool isShift = modifiers & MOD_SHIFT;
    int c = -1;
    if (isArrowStick && _IsArrow(code)) return -1;
    if (code >= KEY_A && code <= KEY_Z) c = code - KEY_A + ((isShift || isCaps) ? 'A' : 'a');
    for (int i = 0;i < KEYS && c < 0;i++) if (keyMap[i].key == code) c = isShift ? keyMap[i].shifted[isUK] : keyMap[i].normal;
    for (int i = 0;i < PAD_KEYS && c < 0;i++) if (padMap[i].key == code) c = padMap[i].is;
    if ((modifiers & MOD_CTRL) && c >= '@' && c < 127) c &= 0x1F;
    return c;
}

static uint8_t _Modifiers(uint8_t m,bool isOnPad) {                                 // As $C025 has them
    return ((m & MOD_SHIFT) ? ADB_SHIFT : 0) | ((m & MOD_CTRL) ? ADB_CONTROL : 0) | (isCaps ? ADB_CAPS : 0) | (isOnPad ? ADB_KEYPAD : 0)
         | (((m & MOD_COMMAND) || (alsoHeld & 1)) ? ADB_COMMAND : 0) | (((m & MOD_OPTION) || (alsoHeld & 2)) ? ADB_OPTION : 0);
}

// *******************************************************************************************
//
//                                          Typing
//
// *******************************************************************************************

static char typing[512];
static int typeAt = -1,typeFrame = 0;                                               // -1 : not typing

void KEYType(const char *text) { strncpy(typing,text,sizeof(typing) - 1);typeAt = typeFrame = 0; }
bool KEYIsTyping(void) { return typeAt >= 0; }

static bool _IsWaiting(void) { return ADBReadKey(&iigs.adb) & 0x80; }               // It hasn't had the last.

/**
 * @brief      Give it the next, when it has had the last. So a slow program loses none.
 */
static void _Type(void) {
    if (typeAt < 0 || _IsWaiting() || ++typeFrame < TYPE_WAIT) return;
    const uint8_t c = typing[typeAt++];
    typeFrame = 0;
    if (c == '\0') typeAt = -1; else ADBKey(&iigs.adb,(c == '\n') ? 13 : c,_Modifiers(0,false));
}

// *******************************************************************************************
//
//                                         Joysticks
//
// *******************************************************************************************

static uint8_t held[STICKS];                                                        // control.py's

void KEYHoldStick(int n,int bits) { held[n] = bits; }

static int _Position(int stick,int way) {
    if (way != 0) return (way > 0) ? 255 : 0;
    return (stick > DEAD || stick < -DEAD) ? stick + 128 : MIDDLE;
}

static void _Sticks(void) {
    bool buttons[3] = { KBDIsUSBKeyDown(KEY_LEFTALT) || (alsoHeld & 1),KBDIsUSBKeyDown(KEY_RIGHTALT) || (alsoHeld & 2),false };
    for (int n = 0;n < STICKS;n++) {
        const HIDGAMEPAD *p = HIDReadGamepad(n);
        const bool isIn = p != NULL && p->connected;
        int x = isIn ? p->dx : 0,y = isIn ? p->dy : 0;
        if (n == 0 && isArrowStick) {
            x += KBDIsUSBKeyDown(KEY_RIGHT) - KBDIsUSBKeyDown(KEY_LEFT);
            y += KBDIsUSBKeyDown(KEY_DOWN) - KBDIsUSBKeyDown(KEY_UP);
        }
        const uint8_t h = held[n];
        x += ((h >> 3) & 1) - ((h >> 2) & 1);y += ((h >> 1) & 1) - (h & 1);
        MCHSetPaddle(n * 2,_Position(isIn ? p->lx : 0,x));MCHSetPaddle(n * 2 + 1,_Position(isIn ? p->ly : 0,y));
        if (n == 0) {
            if ((h & 16) || (isIn && (p->buttons & (HIDPAD_A | HIDPAD_X)))) buttons[0] = true;
            if ((h & 32) || (isIn && (p->buttons & (HIDPAD_B | HIDPAD_Y)))) buttons[1] = true;
        } else if ((h & 48) || (isIn && (p->buttons & (HIDPAD_A | HIDPAD_B | HIDPAD_X | HIDPAD_Y)))) buttons[2] = true;
    }
    for (int i = 0;i < 3;i++) MCHSetButton(i,buttons[i]);
}

// *******************************************************************************************
//
//                                         The mouse
//
// *******************************************************************************************

static int pretendX = 0,pretendY = 0,pretendButtons = 0;

void KEYMoveMouse(int dx,int dy,int buttons) { pretendX += dx;pretendY += dy;pretendButtons = buttons; }

/**
 * @brief      What it has done. A step of the IIgs's is half of one of the PC's.
 */
static void _Mouse(void) {
    static int32_t lastX = 0,lastY = 0;
    static bool wasMouse = false;
    int32_t x,y,buttons = 0;
    int dx = pretendX,dy = pretendY;
    pretendX = pretendY = 0;
    if (HIDGetMouseMovement(&x,&y)) {
        if (!wasMouse) { wasMouse = true;lastX = x;lastY = y; }
        dx += (x - lastX) / 2;dy += (y - lastY) / 2;
        lastX += (x - lastX) / 2 * 2;lastY += (y - lastY) / 2 * 2;
        HIDGetMouseStatus(NULL,NULL,&buttons);
    }
    ADBMouse(&iigs.adb,dx,dy,(buttons | pretendButtons) & 3);
}

/**
 * @brief      Use what has been pressed. A key that is held repeats.
 */
void KEYUpdate(void) {
    static uint8_t last = 0,lastModifiers = 0;
    static int frames = 0;
    const uint8_t now = (KBDIsUSBKeyDown(KEY_LEFTSHIFT) || KBDIsUSBKeyDown(KEY_RIGHTSHIFT) ? MOD_SHIFT : 0) | (KBDIsUSBKeyDown(KEY_LEFTCTRL) || KBDIsUSBKeyDown(KEY_RIGHTCTRL) ? MOD_CTRL : 0)
        | (KBDIsUSBKeyDown(KEY_LEFTALT) ? MOD_COMMAND : 0) | (KBDIsUSBKeyDown(KEY_RIGHTALT) ? MOD_OPTION : 0);
    if (holdFrames > 0 && --holdFrames == 0) alsoHeld = 0;
    _Sticks();
    while (out != __atomic_load_n(&in,__ATOMIC_ACQUIRE)) {
        const uint8_t code = queue[out % QUEUE].code,modifiers = queue[out % QUEUE].modifiers;
        const int c = _Character(code,modifiers);
        const bool isPanel = code == KEY_F11 || (c == ESCAPE && (modifiers & MOD_CTRL) && (modifiers & MOD_COMMAND));
        if (c < 0 || isPanel) {
            __atomic_store_n(&out,out + 1,__ATOMIC_RELEASE);
            if (code == KEY_CAPSLOCK) isCaps = !isCaps;
            if (code == KEY_F12) MCHPressReset();
            if (isPanel) ADBDeskManager(&iigs.adb);
            continue;
        }
        if (frames < 2 && last != 0 && _IsWaiting()) break;                         // Two at once : it hasn't had the first.
        __atomic_store_n(&out,out + 1,__ATOMIC_RELEASE);
        ADBKey(&iigs.adb,c,_Modifiers(modifiers,_IsOnPad(code)));last = code;lastModifiers = modifiers;frames = 0;
        break;
    }
    frames++;
    iigs.adb.isKeyDown = last != 0 && KBDIsUSBKeyDown(last);
    if (!iigs.adb.isKeyDown) last = 0;
    else if (frames >= REPEAT_AFTER && (frames - REPEAT_AFTER) % REPEAT_EACH == 0) {
        const int c = _Character(last,lastModifiers);
        if (c >= 0) ADBKey(&iigs.adb,c,_Modifiers(lastModifiers,_IsOnPad(last)) | ADB_REPEAT);
    }
    if (!_IsWaiting()) iigs.adb.modifiers = _Modifiers(now,false);                  // With the mouse, they are used with no key.
    _Type();
    _Mouse();
}

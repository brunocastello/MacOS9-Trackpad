/* Trackpad Gestures: the control panel of Trackpad Driver. Settings take effect at once, are written to
 * the Preferences folder, and are read by the driver when it loads. The pictures are drawn here.
 * Written with the help of Claude (Anthropic). */
#include <Quickdraw.h>
#include <QDOffscreen.h>
#include <Fonts.h>
#include <Windows.h>
#include <Menus.h>
#include <TextEdit.h>
#include <Dialogs.h>
#include <Events.h>
#include <Gestalt.h>
#include <Files.h>
#include <Folders.h>
#include <Script.h>
#include <Controls.h>
#include <ControlDefinitions.h>
#include <Appearance.h>
#include <CursorDevices.h>
#include "tp_shared.h"
#include "tp_prefs.h"
#include "../scroll/sc_shared.h"

enum { kMove, kTap, kTwoTap, kDrag, kScroll, kScrollBack };
enum { cPointer, cScrollSpeed, cTap, cSecondary, cDrag, cScroll, cInvert, cCount };

static const struct { short top, left, bottom, right, proc, anim; const char *title; } kItems[cCount] = {
    {  34, 20,  56, 230, kControlSliderProc + kControlSliderHasTickMarks, kMove,   "Tracking speed" },
    {  86, 20, 108, 230, kControlSliderProc + kControlSliderHasTickMarks, kScroll, "Scrolling speed" },
    { 134, 20, 152, 230, kControlCheckBoxProc, kTap,        "Tap to click" },
    { 156, 20, 174, 230, kControlCheckBoxProc, kTwoTap,     "Two-finger secondary click" },
    { 178, 20, 196, 230, kControlCheckBoxProc, kDrag,       "Tap and drag" },
    { 200, 20, 218, 230, kControlCheckBoxProc, kScroll,     "Two-finger scrolling" },
    { 222, 40, 240, 230, kControlCheckBoxProc, kScrollBack, "Reverse direction" }};

static const Rect kPreview = { 20, 248, 200, 448 };

static TpPrefs gPrefs;
static TpPrefs *gLive = 0;          /* the driver's copy */
static TpBlock *gDrv = 0;
static WindowPtr gWindow;
static ControlHandle gControl[cCount];
static GWorldPtr gBuffer = 0;
static int gAnim = kMove, gFrame = 0;

static void Text(short h, short v, const char *s)
{
    short n = 0;
    while (s[n]) n++;
    MoveTo(h, v);
    DrawText(s, 0, n);
}

/* ---- settings ---- */

static UInt32 *Field(int i)
{
    TpPrefs *p = &gPrefs;
    switch (i) {
    case cPointer: return &p->pointerSpeed;
    case cScrollSpeed: return &p->scrollSpeed;
    case cTap: return &p->tap;
    case cSecondary: return &p->secondary;
    case cDrag: return &p->drag;
    case cScroll: return &p->scroll;
    default: return &p->invert;
    }
}

static void Apply(void)
{
    long value = 0;
    if (!gLive) return;
    *gLive = gPrefs;
    if (gDrv) {
        CursorDevicePtr dev = (CursorDevicePtr)gDrv->cursor;
        long dpi = kTpPointerDpi[gPrefs.pointerSpeed - 1];
        if (dev && CursorDeviceUnitsPerInch(dev, (Fixed)dpi << 16) == noErr) gDrv->dpi = dpi;
        gDrv->tapOff = 0;
    }
    if (Gestalt(kScSelector, &value) == noErr && ((ScBlock *)value)->magic == kScMagic)
        ((ScBlock *)value)->speed = kTpScrollRate[gPrefs.scrollSpeed - 1];
}

static void SavePrefs(void)
{
    short vRef, ref;
    long dir, n = sizeof(TpPrefs);
    FSSpec spec;
    OSErr err;
    if (FindFolder(kOnSystemDisk, kPreferencesFolderType, kCreateFolder, &vRef, &dir) != noErr) return;
    err = FSMakeFSSpec(vRef, dir, kTpPrefsFile, &spec);
    if (err == fnfErr) err = FSpCreate(&spec, 'TPcp', 'pref', smSystemScript);
    if (err != noErr || FSpOpenDF(&spec, fsWrPerm, &ref) != noErr) return;
    if (FSWrite(ref, &n, &gPrefs) == noErr) (void)SetEOF(ref, n);
    (void)FSClose(ref);
    (void)FlushVol(NULL, vRef);
}

static void Enable(void)
{
    if (gControl[cInvert]) HiliteControl(gControl[cInvert], gPrefs.scroll ? 0 : 255);
    if (gControl[cScrollSpeed]) HiliteControl(gControl[cScrollSpeed], gPrefs.scroll ? 0 : 255);
}

/* ---- the animated picture ---- */

static void Finger(short h, short v, Boolean touching)
{
    Rect r;
    RGBColor blue = { 0x2000, 0x5000, 0xD000 }, black = { 0, 0, 0 };
    SetRect(&r, h - 9, v - 9, h + 9, v + 9);
    RGBForeColor(&blue);
    if (touching) PaintOval(&r); else { PenSize(2, 2); FrameOval(&r); PenSize(1, 1); }
    RGBForeColor(&black);
}

static void Ring(short h, short v, short size)
{
    Rect r;
    SetRect(&r, h - size, v - size, h + size, v + size);
    FrameOval(&r);
}

static void Arrow(short h, short from, short to)
{
    short d = to > from ? -6 : 6;
    PenSize(2, 2);
    MoveTo(h, from); LineTo(h, to);
    LineTo(h - 6, to + d); MoveTo(h, to); LineTo(h + 6, to + d);
    PenSize(1, 1);
}

/* A triangle wave: 0..span and back, over 2 * half frames. */
static short Swing(int frame, int half, short span)
{
    int k = frame % (2 * half);
    if (k >= half) k = 2 * half - k;
    return (short)((long)span * k / half);
}

/* Draws one frame into the current port, with the picture at 0,0. */
static void PaintScene(void)
{
    static const char *kCaption[] = {
        "Slide one finger", "Tap once", "Tap with two fingers",
        "Tap, touch again and move", "Slide two fingers", "Slide two fingers (reversed)" };
    Rect all, pad, button, win;
    RGBColor grey = { 0xDDDD, 0xDDDD, 0xDDDD }, black = { 0, 0, 0 };
    int k = gFrame % 40;

    SetRect(&all, 0, 0, 200, 180);
    EraseRect(&all);
    FrameRect(&all);
    TextFont(1); TextSize(10);
    Text(10, 170, kCaption[gAnim]);

    SetRect(&pad, 30, 56, 170, 136);
    SetRect(&button, 70, 140, 130, 154);
    RGBForeColor(&grey);
    PaintRoundRect(&pad, 12, 12);
    PaintRoundRect(&button, 8, 8);
    RGBForeColor(&black);
    FrameRoundRect(&pad, 12, 12);
    FrameRoundRect(&button, 8, 8);

    SetRect(&win, 60, 10, 140, 46);                 /* a little screen showing the result */
    FrameRect(&win);

    switch (gAnim) {
    case kMove: {
        short x = Swing(gFrame, 30, 80), y = Swing(gFrame, 17, 36);
        Finger(60 + x, 78 + y, true);
        MoveTo(70 + x * 6 / 8, 16 + y / 2); Line(0, 11); Line(3, -3); Line(5, 0); Line(-8, -8);
        break; }
    case kTap:
    case kTwoTap: {
        Boolean down = k >= 12 && k < 18;
        Finger(gAnim == kTap ? 100 : 76, 96, down);
        if (gAnim == kTwoTap) Finger(124, 96, down);
        if (k >= 18 && k < 26) {
            Ring(gAnim == kTap ? 100 : 76, 96, 10 + (k - 18) * 2);
            if (gAnim == kTwoTap) Ring(124, 96, 10 + (k - 18) * 2);
        }
        if (k >= 18) {
            if (gAnim == kTap) { Ring(100, 28, 6); Ring(100, 28, 2); }
            else {                                  /* a contextual menu */
                Rect m;
                int i;
                SetRect(&m, 92, 14, 132, 44);
                EraseRect(&m); FrameRect(&m);
                for (i = 0; i < 3; i++) { MoveTo(97, 21 + i * 8); Line(28, 0); }
            }
        }
        break; }
    case kDrag: {
        short x = 0;
        Boolean down = (k >= 4 && k < 8) || k >= 12;
        Rect icon;
        if (k >= 16) x = (short)((k - 16) * 2);
        Finger(70 + x, 96, down && k < 36);
        SetRect(&icon, 68 + x * 2 / 3, 20, 84 + x * 2 / 3, 36);
        if (k >= 12 && k < 36) PaintRect(&icon); else FrameRect(&icon);
        break; }
    default: {
        short y = (short)(k < 30 ? k : 30), line, shift;
        Boolean back = gAnim == kScrollBack;
        Finger(80, 78 + y, k < 32);
        Finger(120, 78 + y, k < 32);
        Arrow(152, back ? 112 : 80, back ? 80 : 112);
        shift = (short)((back ? 30 - y : y) % 9);
        for (line = 16; line < 46; line += 9)
            if (line - shift > 11) { MoveTo(66, line - shift); Line(60, 0); }
        MoveTo(132, 10); Line(0, 35);
        { Rect thumb; short at = (short)((back ? 30 - y : y) * 22 / 30);
          SetRect(&thumb, 133, 12 + at, 139, 22 + at); PaintRect(&thumb); }
        break; }
    }
}

static void Animate(void)
{
    CGrafPtr port;
    GDHandle device;
    Rect local;
    SetRect(&local, 0, 0, 200, 180);
    SetPort(gWindow);
    if (!gBuffer) return;
    GetGWorld(&port, &device);
    SetGWorld(gBuffer, NULL);
    (void)LockPixels(GetGWorldPixMap(gBuffer));
    PaintScene();
    SetGWorld(port, device);
    {   /* CopyBits tints with the port's colours: the theme's grey background must not reach the picture */
        RGBColor white = { 0xFFFF, 0xFFFF, 0xFFFF }, black = { 0, 0, 0 }, back;
        GetBackColor(&back);
        RGBForeColor(&black);
        RGBBackColor(&white);
        CopyBits((BitMap *)*GetGWorldPixMap(gBuffer), &gWindow->portBits, &local, &kPreview, srcCopy, NULL);
        RGBBackColor(&back);
    }
    UnlockPixels(GetGWorldPixMap(gBuffer));
}

/* ---- the window ---- */

static void Draw(void)
{
    SetPort(gWindow);
    EraseRect(&gWindow->portRect);
    TextFont(0); TextSize(12);
    if (!gLive) {
        Text(20, 40, "Trackpad Driver is not loaded.");
        Text(20, 60, "Put it in the Extensions folder and restart.");
        return;
    }
    Text(20, 28, "Tracking speed");
    TextFont(1); TextSize(9);
    Text(20, 68, "Slow"); Text(208, 68, "Fast");
    TextFont(0); TextSize(12);
    Text(20, 80, "Scrolling speed");
    TextFont(1); TextSize(9);
    Text(20, 120, "Slow"); Text(208, 120, "Fast");
    DrawControls(gWindow);
    Animate();
}

static void MakeControls(void)
{
    int i, j;
    if (!gLive) return;
    for (i = 0; i < cCount; i++) {
        Rect r;
        Str255 title;
        Boolean slider = i <= cScrollSpeed;
        SetRect(&r, kItems[i].left, kItems[i].top, kItems[i].right, kItems[i].bottom);
        for (j = 0; kItems[i].title[j]; j++) title[j + 1] = kItems[i].title[j];
        title[0] = slider ? 0 : j;
        /* a slider with tick marks takes their number as its initial value */
        gControl[i] = NewControl(gWindow, &r, title, true, slider ? 5 : (short)*Field(i), slider ? 1 : 0,
                                 slider ? 5 : 1, kItems[i].proc, 0);
        if (slider && gControl[i]) SetControlValue(gControl[i], (short)*Field(i));
    }
    Enable();
}

static void Click(Point where, short modifiers)
{
    ControlHandle c;
    int i;
    (void)modifiers;
    SetPort(gWindow);
    GlobalToLocal(&where);
    if (!FindControl(where, gWindow, &c) || !c) return;
    for (i = 0; i < cCount && gControl[i] != c; i++) {}
    if (i == cCount || !TrackControl(c, where, NULL)) return;
    if (i <= cScrollSpeed) *Field(i) = GetControlValue(c);
    else {
        SetControlValue(c, !GetControlValue(c));
        *Field(i) = GetControlValue(c);
    }
    gAnim = kItems[i].anim;
    Enable();
    Apply();
    SavePrefs();
}

/* The picture follows the setting under the pointer. */
static void Hover(void)
{
    Point p;
    int i, anim = gAnim;
    SetPort(gWindow);
    GetMouse(&p);
    for (i = 0; i < cCount; i++) {
        Rect r;
        SetRect(&r, kItems[i].left, kItems[i].top - (i <= cScrollSpeed ? 20 : 0), kItems[i].right, kItems[i].bottom);
        if (PtInRect(p, &r)) anim = kItems[i].anim;
    }
    if (anim == kScroll && gPrefs.invert) anim = kScrollBack;
    if (anim != gAnim) { gAnim = anim; gFrame = 0; }
}

int main(void)
{
    EventRecord e;
    Rect r, buffer;
    MenuHandle apple, file;
    Boolean done = false;
    long value = 0;
    unsigned long last = 0;

    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(NULL);
    InitCursor();
    (void)RegisterAppearanceClient();

    apple = NewMenu(128, "\p\024");
    InsertMenu(apple, 0);
    file = NewMenu(129, "\pFile");
    AppendMenu(file, "\pClose/W;Quit/Q");
    InsertMenu(file, 0);
    DrawMenuBar();

    gPrefs = kTpDefaults;
    if (Gestalt(kTpPrefsSelector, &value) == noErr && value != 0 && TpPrefsValid((TpPrefs *)value)) {
        gLive = (TpPrefs *)value;
        gPrefs = *gLive;
    }
    if (Gestalt(kTpSelector, &value) == noErr && value != 0 && ((TpBlock *)value)->magic == kTpMagic)
        gDrv = (TpBlock *)value;

    SetRect(&r, 60, 60, 528, 316);
    gWindow = NewCWindow(NULL, &r, "\pTrackpad Gestures", false, noGrowDocProc, (WindowPtr)-1L, true, 0);
    SetPort(gWindow);
    (void)SetThemeWindowBackground(gWindow, kThemeBrushModelessDialogBackgroundActive, false);
    SetRect(&buffer, 0, 0, 200, 180);
    if (NewGWorld(&gBuffer, 0, &buffer, NULL, NULL, 0) != noErr) gBuffer = 0;
    MakeControls();
    ShowWindow(gWindow);

    while (!done) {
        long menu = 0;
        if (WaitNextEvent(everyEvent, &e, 5, NULL)) {
            switch (e.what) {
            case updateEvt:
                BeginUpdate(gWindow);
                Draw();
                EndUpdate(gWindow);
                break;
            case keyDown:
                if (e.modifiers & cmdKey) menu = MenuKey(e.message & charCodeMask);
                break;
            case mouseDown: {
                WindowPtr hit;
                short part = FindWindow(e.where, &hit);
                if (part == inMenuBar) menu = MenuSelect(e.where);
                else if (part == inContent && hit == gWindow) Click(e.where, e.modifiers);
                else if (part == inDrag) DragWindow(hit, e.where, &qd.screenBits.bounds);
                else if (part == inGoAway && TrackGoAway(hit, e.where)) done = true;
                break; }
            }
        }
        if ((menu >> 16) == 129) done = true;
        if (menu) HiliteMenu(0);
        if (gLive && FrontWindow() == gWindow && TickCount() - last >= 4) {
            last = TickCount();
            Hover();
            gFrame++;
            Animate();
        }
    }
    return 0;
}

/* Trackpad: the control panel of Trackpad Driver, laid out like the Mouse control panel. Settings take
 * effect at once, are written to the Preferences folder, and are read by the driver when it loads.
 * Written with the help of Claude (Anthropic). */
#include <Quickdraw.h>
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

#define kColumn 212
#define kWidth  (2 * kColumn)
#define kHeight 180

enum { cPointer, cScrollSpeed, cTap, cDrag, cSecondary, cScroll, cInvert, cCount };

static const struct { short top, left, bottom, right, proc; const char *title; } kItems[cCount] = {
    {  50,  20,  72, 192, kControlSliderProc + kControlSliderHasTickMarks, "" },
    {  50, 232,  72, 404, kControlSliderProc + kControlSliderHasTickMarks, "" },
    { 108,  16, 126, 208, kControlCheckBoxProc, "Tap to click" },
    { 130,  16, 148, 208, kControlCheckBoxProc, "Tap and drag" },
    { 152,  16, 170, 208, kControlCheckBoxProc, "Two-finger secondary click" },
    { 108, 228, 126, 416, kControlCheckBoxProc, "Two-finger scrolling" },
    { 130, 248, 148, 416, kControlCheckBoxProc, "Reverse direction" }};

/* X is ink, . is white, space lets the window show through. */
static const char *const kArrow[] = {
    "X          ",
    "XX         ",
    "X.X        ",
    "X..X       ",
    "X...X      ",
    "X....X     ",
    "X.....X    ",
    "X......X   ",
    "X.......X  ",
    "X........X ",
    "X.....XXXXX",
    "X..X..X    ",
    "X.X X..X   ",
    "XX  X..X   ",
    "X    X..X  ",
    "     X..X  ",
    "      XX   " };

static TpPrefs gPrefs;
static TpPrefs *gLive = 0;          /* the driver's copy */
static TpBlock *gDrv = 0;
static WindowPtr gWindow;
static ControlHandle gControl[cCount];

static void Text(short h, short v, const char *s)
{
    short n = 0;
    while (s[n]) n++;
    MoveTo(h, v);
    DrawText(s, 0, n);
}

static void Centered(short middle, short v, const char *s)
{
    short n = 0;
    while (s[n]) n++;
    Text((short)(middle - TextWidth(s, 0, n) / 2), v, s);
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
    if (!gControl[cInvert]) return;
    HiliteControl(gControl[cInvert], gPrefs.scroll ? 0 : 255);
    HiliteControl(gControl[cScrollSpeed], gPrefs.scroll ? 0 : 255);
    HiliteControl(gControl[cDrag], gPrefs.tap ? 0 : 255);
}

/* ---- the little pictures over the sliders ---- */

/* The pointer, with as many streaks behind it as it is fast. */
static void Pointer(short h, short v, int streaks)
{
    RGBColor white = { 0xFFFF, 0xFFFF, 0xFFFF }, black = { 0, 0, 0 };
    int x, y, i;
    for (y = 0; y < 17; y++)
        for (x = 0; kArrow[y][x]; x++)
            if (kArrow[y][x] != ' ') {
                Rect dot;
                SetRect(&dot, h + x, v + y, h + x + 1, v + y + 1);
                RGBForeColor(kArrow[y][x] == 'X' ? &black : &white);
                PaintRect(&dot);
            }
    RGBForeColor(&black);
    for (i = 0; i < streaks; i++) {
        short line = v + (streaks == 1 ? 7 : 3 + i * 4);
        short length = streaks == 1 ? 4 : 9 - (i == 1 ? 0 : 3);
        MoveTo(h - 4 - length, line);
        Line(length - 1, 0);
    }
}

/* A small window with a scroll bar, and chevrons for how fast it goes. */
static void ScrollIcon(short h, short v, int chevrons)
{
    RGBColor white = { 0xFFFF, 0xFFFF, 0xFFFF }, grey = { 0xAAAA, 0xAAAA, 0xAAAA },
             black = { 0, 0, 0 }, blue = { 0x6666, 0x6666, 0xCCCC };
    Rect r;
    int i;
    SetRect(&r, h, v, h + 20, v + 20);
    RGBForeColor(&white); PaintRect(&r);
    RGBForeColor(&black); FrameRect(&r);
    SetRect(&r, h + 13, v, h + 20, v + 20);
    RGBForeColor(&grey); PaintRect(&r);
    RGBForeColor(&black); FrameRect(&r);
    SetRect(&r, h + 14, v + 4, h + 19, v + 11);
    RGBForeColor(&blue); PaintRect(&r);
    RGBForeColor(&black);
    for (i = 0; i < chevrons; i++) {
        short top = v + (chevrons == 1 ? 8 : 4 + i * 5);
        MoveTo(h + 3, top); Line(3, 3); Line(3, -3);
        MoveTo(h + 3, top + 1); Line(3, 3); Line(3, -3);
    }
}

/* ---- the window ---- */

static void Separator(short top, short left, short bottom, short right)
{
    Rect r;
    SetRect(&r, left, top, right, bottom);
    (void)DrawThemeSeparator(&r, kThemeStateActive);
}

static void Ends(short left)
{
    TextFont(applFont); TextSize(10);
    Text(left + 18, 86, "Slow");
    Text(left + 172, 86, "Fast");
}

static void Draw(void)
{
    SetPort(gWindow);
    EraseRect(&gWindow->portRect);
    TextFont(systemFont); TextSize(12);
    if (!gLive) {
        Centered(kColumn, 70, "Trackpad Driver is not loaded.");
        TextFont(applFont); TextSize(10);
        Centered(kColumn, 90, "Put it in Extensions and restart.");
        return;
    }
    Centered(kColumn / 2, 20, "Tracking Speed");
    Centered(kColumn + kColumn / 2, 20, "Scrolling Speed");
    Pointer(26, 29, 1);
    Pointer(176, 29, 3);
    ScrollIcon(kColumn + 18, 26, 1);
    ScrollIcon(kColumn + 174, 26, 3);
    Ends(0);
    Ends(kColumn);
    Separator(96, 10, 98, kWidth - 10);
    Separator(10, kColumn - 1, 88, kColumn + 1);
    DrawControls(gWindow);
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
    Enable();
    Apply();
    SavePrefs();
}

int main(void)
{
    EventRecord e;
    Rect r;
    MenuHandle apple, file;
    Boolean done = false;
    long value = 0;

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

    SetRect(&r, 60, 60, 60 + kWidth, 60 + kHeight);
    gWindow = NewCWindow(NULL, &r, "\pTrackpad", false, kWindowDocumentProc, (WindowPtr)-1L, true, 0);
    SetPort(gWindow);
    (void)SetThemeWindowBackground(gWindow, kThemeBrushModelessDialogBackgroundActive, false);
    MakeControls();
    ShowWindow(gWindow);

    while (!done) {
        long menu = 0;
        if (WaitNextEvent(everyEvent, &e, 30, NULL)) {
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
                else if (part == inCollapseBox && TrackBox(hit, e.where, part)) (void)CollapseWindow(hit, true);
                break; }
            }
        }
        if ((menu >> 16) == 129) done = true;
        if (menu) HiliteMenu(0);
    }
    return 0;
}

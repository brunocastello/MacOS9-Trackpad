/* Trackpad Scroll: turns two-finger scrolling on (until restart) and shows what it is doing.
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
#include <Resources.h>
#include <Memory.h>
#include "sc_shared.h"

static ScBlock *gB = 0;
static char gLine[400];
static int gLen = 0;
static const char *gMsg = "";

static void Put(const char *s) { while (*s && gLen < 390) gLine[gLen++] = *s++; }
static void Num(long v)
{
    char t[14]; int n = 0; unsigned long u;
    if (v < 0) { Put("-"); u = (unsigned long)(-v); } else u = (unsigned long)v;
    do { t[n++] = (char)('0' + u % 10); u /= 10; } while (u);
    while (n && gLen < 390) gLine[gLen++] = t[--n];
}
static void Field(const char *name, long v) { Put(name); Num(v); }

static void Totals(void)
{
    Field("speed ", gB->speed); Field("   method ", gB->method); Field("   driver ", gB->driver); Field("   events ", gB->events);
    Field("   TrackControl ", gB->tracks); Field("   other ", gB->otherTracks); Field("   learned ", gB->learned);
    Field("   value ", gB->value);
}

static void Counts(int m)
{
    const ScCounts *c = &gB->by[m];
    Field("method ", m); Field(":  clicks ", c->clicks); Field("  delivered ", c->delivered);
    Field("  handled ", c->handled); Field("  missed ", c->missed); Field("  lines ", c->lines);
    Field("  no bar ", c->noBar); Field("  no procedure ", c->noAction);
}

static void Show(short *y) { *y += 13; MoveTo(10, *y); DrawText(gLine, 0, gLen); gLen = 0; }

static const unsigned long kSpeeds[5] = { 2, 3, 4, 6, 10 };

static int SpeedNumber(void)
{
    int i;
    for (i = 0; i < 5; i++) if (kSpeeds[i] == gB->speed) return i + 1;
    return 0;
}

static void Draw(WindowPtr w)
{
    short y = 4;
    SetPort(w);
    EraseRect(&w->portRect);
    TextSize(9);
    gLen = 0;
    Put(gB ? "Two-finger scrolling is ON until restart. You may quit." : gMsg); Show(&y);
    if (!gB) return;
    Put("Speed: 1 slow ... 5 fast (3 normal)    S = save to the desktop    Q = quit"); Show(&y);
    Field("SPEED NOW ", SpeedNumber()); Show(&y);
    Put(gMsg); Show(&y);
    { int m; for (m = 1; m < kScMethods; m++) { Counts(m); Show(&y); } }
    Totals(); Show(&y);
}

static OSErr EndLine(short ref)
{
    long n;
    gLine[gLen++] = '\r';
    n = gLen;
    gLen = 0;
    return FSWrite(ref, &n, gLine);
}

static OSErr Save(void)
{
    short vRef, ref;
    long dir;
    FSSpec spec;
    OSErr err;
    if (!gB) return noErr;
    err = FindFolder(kOnSystemDisk, kDesktopFolderType, kDontCreateFolder, &vRef, &dir);
    if (err != noErr) return err;
    (void)FSMakeFSSpec(vRef, dir, "\pScroll Log", &spec);
    (void)FSpDelete(&spec);
    err = FSpCreate(&spec, 'ttxt', 'TEXT', smSystemScript);
    if (err == noErr) err = FSpOpenDF(&spec, fsWrPerm, &ref);
    if (err != noErr) return err;
    gLen = 0;
    Totals(); err = EndLine(ref);
    { int m; for (m = 1; m < kScMethods && err == noErr; m++) { Counts(m); err = EndLine(ref); } }
    gLen = 0;
    (void)FSClose(ref);
    (void)FlushVol(NULL, vRef);
    return err;
}

static void Find(void)
{
    long value = 0;
    if (Gestalt(kScSelector, &value) == noErr && value != 0 && ((ScBlock *)value)->magic == kScMagic)
        gB = (ScBlock *)value;
}

/* Puts the hooks in the system heap and runs them once; they stay until restart. */
static void Load(void)
{
    Handle h = Get1Resource('Scrl', 128);
    if (!h) { gMsg = "The hook code is missing from this program."; return; }
    DetachResource(h);
    HLock(h);
    ((void (*)(void))*h)();
    Find();
    if (!gB) gMsg = "The hooks did not install. Tell Claude.";
}

int main(void)
{
    Rect r;
    WindowPtr w;
    EventRecord e;
    Boolean done = false;
    unsigned long last = 0;

    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(NULL);
    InitCursor();

    Find();
    if (!gB) Load();

    SetRect(&r, 20, 44, 620, 180);
    w = NewWindow(NULL, &r, "\pTrackpad Scroll", true, noGrowDocProc, (WindowPtr)-1L, true, 0);

    while (!done) {
        if (WaitNextEvent(everyEvent, &e, 30, NULL)) {
            if (e.what == updateEvt) {
                BeginUpdate((WindowPtr)e.message);
                Draw((WindowPtr)e.message);
                EndUpdate((WindowPtr)e.message);
            } else if (e.what == keyDown) {
                char c = e.message & charCodeMask;
                if (c == 'q' || c == 'Q') done = true;
                else if (gB && c >= '1' && c <= '5') { gB->speed = kSpeeds[c - '1']; Draw(w); }
                else if (gB && (c == 's' || c == 'S')) {
                    gMsg = Save() == noErr ? "Saved: Scroll Log, on the desktop." : "Could not write the file.";
                    Draw(w);
                }
            } else if (e.what == mouseDown) {
                WindowPtr hit;
                short part = FindWindow(e.where, &hit);
                if (part == inGoAway && TrackGoAway(hit, e.where)) done = true;
                else if (part == inDrag) DragWindow(hit, e.where, &qd.screenBits.bounds);
            }
        }
        if (gB && TickCount() - last >= 60) { last = TickCount(); Draw(w); }
    }
    return 0;
}

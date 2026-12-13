/* Scroll Probe: loads the watching hooks one stage at a time and saves what they see.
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
static void PutP(const unsigned char *p) { int i; for (i = 1; i <= p[0] && gLen < 390; i++) gLine[gLen++] = p[i]; }
static void Num(long v)
{
    char t[14]; int n = 0; unsigned long u;
    if (v < 0) { Put("-"); u = (unsigned long)(-v); } else u = (unsigned long)v;
    do { t[n++] = (char)('0' + u % 10); u /= 10; } while (u);
    while (n && gLen < 390) gLine[gLen++] = t[--n];
}
static void Field(const char *name, long v) { Put(name); Num(v); }

static void RowOne(const ScApp *a)
{
    PutP(a->name); Field(": events ", a->events); Field("  windows ", a->windows);
    Field("  controls ", a->controls); Field("  bars ", a->bars);
}
static void RowTwo(const ScApp *a)
{
    Field("      Track ", a->trackCalls); Field("  Click ", a->clickCalls); Field("  other ", a->otherCalls);
    Field("  action ", a->trackAction || a->clickAction); Field("  barAction ", a->barAction != 0); Field("  patch ", a->patch);
}
static void RowThree(const ScApp *a)
{
    Field("      bar ", (short)(a->barTopLeft >> 16)); Field(",", (short)a->barTopLeft);
    Field(" to ", (short)(a->barBottomRight >> 16)); Field(",", (short)a->barBottomRight);
    Field("  value ", a->value); Field("  min ", a->min); Field("  max ", a->max);
}

static void Show(short *y) { *y += 13; MoveTo(10, *y); DrawText(gLine, 0, gLen); gLen = 0; }

static void Draw(WindowPtr w)
{
    short y = 4;
    unsigned long i;
    SetPort(w);
    EraseRect(&w->portRect);
    TextSize(9);
    gLen = 0;
    Put("1 = count events    2 = also find scroll bars    3 = also watch clicks on them"); Show(&y);
    Put("S = save to the desktop    Q = quit"); Show(&y);
    Field("STAGE NOW ", gB ? (long)gB->stage : 0); Field("    events ", gB ? (long)gB->events : 0); Show(&y);
    Put(gMsg); Show(&y);
    if (!gB) return;
    for (i = 0; i < gB->napps && i < kScApps; i++) {
        RowOne(&gB->app[i]); Show(&y);
        RowTwo(&gB->app[i]); Show(&y);
    }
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
    unsigned long i;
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
    Field("stage ", gB->stage); Field("  events ", gB->events); Field("  Track ", gB->trackCalls); Field("  Click ", gB->clickCalls);
    Field("  other ", gB->otherCalls); err = EndLine(ref);
    for (i = 0; i < gB->napps && i < kScApps && err == noErr; i++) {
        RowOne(&gB->app[i]); err = EndLine(ref);
        if (err == noErr) { RowTwo(&gB->app[i]); err = EndLine(ref); }
        if (err == noErr) { RowThree(&gB->app[i]); err = EndLine(ref); }
    }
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

static void Stage(WindowPtr w, unsigned long n)
{
    unsigned long now = gB ? gB->stage : 0;
    if (n <= now) { gMsg = "That stage is already on."; return; }
    if (n != now + 1) { gMsg = "Turn the stages on in order: 1, 2, 3."; return; }
    (void)Save();                       /* keep the earlier results if this stage freezes the Mac */
    gMsg = "Turning the stage on...";
    Draw(w);
    if (!gB) Load();
    if (!gB) return;
    gB->stage = n;
    gMsg = "Stage on. Try it in other programs, then come back here.";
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

    SetRect(&r, 20, 44, 520, 460);
    w = NewWindow(NULL, &r, "\pScroll Probe", true, noGrowDocProc, (WindowPtr)-1L, true, 0);

    while (!done) {
        if (WaitNextEvent(everyEvent, &e, 30, NULL)) {
            if (e.what == updateEvt) {
                BeginUpdate((WindowPtr)e.message);
                Draw((WindowPtr)e.message);
                EndUpdate((WindowPtr)e.message);
            } else if (e.what == keyDown) {
                char c = e.message & charCodeMask;
                if (c == 'q' || c == 'Q') done = true;
                else if (c >= '1' && c <= '3') { Stage(w, c - '0'); Draw(w); }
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

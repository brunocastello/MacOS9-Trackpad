/* Trackpad Log: guides a capture from Trackpad Driver (stage 1) and writes it to the desktop.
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
#include <CursorDevices.h>
#include "tp_shared.h"
#include "../scroll/sc_shared.h"

static const char *kSteps[kTpPhases] = {
    "1: do not touch the trackpad",
    "2: one finger, slowly LEFT and RIGHT, several times",
    "3: one finger, slowly UP and DOWN, several times",
    "4: one finger, slowly in DIAGONALS",
    "5: rest TWO fingers, then press and release the button a few times",
    "6: two fingers, slowly up and down"
};

static TpBlock *gB = 0;
static int gStep = 0;               /* the next or current step, 0-based */
static Boolean gRec = false;
static char gMsg[120] = "";

/* ---- a tiny line builder, so no C library is needed ---- */
static char gLine[600];
static int gLen = 0;
static void Put(const char *s) { while (*s && gLen < 590) gLine[gLen++] = *s++; }
static void PutNum(long v)
{
    char t[14]; int n = 0; unsigned long u;
    if (v < 0) { Put("-"); u = (unsigned long)(-v); } else u = (unsigned long)v;
    do { t[n++] = (char)('0' + u % 10); u /= 10; } while (u);
    while (n && gLen < 590) gLine[gLen++] = t[--n];
}
static void PutHex(const UInt8 *p, int n)
{
    static const char h[] = "0123456789ABCDEF";
    while (n-- && gLen < 590) { gLine[gLen++] = h[*p >> 4]; gLine[gLen++] = h[*p & 15]; p++; }
}

static void Show(short *y)
{
    *y += 16; MoveTo(16, *y); DrawText(gLine, 0, gLen); gLen = 0;
}

static void Summary(void)
{
    Put("stage "); PutNum(gB->stage); Put(" (6 = reading)   reports "); PutNum(gB->reads);
    Put("   read errors "); PutNum(gB->readErrors);
}

static const UInt32 kDpi[5] = { 400, 300, 200, 150, 100 };

static void SetSpeed(int i)
{
    CursorDevicePtr dev = (CursorDevicePtr)gB->cursor;
    if (dev && CursorDeviceUnitsPerInch(dev, (Fixed)kDpi[i] << 16) == noErr) gB->dpi = kDpi[i];
}

static void PowerLine(void)
{
    Put("loads "); PutNum(gB->inits); Put("  sleeps "); PutNum(gB->sleeps); Put("  wakes "); PutNum(gB->wakes);
    Put("  restarts "); PutNum(gB->restarts); Put("  short reports "); PutNum(gB->shortReports);
}

static void ScrollLine(void)
{
    long value = 0;
    const ScBlock *s;
    if (Gestalt(kScSelector, &value) != noErr || ((const ScBlock *)value)->magic != kScMagic) {
        Put("scrolling: not loaded, state "); PutNum(gB->scrollState);
        return;
    }
    s = (const ScBlock *)value;
    Put("scroll state "); PutNum(gB->scrollState); Put("  events "); PutNum(s->events); Put("  clicks "); PutNum(s->clicks);
    Put("  handled "); PutNum(s->handled); Put("  missed "); PutNum(s->missed);
    Put("  lines "); PutNum(s->lines); Put("  outside "); PutNum(s->outside);
    Put("  no bar "); PutNum(s->noBar);
}

static void Draw(WindowPtr w)
{
    short y = 8;
    UInt8 copy[24];
    int i;
    SetPort(w);
    EraseRect(&w->portRect);
    TextSize(12);
    gLen = 0;
    if (!gB) {
        Put("Trackpad Driver is not loaded."); Show(&y);
        Put("Check that it is in the Extensions folder and restart."); Show(&y);
        return;
    }
    Summary(); Show(&y);
    Put("error "); PutNum(gB->lastErr); Put(" at stage "); PutNum(gB->errStage); Show(&y);
    Put("mode before "); PutHex(gB->modeBefore, 8); Put("   after "); PutHex(gB->modeAfter, 8); Show(&y);
    Put("last report, "); PutNum(gB->lastLen); Put(" bytes:"); Show(&y);
    for (i = 0; i < 24; i++) copy[i] = gB->last[i];
    PutHex(copy, 24); Show(&y);
    y += 16;
    Put("fingers "); PutNum(gB->fingers); Put("   resolution "); PutNum(gB->dpi); Put(" dpi");
    if (!gB->cursor) { Put("   NO CURSOR DEVICE, error "); PutNum(gB->cursorErr); }
    Show(&y);
    Put("1 to 5 = speed (1 slow, 5 fast, 3 normal)    X / Y = invert that axis"); Show(&y);
    Put("T = tap to click: "); Put(gB->tapOff ? "OFF" : "ON"); Put("   taps "); PutNum(gB->taps);
    Put("   right clicks "); PutNum(gB->rightClicks); Show(&y);
    PowerLine(); Show(&y);
    ScrollLine(); Show(&y);
    y += 16;
    if (gStep < kTpPhases) {
        Put("Step "); Put(kSteps[gStep]); Show(&y);
        if (gRec) {
            Put("RECORDING: "); PutNum(gB->perPhase[gStep + 1]); Put(" of "); PutNum(kTpQuota);
            Put("   (space = finish this step)");
        } else
            Put("Press SPACE to start this step.");
        Show(&y);
    } else {
        Put("All steps done. Press S to save."); Show(&y);
    }
    y += 16;
    Put("S = save the log to the desktop      Q = quit"); Show(&y);
    if (gMsg[0]) { Put(gMsg); Show(&y); }
}

static OSErr Flush(short ref)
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
    UInt32 i, count;
    OSErr err = FindFolder(kOnSystemDisk, kDesktopFolderType, kDontCreateFolder, &vRef, &dir);
    if (err != noErr) return err;
    (void)FSMakeFSSpec(vRef, dir, "\pTrackpad Log", &spec);
    (void)FSpDelete(&spec);
    err = FSpCreate(&spec, 'ttxt', 'TEXT', smSystemScript);
    if (err != noErr) return err;
    err = FSpOpenDF(&spec, fsWrPerm, &ref);
    if (err != noErr) return err;

    gLen = 0;
    Summary(); err = Flush(ref);
    PowerLine(); if (err == noErr) err = Flush(ref);
    ScrollLine(); if (err == noErr) err = Flush(ref);
    Put("lastErr "); PutNum(gB->lastErr); Put(" errStage "); PutNum(gB->errStage);
    Put(" iface "); PutNum(gB->ifaceNum); if (err == noErr) err = Flush(ref);
    Put("modeBefore "); PutHex(gB->modeBefore, 8); Put(" modeAfter "); PutHex(gB->modeAfter, 8);
    if (err == noErr) err = Flush(ref);
    count = gB->recCount;
    Put("records "); PutNum(count); Put("   (step tick length data)"); if (err == noErr) err = Flush(ref);
    for (i = 0; i < count && err == noErr; i++) {
        const TpRecord *r = &gB->rec[i];
        PutNum(r->phase); Put(" "); PutNum(r->tick); Put(" "); PutNum(r->len); Put(" ");
        PutHex(r->data, r->len);
        err = Flush(ref);
    }
    gLen = 0;
    (void)FSClose(ref);
    (void)FlushVol(NULL, vRef);
    return err;
}

static void Say(const char *s)
{
    int i = 0;
    while (s[i] && i < 118) { gMsg[i] = s[i]; i++; }
    gMsg[i] = 0;
}

int main(void)
{
    Rect r;
    WindowPtr w;
    EventRecord e;
    Boolean done = false;
    long value = 0;
    unsigned long lastDraw = 0;

    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(NULL);
    InitCursor();

    if (Gestalt(kTpSelector, &value) == noErr && value != 0 && ((TpBlock *)value)->magic == kTpMagic)
        gB = (TpBlock *)value;

    SetRect(&r, 20, 50, 620, 450);
    w = NewWindow(NULL, &r, "\pTrackpad Log", true, noGrowDocProc, (WindowPtr)-1L, true, 0);

    while (!done) {
        if (WaitNextEvent(everyEvent, &e, 10, NULL)) {
            if (e.what == updateEvt) {
                BeginUpdate((WindowPtr)e.message);
                Draw((WindowPtr)e.message);
                EndUpdate((WindowPtr)e.message);
            } else if (e.what == keyDown) {
                char c = e.message & charCodeMask;
                if (c == 'q' || c == 'Q') done = true;
                else if (gB && c >= '1' && c <= '5') SetSpeed(c - '1');
                else if (gB && (c == 't' || c == 'T')) gB->tapOff = !gB->tapOff;
                else if (gB && (c == 'x' || c == 'X')) gB->flipX = !gB->flipX;
                else if (gB && (c == 'y' || c == 'Y')) gB->flipY = !gB->flipY;
                else if (gB && c == ' ' && gStep < kTpPhases) {
                    if (!gRec) { gRec = true; gB->phase = gStep + 1; Say(""); }
                    else { gRec = false; gB->phase = 0; gStep++; }
                } else if (gB && (c == 's' || c == 'S')) {
                    OSErr err;
                    gRec = false; gB->phase = 0;
                    Say("Saving..."); Draw(w);
                    err = Save();
                    Say(err == noErr ? "Saved: Trackpad Log, on the desktop." : "Could not write the file.");
                }
                Draw(w);
            } else if (e.what == mouseDown) {
                WindowPtr hit;
                short part = FindWindow(e.where, &hit);
                if (part == inGoAway && TrackGoAway(hit, e.where)) done = true;
                else if (part == inDrag) DragWindow(hit, e.where, &qd.screenBits.bounds);
            }
        }
        if (gB && TickCount() - lastDraw >= 30) {       /* refresh twice a second */
            lastDraw = TickCount();
            Draw(w);
        }
    }
    if (gB) gB->phase = 0;
    return 0;
}

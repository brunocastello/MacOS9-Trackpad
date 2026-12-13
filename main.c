/* Trackpad Speed: shows the Cursor Device Manager's devices on Mac OS 9 and lets you change the
 * resolution (units per inch) the system assumes for them. A LOWER number moves the pointer FURTHER.
 * The change lasts until restart. Written with the help of Claude (Anthropic). */
#include <Quickdraw.h>
#include <Fonts.h>
#include <Windows.h>
#include <Menus.h>
#include <TextEdit.h>
#include <Dialogs.h>
#include <Events.h>
#include <NumberFormatting.h>
#include <CursorDevices.h>

#define MAXDEV 16
static const short kDpi[6] = { 400, 200, 150, 100, 66, 40 };
static CursorDevicePtr gDev[MAXDEV];
static Fixed gOrig[MAXDEV];
static short gN = 0;
static OSErr gErr = noErr;

static void Scan(void)
{
    CursorDevicePtr d = NULL;
    gN = 0;
    while (gN < MAXDEV) {
        if (CursorDeviceNextDevice(&d) != noErr || d == NULL) break;
        gDev[gN] = d;
        gOrig[gN] = d->resolution;
        gN++;
    }
}

static void Num(long v)
{
    Str255 s;
    NumToString(v, s);
    DrawString(s);
}

static void Draw(WindowPtr w)
{
    short i, y = 24, k;
    SetPort(w);
    EraseRect(&w->portRect);
    TextSize(12);
    MoveTo(16, y); DrawString("\pPointing devices: "); Num(gN);
    for (i = 0; i < gN; i++) {
        Str255 id;
        OSType t = gDev[i]->devID;
        id[0] = 4; id[1] = (t >> 24) & 0xFF; id[2] = (t >> 16) & 0xFF; id[3] = (t >> 8) & 0xFF; id[4] = t & 0xFF;
        y += 16;
        MoveTo(24, y); Num(i + 1); DrawString("\p:  id "); DrawString(id);
        DrawString("\p   class "); Num(gDev[i]->devClass);
        DrawString("\p   resolution now "); Num(gDev[i]->resolution >> 16);
        DrawString("\p   (at launch "); Num(gOrig[i] >> 16); DrawString("\p)");
    }
    y += 32; MoveTo(16, y); DrawString("\pPress a key to set the resolution of every device listed:");
    for (k = 0; k < 6; k++) {
        y += 16; MoveTo(24, y); Num(k + 1); DrawString("\p  =  "); Num(kDpi[k]);
    }
    y += 24; MoveTo(16, y); DrawString("\pR = put back the values from launch      Q = quit");
    y += 16; MoveTo(16, y); DrawString("\pLower number = faster pointer.");
    if (gErr != noErr) { y += 24; MoveTo(16, y); DrawString("\pThe system returned error "); Num(gErr); }
}

int main(void)
{
    Rect r;
    WindowPtr w;
    EventRecord e;
    Boolean done = false;
    short i;

    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(NULL);
    InitCursor();

    SetRect(&r, 40, 60, 520, 400);
    w = NewWindow(NULL, &r, "\pTrackpad Speed", true, noGrowDocProc, (WindowPtr)-1L, true, 0);
    Scan();

    while (!done) {
        if (!WaitNextEvent(everyEvent, &e, 30, NULL)) continue;
        if (e.what == updateEvt) {
            BeginUpdate((WindowPtr)e.message);
            Draw((WindowPtr)e.message);
            EndUpdate((WindowPtr)e.message);
        } else if (e.what == keyDown) {
            char c = e.message & charCodeMask;
            if (c >= '1' && c <= '6') {
                gErr = noErr;
                for (i = 0; i < gN; i++) {
                    OSErr err = CursorDeviceUnitsPerInch(gDev[i], (Fixed)kDpi[c - '1'] << 16);
                    if (err != noErr) gErr = err;
                }
                Draw(w);
            } else if (c == 'r' || c == 'R') {
                gErr = noErr;
                for (i = 0; i < gN; i++) {
                    OSErr err = CursorDeviceUnitsPerInch(gDev[i], gOrig[i]);
                    if (err != noErr) gErr = err;
                }
                Draw(w);
            } else if (c == 'q' || c == 'Q') {
                done = true;
            }
        } else if (e.what == mouseDown) {
            WindowPtr hit;
            short part = FindWindow(e.where, &hit);
            if (part == inGoAway && TrackGoAway(hit, e.where)) done = true;
            else if (part == inDrag) DragWindow(hit, e.where, &qd.screenBits.bounds);
        }
    }
    return 0;
}

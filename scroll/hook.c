/* Two-finger scrolling for Mac OS 9. A code resource the Trackpad Scroll application loads into the
 * system heap after the system is up, never at boot; it stays until restart.
 *
 * The driver counts lines. When the front application asks for an event and has nothing to do, it is
 * given a made-up click on an arrow of its front window's scroll bar. It then calls TrackControl with its
 * own scrolling procedure, which the patch here runs once per line, without any button being held.
 * Written with the help of Claude (Anthropic). */
#include <MacTypes.h>
#include <MacMemory.h>
#include <Events.h>
#include <Gestalt.h>
#include <Memory.h>
#include <Quickdraw.h>
#include <MacWindows.h>
#include <Controls.h>
#include <Processes.h>
#include <Patches.h>
#include "Retro68Runtime.h"
#include "sc_shared.h"
#include "../driver/tp_shared.h"

#define kGNEFilterAddr ((volatile unsigned long *)0x29A)
#define kTrackControl  0xA968
#define kStillDown     0xA973
#define kApps          8
#define kUpPart        20
#define kDownPart      21
#define kMaxLines      16

typedef pascal short (*TrackProc)(ControlHandle, Point, void *);
typedef pascal void (*ActionProc)(ControlHandle, short);

static ScBlock        gSc;
unsigned long         gOldGNE;
static unsigned long  gOldTrack;
static TpScrollBlock *gDrv;
static long           gSeen, gRest;     /* gRest: eighths of a line not yet scrolled */
static ControlHandle  gFake;            /* the bar whose made-up click is on its way */
static short          gFakePart;
static long           gFakeLines;
static ProcessSerialNumber gFakeApp;
static Point          gFakeLocal, gFakeGlobal;
static unsigned long  gFakeMethod;
unsigned long         gOldStill;
long                  gStillCount;      /* StillDown answers "yes" this many more times */
static struct { ProcessSerialNumber app; void *action; } gKnown[kApps];  /* each program's scrolling procedure */
static int            gKnownNext;
void TPStillDown(void);

void TPGNEEntry(void);
long TPLook(EventRecord *ev);

/* The filter gets the event in A1 and its result in D0 and at 4(SP); TPLook returns 1 when it has
 * turned a null event into a click. */
__asm__(
"   .text\n"
"   .globl TPGNEEntry\n"
"TPGNEEntry:\n"
"   movem.l %d0-%d2/%a0-%a1, -(%sp)\n"
"   move.l  %a1, -(%sp)\n"
"   jsr     TPLook\n"
"   addq.l  #4, %sp\n"
"   tst.l   %d0\n"
"   beq.s   1f\n"
"   move.l  #1, (%sp)\n"                    /* the saved D0 */
"   move.b  #1, 24(%sp)\n"                  /* the Boolean result */
"1: movem.l (%sp)+, %d0-%d2/%a0-%a1\n"
"   tst.l   gOldGNE\n"
"   beq.s   2f\n"
"   move.l  gOldGNE, -(%sp)\n"
"2: rts\n"
/* An application may ask whether the button is still down before it tracks a click. */
"   .globl TPStillDown\n"
"TPStillDown:\n"
"   tst.l   gStillCount\n"
"   ble.s   3f\n"
"   subq.l  #1, gStillCount\n"
"   move.b  #1, 4(%sp)\n"
"   rts\n"
"3: move.l  gOldStill, -(%sp)\n"
"   rts\n"
);

static void Scroll(ControlHandle c, short part, long n, void *action, unsigned long method)
{
    ActionProc proc;
    if (action == (void *)-1L) action = (void *)(*c)->contrlAction;
    if (!action || action == (void *)-1L) return;
    proc = (ActionProc)action;
    while (n-- > 0) { proc(c, part); gSc.by[method].lines++; }
    gSc.value = (*c)->contrlValue;
}

static void *Known(const ProcessSerialNumber *app)
{
    int i;
    for (i = 0; i < kApps; i++)
        if (gKnown[i].action && gKnown[i].app.highLongOfPSN == app->highLongOfPSN &&
            gKnown[i].app.lowLongOfPSN == app->lowLongOfPSN) return gKnown[i].action;
    return 0;
}

/* A real click on an arrow shows which procedure that application scrolls with. */
static void Learn(ControlHandle c, Point start, void *action)
{
    ProcessSerialNumber me;
    short part;
    if (!action || action == (void *)-1L) return;
    part = TestControl(c, start);
    if (part != kUpPart && part != kDownPart) return;
    if (GetCurrentProcess(&me) != noErr || Known(&me)) return;
    gKnown[gKnownNext].app = me;
    gKnown[gKnownNext].action = action;
    gKnownNext = (gKnownNext + 1) % kApps;
    gSc.learned++;
}

static pascal short TPTrack(ControlHandle c, Point start, void *action)
{
    gSc.tracks++;
    if (gFake) {
        if (c == gFake || (start.h == gFakeLocal.h && start.v == gFakeLocal.v)) {
            short part = gFakePart;
            gFake = 0;
            gStillCount = 0;
            gSc.by[gFakeMethod].handled++;
            Scroll(c, part, gFakeLines, action, gFakeMethod);
            return part;
        }
        gSc.otherTracks++;
    }
    Learn(c, start, action);
    return ((TrackProc)gOldTrack)(c, start, action);
}

/* The front window's rightmost vertical scroll bar that can move. */
static ControlHandle VerticalBar(WindowPeek w)
{
    ControlHandle c, best = 0;
    int n;
    for (c = (ControlHandle)w->controlList, n = 0; c && *c && n < 64; c = (*c)->nextControl, n++) {
        const Rect *r = &(*c)->contrlRect;
        short wide = r->right - r->left, high = r->bottom - r->top;
        if (!(*c)->contrlVis || (UInt8)(*c)->contrlHilite == 255 || (*c)->contrlMax <= (*c)->contrlMin) continue;
        if (wide < 14 || wide > 17 || high < 48) continue;
        if (!best || r->left > (*best)->contrlRect.left) best = c;
    }
    return best;
}

/* Where the wanted arrow is: the Appearance settings may put both arrows at one end. */
static Boolean ArrowPoint(ControlHandle c, short part, Point *where)
{
    const Rect r = (*c)->contrlRect;
    Point p;
    p.h = (r.left + r.right) / 2;
    for (p.v = r.top + 4; p.v < r.bottom; p.v += 6)
        if (TestControl(c, p) == part) { *where = p; return true; }
    return false;
}

/* Runs inside whichever application is asking for an event. */
long TPLook(EventRecord *ev)
{
    ProcessSerialNumber front, me;
    Boolean same = false;
    WindowPeek w;
    ControlHandle bar;
    GrafPtr old;
    Point where, local;
    short part;
    long pending, value;
    unsigned long method = gSc.method;
    void *action;

    gSc.events++;
    /* A program's patches are its own, so each application is patched from inside it. Only over the
     * original routine: the patch goes on to one saved address. */
    if ((unsigned long)NGetTrapAddress(kTrackControl, ToolTrap) == gOldTrack)
        NSetTrapAddress((UniversalProcPtr)&TPTrack, kTrackControl, ToolTrap);
    if ((unsigned long)NGetTrapAddress(kStillDown, ToolTrap) == gOldStill)
        NSetTrapAddress((UniversalProcPtr)&TPStillDown, kStillDown, ToolTrap);

    if (gFake && ev->what == mouseDown && ev->where.h == gFakeGlobal.h && ev->where.v == gFakeGlobal.v)
        gSc.by[gFakeMethod].delivered++;
    if (ev->what != nullEvent) return 0;
    if (GetCurrentProcess(&me) != noErr) return 0;
    if (gFake && SameProcess(&me, &gFakeApp, &same) == noErr && same) {
        gFake = 0;
        gStillCount = 0;
        gSc.by[gFakeMethod].missed++;
    }

    if (!gDrv) {
        if (Gestalt(kTpScrollSelector, &value) != noErr || ((TpScrollBlock *)value)->magic != kTpScrollMagic)
            return 0;
        gDrv = (TpScrollBlock *)value;
        gSeen = gDrv->lines;
        gSc.driver = 1;
    }
    pending = gDrv->lines - gSeen;
    if (pending == 0) return 0;
    if (TickCount() - gDrv->tick > 30) { gSeen += pending; return 0; }      /* stale: drop it */
    if (GetFrontProcess(&front) != noErr || SameProcess(&me, &front, &same) != noErr || !same) return 0;
    if (Button()) { gSeen += pending; return 0; }

    gSeen += pending;
    gRest += pending * (long)gSc.speed;
    pending = gRest / 8;
    gRest -= pending * 8;
    if (pending == 0) return 0;
    part = pending > 0 ? kDownPart : kUpPart;
    if (pending < 0) pending = -pending;
    if (pending > kMaxLines) pending = kMaxLines;

    w = (WindowPeek)FrontWindow();
    if (!w || ((unsigned long)w & 1)) return 0;
    bar = VerticalBar(w);
    if (!bar) { gSc.by[method].noBar++; return 0; }

    if (method == kScDirect) {                          /* no click at all: run its procedure */
        action = Known(&me);
        if (!action) { gSc.by[method].noAction++; return 0; }
        Scroll(bar, part, pending, action, method);
        return 0;
    }

    GetPort(&old);
    SetPort((GrafPtr)w);
    if (!ArrowPoint(bar, part, &where)) { SetPort(old); gSc.by[method].noBar++; return 0; }
    local = where;
    LocalToGlobal(&where);
    SetPort(old);

    gFake = bar;
    gFakePart = part;
    gFakeLines = pending;
    gFakeApp = me;
    gFakeMethod = method;
    gFakeLocal = local;
    gFakeGlobal = where;
    gStillCount = 3;
    gSc.by[method].clicks++;

    if (method == kScPost) {                            /* real events in the queue, moved to the arrow */
        EvQElPtr q;
        if (PPostEvent(mouseDown, 0, &q) == noErr) { q->evtQWhere = where; q->evtQModifiers = 0; }
        if (PPostEvent(mouseUp, 0, &q) == noErr) { q->evtQWhere = where; q->evtQModifiers = btnState; }
        return 0;
    }
    ev->what = mouseDown;                               /* this null event becomes the click */
    ev->where = where;
    ev->when = TickCount();
    ev->message = 0;
    ev->modifiers = 0;                                  /* button down, no keys */
    return 1;
}

void _start(void)
{
    long old;

    RETRO68_RELOCATE();
    Retro68CallConstructors();

    /* The globals must be in the system heap too, or quitting the program would free them. */
    if ((Ptr)&gSc >= (Ptr)ApplicationZone()) return;
    if (Gestalt(kScSelector, &old) == noErr) return;

    gSc.magic = kScMagic;
    gSc.method = kScPost;
    gSc.speed = 4;
    gOldStill = (unsigned long)NGetTrapAddress(kStillDown, ToolTrap);
    gOldTrack = (unsigned long)NGetTrapAddress(kTrackControl, ToolTrap);
    if (NewGestaltValue(kScSelector, (long)&gSc) != noErr) return;
    gOldGNE = *kGNEFilterAddr;
    *kGNEFilterAddr = (unsigned long)&TPGNEEntry;
}

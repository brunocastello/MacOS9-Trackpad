/* The scroll probe's hooks: a code resource that Scroll Probe loads into the system heap after the
 * system is up, never at boot. It watches how applications use their scroll bars and changes nothing.
 * It stays until restart.
 * Written with the help of Claude (Anthropic). */
#include <MacTypes.h>
#include <MacMemory.h>
#include <Events.h>
#include <Gestalt.h>
#include <Memory.h>
#include <LowMem.h>
#include <MacWindows.h>
#include <Controls.h>
#include <Patches.h>
#include "Retro68Runtime.h"
#include "sc_shared.h"

#define kGNEFilterAddr  ((volatile unsigned long *)0x29A)
#define kTrackControl   0xA968
#define kControlDispatch 0xAA73

ScBlock       gSc;
unsigned long gOldGNE, gOldTrack, gOldDispatch;
static unsigned long gSeenTrack, gSeenClick, gSeenOther;

void TPGNEEntry(void);
void TPTrackPatch(void);
void TPDispatchPatch(void);

/* The patches only count and note the action procedure, then jump to the original: no register
 * other than the condition codes changes. */
__asm__(
"   .text\n"
"   .globl TPTrackPatch\n"
"TPTrackPatch:\n"
"   addq.l  #1, gSc+8\n"                    /* gSc.trackCalls */
"   move.l  4(%sp), gSc+24\n"               /* gSc.trackAction */
"   move.l  gOldTrack, -(%sp)\n"
"   rts\n"
"   .globl TPDispatchPatch\n"
"TPDispatchPatch:\n"
"   cmp.w   #10, %d0\n"                     /* HandleControlClick */
"   bne.s   1f\n"
"   addq.l  #1, gSc+12\n"                   /* gSc.clickCalls */
"   move.l  4(%sp), gSc+28\n"               /* gSc.clickAction */
"   bra.s   2f\n"
"1: addq.l  #1, gSc+16\n"                   /* gSc.otherCalls */
"2: move.l  gOldDispatch, -(%sp)\n"
"   rts\n"
"   .globl TPGNEEntry\n"
"TPGNEEntry:\n"
"   movem.l %d0-%d2/%a0-%a1, -(%sp)\n"
"   jsr     TPLook\n"
"   movem.l (%sp)+, %d0-%d2/%a0-%a1\n"
"   tst.l   gOldGNE\n"
"   beq.s   3f\n"
"   move.l  gOldGNE, -(%sp)\n"
"3: rts\n"
);

static ScApp *AppEntry(const unsigned char *name)
{
    unsigned long i, j;
    for (i = 0; i < gSc.napps; i++) {
        for (j = 0; j <= name[0] && gSc.app[i].name[j] == name[j]; j++) {}
        if (j > name[0]) return &gSc.app[i];
    }
    if (gSc.napps >= kScApps) return 0;
    for (j = 0; j <= name[0]; j++) gSc.app[gSc.napps].name[j] = name[j];
    return &gSc.app[gSc.napps++];
}

/* Runs inside whichever application is asking for an event. */
void TPLook(void)
{
    const unsigned char *cur = (const unsigned char *)0x910;       /* CurApName */
    ScApp *a;
    WindowPeek w;
    ControlHandle c;
    unsigned long controls = 0, bars = 0;
    int n;

    if (gSc.stage == 0) return;
    gSc.events++;
    if (cur[0] == 0 || cur[0] > 31) return;
    a = AppEntry(cur);
    if (!a) return;
    a->events++;

    /* Calls seen since the last event belong, near enough, to whoever is asking now. */
    if (gSc.trackCalls != gSeenTrack) {
        a->trackCalls += gSc.trackCalls - gSeenTrack;
        a->trackAction = gSc.trackAction;
        gSeenTrack = gSc.trackCalls;
    }
    if (gSc.clickCalls != gSeenClick) {
        a->clickCalls += gSc.clickCalls - gSeenClick;
        a->clickAction = gSc.clickAction;
        gSeenClick = gSc.clickCalls;
    }
    if (gSc.otherCalls != gSeenOther) {
        a->otherCalls += gSc.otherCalls - gSeenOther;
        gSeenOther = gSc.otherCalls;
    }

    if (gSc.stage >= 3) {
        /* A program's patches are its own, so each application is patched from inside it. Only over
         * the original routine: the patch jumps to one saved address. */
        unsigned long t = (unsigned long)NGetTrapAddress(kTrackControl, ToolTrap);
        unsigned long d = (unsigned long)NGetTrapAddress(kControlDispatch, ToolTrap);
        if (t == gOldTrack) NSetTrapAddress((UniversalProcPtr)&TPTrackPatch, kTrackControl, ToolTrap);
        if (d == gOldDispatch) NSetTrapAddress((UniversalProcPtr)&TPDispatchPatch, kControlDispatch, ToolTrap);
        a->patch = ((t == gOldTrack || t == (unsigned long)&TPTrackPatch) &&
                    (d == gOldDispatch || d == (unsigned long)&TPDispatchPatch)) ? 1 : 2;
    }

    if (gSc.stage < 2) return;
    w = (WindowPeek)FrontWindow();
    if (!w || ((unsigned long)w & 1)) return;
    a->windows++;
    for (c = (ControlHandle)w->controlList, n = 0; c && *c && n < 64; c = (*c)->nextControl, n++) {
        const Rect *r = &(*c)->contrlRect;
        short wide = r->right - r->left, high = r->bottom - r->top;
        controls++;
        if (!(*c)->contrlVis) continue;
        if ((wide >= 14 && wide <= 17 && high >= 48) || (high >= 14 && high <= 17 && wide >= 48)) {
            if (bars == 0 || (wide <= 17 && high >= 48)) {          /* prefer a vertical one */
                a->barTopLeft = *(const unsigned long *)&r->top;
                a->barBottomRight = *(const unsigned long *)&r->bottom;
                a->value = (*c)->contrlValue;
                a->min = (*c)->contrlMin;
                a->max = (*c)->contrlMax;
                a->barAction = (unsigned long)(*c)->contrlAction;
            }
            bars++;
        }
    }
    a->controls = controls;
    a->bars = bars;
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
    gOldTrack = (unsigned long)NGetTrapAddress(kTrackControl, ToolTrap);
    gOldDispatch = (unsigned long)NGetTrapAddress(kControlDispatch, ToolTrap);
    if (NewGestaltValue(kScSelector, (long)&gSc) != noErr) return;
    gOldGNE = *kGNEFilterAddr;
    *kGNEFilterAddr = (unsigned long)&TPGNEEntry;
}

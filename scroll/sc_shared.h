/* What the Trackpad Scroll probe publishes through Gestalt. Every field is 4 bytes or a 32 byte
 * string, so the 68K extension and the PowerPC viewer lay it out the same way. */
#ifndef SC_SHARED_H
#define SC_SHARED_H

#define kScSelector 'TPsc'
#define kScMagic    0x53435032UL        /* 'SCP2' */
#define kScApps     14

typedef struct {
    unsigned char name[32];             /* Pascal string: the application */
    unsigned long events;               /* times its event loop passed the filter */
    unsigned long windows;              /* times it had a front window */
    unsigned long controls, bars;       /* last seen in the front window */
    unsigned long barTopLeft, barBottomRight;
    long          value, min, max;
    unsigned long barAction;            /* the action procedure stored in the bar, if any */
    unsigned long trackCalls, clickCalls, otherCalls;   /* TrackControl, HandleControlClick, other */
    unsigned long trackAction, clickAction;             /* the action procedure it passed */
    unsigned long patch;                                /* 1 observed, 2 someone else had patched */
} ScApp;

typedef struct {
    unsigned long          magic;
    volatile unsigned long events, trackCalls, clickCalls, otherCalls, napps;
    volatile unsigned long trackAction, clickAction;
    volatile unsigned long stage;       /* 0 off, 1 count, 2 look at windows, 3 watch the bars */
    ScApp                  app[kScApps];
} ScBlock;

#endif

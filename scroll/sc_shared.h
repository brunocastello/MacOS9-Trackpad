/* What Trackpad Scroll's hooks report through Gestalt. 4 byte fields only. */
#ifndef SC_SHARED_H
#define SC_SHARED_H

#define kScSelector 'TPs5'
#define kScMagic    0x53435035UL        /* 'SCP5' */

/* The ways of making an application scroll, chosen in Trackpad Scroll to find the one that works. */
enum { kScRewrite = 1, kScPost = 2, kScDirect = 3, kScMethods = 4 };

typedef struct {
    unsigned long clicks;               /* arrow clicks made up for an application */
    unsigned long delivered;            /* ...whose mouse down was seen reaching it */
    unsigned long handled;              /* ...that reached TrackControl */
    unsigned long missed;               /* ...that did not */
    unsigned long lines;                /* calls to the scrolling procedure */
    unsigned long noBar;                /* no usable scroll bar in the front window */
    unsigned long noAction;             /* method 3: its procedure not learned yet */
} ScCounts;

typedef struct {
    unsigned long          magic;
    volatile unsigned long method;
    volatile unsigned long speed;       /* lines per 8 ticks of the driver */
    volatile unsigned long events;      /* event loop passes seen */
    volatile unsigned long driver;      /* the driver's block was found */
    volatile unsigned long tracks, otherTracks, learned;    /* TrackControl calls; procedures learned */
    volatile          long value;       /* of the last bar scrolled, afterwards */
    ScCounts               by[kScMethods];
} ScBlock;

#endif

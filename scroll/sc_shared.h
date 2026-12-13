/* What Trackpad Scroll's hooks report through Gestalt. 4 byte fields only. */
#ifndef SC_SHARED_H
#define SC_SHARED_H

#define kScSelector 'TPs3'
#define kScMagic    0x53435033UL        /* 'SCP3' */

typedef struct {
    unsigned long          magic;
    volatile unsigned long events;      /* event loop passes seen */
    volatile unsigned long clicks;      /* arrow clicks made up for an application */
    volatile unsigned long handled;     /* ...that reached TrackControl */
    volatile unsigned long missed;      /* ...that did not */
    volatile unsigned long noBar;       /* scrolls with no usable scroll bar in the front window */
    volatile unsigned long lines;       /* lines sent to action procedures */
    volatile unsigned long driver;      /* the driver's block was found */
    volatile          long value;       /* of the last bar scrolled, afterwards */
} ScBlock;

#endif

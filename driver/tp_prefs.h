/* The settings: kept in a file in the Preferences folder, read by the driver when it loads, and changed
 * live by the control panel through Gestalt. 4 byte fields only. */
#ifndef TP_PREFS_H
#define TP_PREFS_H

#define kTpPrefsSelector 'TPcf'                 /* the driver's live TpPrefs */
#define kTpPrefsMagic    0x54504631UL           /* 'TPF1' */
#define kTpPrefsFile     "\pTrackpad Gestures Prefs"

typedef struct {
    UInt32 magic;
    UInt32 pointerSpeed;                        /* 1 slow ... 5 fast */
    UInt32 scrollSpeed;                         /* 1 slow ... 5 fast */
    UInt32 tap, secondary, scroll, invert, drag;    /* 0 or 1 */
} TpPrefs;

static const TpPrefs kTpDefaults = { kTpPrefsMagic, 3, 3, 1, 1, 1, 0, 0 };
static const long kTpPointerDpi[5] = { 400, 300, 200, 150, 100 };  /* more dots per inch, slower */
static const unsigned long kTpScrollRate[5] = { 2, 3, 4, 6, 10 };   /* lines per 8 ticks */

static int TpPrefsValid(const TpPrefs *p)
{
    return p->magic == kTpPrefsMagic && p->pointerSpeed >= 1 && p->pointerSpeed <= 5 &&
           p->scrollSpeed >= 1 && p->scrollSpeed <= 5;
}

#endif

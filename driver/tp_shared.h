/* The block the driver publishes through Gestalt and the logger app reads. */
#ifndef TP_SHARED_H
#define TP_SHARED_H

#define kTpSelector   'TPdb'
#define kTpScrollSelector 'TPsl'        /* a TpScrollBlock, for the 68K scrolling code */
#define kTpScrollMagic    0x54505331UL  /* 'TPS1' */
#define kTpMagic      0x54504235UL      /* 'TPB5' */
#define kTpReportMax  96
#define kTpPhases     6
#define kTpQuota      300               /* records kept per capture step */
#define kTpRecMax     (kTpPhases * kTpQuota)
#define kTpDefaultDpi 200
#define kTpReportLen  81

enum { kTpStLoaded = 0, kTpStConfigure, kTpStReadMode, kTpStWriteMode, kTpStVerifyMode,
       kTpStFindPipe, kTpStRead, kTpStStopped };

typedef struct {                        /* 4 byte fields only: 68K and PowerPC agree */
    UInt32          magic;
    volatile SInt32 lines;              /* running total, positive = scroll down */
    volatile UInt32 tick;               /* when it last changed */
} TpScrollBlock;

typedef struct {
    UInt32 tick;
    UInt16 len;
    UInt8  phase;
    UInt8  pad;
    UInt8  data[kTpReportMax];
} TpRecord;

typedef struct {
    UInt32          magic;
    volatile UInt32 stage;              /* last stage started */
    volatile SInt32 lastErr;
    volatile UInt32 errStage;
    volatile UInt32 reads;              /* reports received */
    volatile UInt32 readErrors;
    volatile UInt32 lastLen;
    volatile UInt32 phase;              /* set by the app: 0 = not recording */
    volatile UInt32 recCount;
    volatile UInt32 perPhase[kTpPhases + 1];
    UInt8           modeBefore[8];
    UInt8           modeAfter[8];
    UInt32          ifaceNum;
    volatile UInt8  last[kTpReportMax];
    TpRecord        rec[kTpRecMax];
    void * volatile cursor;             /* the driver's CursorDevicePtr */
    volatile UInt32 dpi;                /* what the app last set on it */
    volatile UInt32 flipX, flipY;       /* set by the app */
    volatile UInt32 fingers;
    volatile SInt32 cursorErr;
    volatile UInt32 tapOff;             /* set by the app */
    volatile UInt32 taps, rightClicks;
    volatile UInt32 inits, sleeps, wakes, restarts, shortReports;
    volatile UInt32 scrollState;        /* how far setting up the scrolling code got */
} TpBlock;

#endif

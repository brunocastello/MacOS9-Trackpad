/* The block the driver publishes through Gestalt and the logger app reads. */
#ifndef TP_SHARED_H
#define TP_SHARED_H

#define kTpSelector   'TPdb'
#define kTpScrollSelector 'TPsl'        /* a TpScrollBlock, for the 68K scrolling code */
#define kTpScrollMagic    0x54505331UL  /* 'TPS1' */
#define kTpMagic      0x54504241UL      /* 'TPBA' */
#define kTpEvents     48
#define kTpReportMax  96
#define kTpDefaultDpi 200
#define kTpReportLen  81

enum { kTpStLoaded = 0, kTpStConfigure, kTpStReadMode, kTpStWriteMode, kTpStVerifyMode,
       kTpStFindPipe, kTpStRead, kTpStStopped, kTpStProbe, kTpStReset, kTpStSetConfig };

typedef struct {                        /* 4 byte fields only: 68K and PowerPC agree */
    UInt32          magic;
    volatile SInt32 lines;              /* running total, positive = scroll down */
    volatile UInt32 tick;               /* when it last changed */
} TpScrollBlock;

typedef struct {
    volatile UInt32 tick, what;         /* one of the letters below */
    volatile SInt32 value;
    volatile UInt32 stage;
} TpEvent;                              /* 'S' sleep, 'W' wake, 'E' request ended with an error, 'R' refused at once,
                                         * 'C' stall cleared, 'A' read taken back, 'G' started again, '1' first report since then,
                                         * 'P' parked for the sleep, 'D' the device's answer to GET_STATUS,
                                         * 'U' result of the USB reset, 'F' of the configuration after it */

typedef struct {
    UInt32          magic;
    volatile UInt32 stage;              /* last stage started */
    volatile SInt32 lastErr;
    volatile UInt32 errStage;
    volatile UInt32 reads;              /* reports received */
    volatile UInt32 readErrors;
    volatile UInt32 lastLen;
    UInt8           modeBefore[8];
    UInt8           modeAfter[8];
    UInt32          ifaceNum;
    volatile UInt8  last[kTpReportMax];
    void * volatile cursor;             /* the driver's CursorDevicePtr */
    volatile UInt32 dpi;                /* what the app last set on it */
    volatile UInt32 flipX, flipY;       /* set by the app */
    volatile UInt32 fingers;
    volatile SInt32 cursorErr;
    volatile UInt32 tapOff;             /* set by the app */
    volatile UInt32 taps, rightClicks;
    volatile UInt32 inits, sleeps, wakes, restarts, shortReports;
    volatile UInt32 scrollState;        /* how far setting up the scrolling code got */
    volatile UInt32 relevels;           /* the sensors' resting level was wrong and was taken again */
    volatile UInt32 revived;            /* the reads had stopped and were started again */
    volatile UInt32 aborts;             /* a read without an answer was taken back */
    volatile SInt32 abortErr;
    volatile UInt32 cursorLost, cursorMade, cursorAgain;    /* the cursor device; asked for once more */
    volatile UInt32 clears;             /* stalls cleared */
    volatile UInt32 events;             /* total; the last ones are kept */
    TpEvent         event[kTpEvents];
    volatile UInt8  levelWas[32], levelNow[32];             /* at the last relevel: 16 X, 16 Y */
} TpBlock;

#endif

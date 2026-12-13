/* The block the driver publishes through Gestalt and the logger app reads. */
#ifndef TP_SHARED_H
#define TP_SHARED_H

#define kTpSelector   'TPdb'
#define kTpMagic      0x54504231UL      /* 'TPB1' */
#define kTpReportMax  96
#define kTpPhases     6
#define kTpQuota      300               /* records kept per capture step */
#define kTpRecMax     (kTpPhases * kTpQuota)

enum { kTpStLoaded = 0, kTpStConfigure, kTpStReadMode, kTpStWriteMode, kTpStVerifyMode,
       kTpStFindPipe, kTpStRead, kTpStStopped };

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
} TpBlock;

#endif

/* Trackpad Driver, stage 2: takes the iBook G4 mid-2005 trackpad (05AC:030B), switches it to raw
 * sensor mode, turns finger position and the button into pointer movement and the gestures.
 *
 * Protocol facts (mode request, report size) from Linux drivers/input/mouse/appletouch.c. The shape of
 * the Mac OS USB class driver follows Apple's DDK conventions as shown by the MIT-licensed projects
 * piperamirez/lofree-flow2-os9-driver and downwithbgp/USBMIDI9.
 * Written with the help of Claude (Anthropic). */
#include <MacTypes.h>
#include <MacErrors.h>
#include <Events.h>
#include <Gestalt.h>
#include <Files.h>
#include <Folders.h>
#include <Memory.h>
#include <MixedMode.h>
#include <CodeFragments.h>
#include <USB.h>
#include <CursorDevices.h>
#include <Notification.h>
#include <Timer.h>
#include "tp_shared.h"
#include "motion.h"
#include "tp_prefs.h"
#include "../scroll/sc_shared.h"

/* The 68K scrolling code (scroll/hook.c), made into bytes by the build. */
static const unsigned char kHook[] = {
#include "hook_blob.inc"
};
#define kGNEFilter   ((volatile UInt32 *)0x29A)
#define kApplZone    ((volatile UInt32 *)0x2AA)
#define kCurApName   ((const UInt8 *)0x910)
#define kHookDelay   3600              /* ticks: without a Finder, the filter may go in after a minute */

#define kVendorApple     0x05AC
#define kProductTrackpad 0x030B
#define kMaxDepth        8
#define kMaxStalls       20
#define kMaxReinits      20
#define kFastRetries     20             /* starts a second apart; then */
#define kSlowRetry       10             /* seconds between them */
#define kLogged          4              /* failed starts that are listed; the rest are only counted */
#define kWakeLook        3              /* seconds after a wake */
#define kNoteAgain       600            /* ticks */

typedef OSStatus (*TpUSBCall)(USBPB *pb);
typedef OSStatus (*TpClearStall)(USBPipeRef ref);

static TpUSBCall    fpConfigureInterface, fpDeviceRequest, fpFindNextPipe, fpIntRead, fpResetDevice;
static TpClearStall fpClearStall, fpAbortPipe;
static TpBlock      gBlk;
static TpScrollBlock gScroll;
static TpPrefs       gPrefs;
static struct { USBPB pb; UInt8 pad[128]; } gIo;    /* the USL writes past the USBPB */
static USBInterfaceRef gIface;
static USBPipeRef      gPipe;
static UInt8           gMode[8], gStatus[2];
static UInt8           gReport[kTpReportMax];
static volatile UInt32 gRemoving, gStage, gDepth, gStalls, gReinits;
static volatile UInt32 gAsleep, gRetries, gWait, gWakeLook, gWakeReads, gFirst;
static TpMotion        gMotion;
static CursorDevicePtr gCursor;
static UInt8           gButton;
static UInt32          gClicking;
static UInt8           gControl;       /* we are holding Control down for a secondary click */

static void Step(void);
static void AskForCursor(void);
static Boolean CursorThere(void);

static void Event(UInt32 what, SInt32 value)
{
    TpEvent *e = &gBlk.event[gBlk.events % kTpEvents];
    e->tick = TickCount();
    e->what = what;
    e->value = value;
    e->stage = gStage;
    gBlk.events++;
}

static void Fail(OSStatus err)
{
    gBlk.lastErr = err;
    gBlk.errStage = gStage;
}

static void Copy(volatile UInt8 *to, const UInt8 *from, UInt32 n)
{
    while (n--) *to++ = *from++;
}

/* Mac OS 9 has no second button: its secondary click is Control-click. Events take their modifiers from
 * the low-memory KeyMap, so Control (key code 0x3B) is set there for as long as the button is down. */
static void ControlKey(UInt8 down)
{
    volatile UInt8 *map = (volatile UInt8 *)0x174;
    if (down) {
        if (map[7] & 0x08) return;              /* already held on the keyboard: leave it to the user */
        map[7] |= 0x08;
        gControl = 1;
    } else if (gControl) {
        map[7] &= (UInt8)~0x08;
        gControl = 0;
    }
}

static void PressButton(UInt8 down, UInt8 secondary)
{
    if (!gCursor || down == gButton) return;
    gButton = down;
    if (down) {
        if (secondary) { ControlKey(1); gBlk.rightClicks++; }
        (void)CursorDeviceButtonDown(gCursor);
    } else {
        (void)CursorDeviceButtonUp(gCursor);
        ControlKey(0);
    }
}

static ScBlock *gHook;
static UInt32   gLoadTick;
static UInt8    gHooked, gSystemUp;

/* At system task time: the code goes to the system heap and sets itself up, but nothing calls it yet. */
static void LoadScrolling(void)
{
    Ptr code;
    long value;
    UInt32 appZone;
    if (gLoadTick) return;
    gLoadTick = TickCount();
    gBlk.scrollState = 1;
    code = NewPtrSys(sizeof(kHook));
    if (!code) return;
    gBlk.scrollState = 2;
    BlockMove(kHook, code, sizeof(kHook));              /* BlockMove, so the caches are flushed */
    /* The code puts its globals in the application heap if it lies above that heap's start, and while the
     * system is starting up the comparison means nothing. With no application zone it takes the system
     * heap. */
    appZone = *kApplZone;
    *kApplZone = 0;
    (void)CallUniversalProc((UniversalProcPtr)code, 0); /* 68K code, no arguments, no result */
    *kApplZone = appZone;
    gBlk.scrollState = 3;
    if (Gestalt(kScSelector, &value) == noErr && ((ScBlock *)value)->magic == kScMagic)
        gHook = (ScBlock *)value;
    if (gHook) gBlk.scrollState = 4;
}

/* Looked for at every report: once the Finder runs, the system is up. */
static void WatchForFinder(void)
{
    const UInt8 *n = kCurApName;
    if (!gSystemUp && n[0] == 6 && n[1] == 'F' && n[2] == 'i' && n[3] == 'n' && n[4] == 'd' && n[5] == 'e' && n[6] == 'r')
        gSystemUp = 1;
}

/* At interrupt level, on the first two-finger scroll: two stores put the event filter in place. */
static void StartScrolling(void)
{
    if (gHooked || !gHook || (!gSystemUp && TickCount() - gLoadTick < kHookDelay)) return;
    *(volatile UInt32 *)gHook->oldSlot = *kGNEFilter;
    *kGNEFilter = gHook->entry;
    gHooked = 1;
    gBlk.scrollState = 5;
}

static void Pointer(void)
{
    int dx, dy;
    gMotion.dragOn = gPrefs.drag;
    TpMotionFrame(&gMotion, gReport, &dx, &dy);
    gBlk.fingers = gMotion.fingers;
    if (gBlk.relevels != (UInt32)gMotion.relevels) {
        gBlk.relevels = gMotion.relevels;
        Copy(gBlk.levelWas, gMotion.levelWas, 32);
        Copy(gBlk.levelNow, gMotion.levelNow, 32);
    }
    WatchForFinder();
    if (gMotion.scroll && gPrefs.scroll) {
        gScroll.lines += gPrefs.invert ? -gMotion.scroll : gMotion.scroll;
        gScroll.tick = TickCount();
        StartScrolling();
    }
    if (!CursorThere()) return;
    if (gBlk.flipX) dx = -dx;
    if (gBlk.flipY) dy = -dy;
    if (dx || dy) (void)CursorDeviceMove(gCursor, dx, dy);
    {
        UInt32 tap = (gMotion.button && gPrefs.tap && !gBlk.tapOff);
        if (gMotion.click > 0 && gMotion.clickRight && !gPrefs.secondary) tap = 0;
        if (tap && !gClicking) gBlk.taps++;
        gClicking = tap;
        /* Secondary: a two-finger tap, or the button pressed with two fingers on the pad. */
        PressButton((UInt8)((gReport[kTpReportLen - 1] & 1) | tap),
                    (UInt8)(gPrefs.secondary && (tap ? gMotion.click > 0 && gMotion.clickRight : gMotion.twoRecently > 0)));
    }
}

static void ClearStall(void)
{
    OSStatus err = fpClearStall(gPipe);
    gBlk.clears++;
    if (gRetries <= kLogged) Event('C', err);
}

static void Restart(void)
{
    gMotion.started = 0;
    gMotion.touching = 0;
    gMotion.have = 0;
    gMotion.click = 0;
    gMotion.twoRecently = 0;
    gMotion.hold = gMotion.dragging = gMotion.again = gMotion.button = 0;
    gBlk.restarts++;
    PressButton(0, 0);
    gStage = kTpStReadMode;
}

/* One completion routine for the whole chain: configure, mode switch, then reads for good. */
static void Done(USBPB *pb)
{
    OSStatus st = pb->usbStatus;
    UInt32 i;

    if (gRemoving) return;
    if (st != noErr && gRetries <= kLogged) Event('E', st);

    switch (gStage) {
    case kTpStConfigure:
        if (st != noErr) { Fail(st); gStage = kTpStStopped; break; }
        gStage = kTpStReadMode;
        break;
    case kTpStReadMode:
        if (st != noErr) { Fail(st); gStage = kTpStFindPipe; break; }
        for (i = 0; i < 8; i++) gBlk.modeBefore[i] = gMode[i];
        gMode[0] = 0x04;                                /* raw sensor mode */
        gStage = kTpStWriteMode;
        break;
    case kTpStWriteMode:
        if (st != noErr) { Fail(st); gStage = kTpStFindPipe; break; }
        gStage = kTpStVerifyMode;
        break;
    case kTpStVerifyMode:
        if (st != noErr) Fail(st);
        else for (i = 0; i < 8; i++) gBlk.modeAfter[i] = gMode[i];
        gStage = kTpStFindPipe;
        break;
    case kTpStFindPipe:
        if (st != noErr) { Fail(st); gStage = kTpStStopped; break; }
        gPipe = pb->usbReference;
        gStage = kTpStRead;
        break;
    case kTpStRead:
        if (st == noErr) {
            UInt32 n = pb->usbActCount;
            if (n > kTpReportMax) n = kTpReportMax;
            gBlk.reads++;
            gStalls = gRetries = 0;
            if (gFirst) { gFirst = 0; Event('1', (SInt32)pb->usbActCount); }
            gBlk.lastLen = n;
            Copy(gBlk.last, gReport, kTpReportMax);
            if (n == kTpReportLen) { gReinits = 0; Pointer(); }
            else if (n != 0 && gReinits < kMaxReinits) {          /* back in mouse mode */
                gBlk.shortReports++;
                gReinits++;
                Restart();
            }
        } else {
            gBlk.readErrors++;
            Fail(st);
            if (st == kUSBPipeStalledError && gStalls < kMaxStalls) {
                gStalls++;
                ClearStall();
            } else
                gStage = kTpStStopped;
        }
        break;
    case kTpStProbe:                                    /* does the device itself still answer? */
        Event('D', st);
        gStage = st == noErr ? kTpStReadMode : kTpStReset;
        break;
    /* A sleep can make the pad forget its USB address: then nothing reaches it any more. A reset of its port has the system
     * give it the address again. It is alone in its device, the keyboard is not on USB. */
    case kTpStReset:
        Event('U', st);
        gStage = st == noErr ? kTpStSetConfig : kTpStStopped;
        break;
    case kTpStSetConfig:
        Event('F', st);
        gStage = st == noErr ? kTpStReadMode : kTpStStopped;
        break;
    default:
        gStage = kTpStStopped;
        break;
    }
    /* Once a sleep has begun, nothing new is sent: a request cut off by it may leave the pad deaf. After the wake Tick
     * starts again from the mode. */
    if (gAsleep) {
        if (gStage != kTpStStopped) Event('P', st);
        gStage = kTpStStopped;
    }
    Step();
}

static void Request(UInt8 type, UInt8 request)
{
    gIo.pb.usb.cntl.BMRequestType = type;               /* class request to the interface */
    gIo.pb.usb.cntl.BRequest = request;
    gIo.pb.usb.cntl.WValue = 0x0300;                    /* feature report 0 */
    gIo.pb.usb.cntl.WIndex = 0;
    gIo.pb.usbBuffer = gMode;
    gIo.pb.usbReqCount = 8;
}

static void Step(void)
{
    OSStatus err;

    gBlk.stage = gStage;
    /* The depth limit stops a stack overflow if completions ever run inside the call. */
    if (gRemoving || gStage == kTpStStopped || gDepth >= kMaxDepth) return;
    gDepth++;

    gIo.pb.pbVersion = kUSBCurrentPBVersion;
    gIo.pb.pbLength = sizeof(gIo);
    gIo.pb.usbReference = (gStage == kTpStRead) ? gPipe : gIface;
    gIo.pb.usbCompletion = Done;
    gIo.pb.usbStatus = noErr;
    gIo.pb.usbBuffer = nil;
    gIo.pb.usbReqCount = 0;
    gIo.pb.usbActCount = 0;
    gIo.pb.usbFlags = 0;
    gIo.pb.usbClassType = 0;
    gIo.pb.usbSubclass = 0;
    gIo.pb.usbProtocol = 0;
    gIo.pb.usbOther = 0;
    gIo.pb.usb.cntl.WValue = 0;
    gIo.pb.usb.cntl.WIndex = 0;

    switch (gStage) {
    case kTpStConfigure:
        err = fpConfigureInterface(&gIo.pb);
        break;
    case kTpStReadMode:
    case kTpStVerifyMode:
        Request(0xA1, 1);                               /* IN, GET_REPORT */
        err = fpDeviceRequest(&gIo.pb);
        break;
    case kTpStWriteMode:
        Request(0x21, 9);                               /* OUT, SET_REPORT */
        err = fpDeviceRequest(&gIo.pb);
        break;
    case kTpStProbe:
        gIo.pb.usb.cntl.BMRequestType = 0x80;           /* standard, device, IN */
        gIo.pb.usb.cntl.BRequest = 0;                   /* GET_STATUS */
        gIo.pb.usbBuffer = gStatus;
        gIo.pb.usbReqCount = 2;
        err = fpDeviceRequest(&gIo.pb);
        break;
    case kTpStReset:
        err = fpResetDevice(&gIo.pb);                   /* takes the interface's reference too */
        break;
    case kTpStSetConfig:
        gIo.pb.usb.cntl.BMRequestType = 0x00;           /* standard, device, OUT */
        gIo.pb.usb.cntl.BRequest = 9;                   /* SET_CONFIGURATION */
        gIo.pb.usb.cntl.WValue = 1;
        err = fpDeviceRequest(&gIo.pb);
        break;
    case kTpStFindPipe:
        gIo.pb.usbFlags = kUSBIn;
        gIo.pb.usbClassType = kUSBInterrupt;
        err = fpFindNextPipe(&gIo.pb);
        break;
    default:
        gIo.pb.usbBuffer = gReport;
        gIo.pb.usbReqCount = kTpReportLen;              /* one raw report on this model */
        err = fpIntRead(&gIo.pb);
        /* A read that ended with an error leaves the pipe stalled, whatever the error was, and then every new one is
         * refused until that is cleared. Refused means that no completion comes, so once more is safe; never a loop. */
        if (err == kUSBPipeStalledError) {
            ClearStall();
            gIo.pb.usbStatus = noErr;
            err = fpIntRead(&gIo.pb);
        }
        break;
    }

    /* As in Apple's samples: noErr and kUSBPending both mean the completion will run. Never submit
     * the block a second time on a guess. Anything else: no completion is coming. */
    if (err != noErr && err != kUSBPending) {
        if (gRetries <= kLogged) Event('R', err);
        Fail(err);
        gStage = kTpStStopped;
        gBlk.stage = kTpStStopped;
    }
    gDepth--;
}

/* Once a second, at interrupt level. Around a sleep a read can end with an error after the wake was announced; nothing else
 * would start the reads again. Not while asleep: the controller is suspended then. The pad may send nothing while nobody
 * touches it, so silence is no error. Only once after a wake a read that got nothing is taken back and posted again, as
 * the Bluetooth module on the same controller needs it. */
static TMTask   gTimer;
static TimerUPP gTimerProc;
static UInt8    gTimerIn;

static pascal void Tick(TMTaskPtr task)
{
    if (gRemoving) return;
    if (!gAsleep) {
        if (gStage == kTpStStopped) {                   /* nothing in flight: safe to start */
            if (gRetries < kFastRetries || ++gWait >= kSlowRetry) {
                gWait = 0;
                gRetries++;
                gStalls = 0;
                gBlk.revived++;
                gFirst = 1;
                if (gRetries <= kLogged) Event('G', (SInt32)gRetries);
                Restart();
                if (gRetries % 4 == 2) gStage = kTpStProbe;       /* and the reset, if there is no answer */
                Step();
            }
        } else if (gWakeLook && --gWakeLook == 0 && gStage == kTpStRead && gBlk.reads == gWakeReads) {
            gBlk.aborts++;
            Event('A', 0);
            gBlk.abortErr = fpAbortPipe(gPipe);         /* the read ends with an error; the next tick starts again */
        }
    }
    PrimeTime((QElemPtr)task, 1000);
}

static void StopTimer(void)
{
    if (!gTimerIn) return;
    gTimerIn = 0;
    RmvTime((QElemPtr)&gTimer);
}

static void StartTimer(void)
{
    StopTimer();
    if (!gTimerProc) gTimerProc = NewTimerUPP(Tick);
    if (!gTimerProc) return;
    gTimer.tmAddr = gTimerProc;
    gTimer.tmWakeUp = 0;
    gTimer.tmReserved = 0;
    InsTime((QElemPtr)&gTimer);
    gTimerIn = 1;
    PrimeTime((QElemPtr)&gTimer, 1000);
}

static OSStatus Find(CFragConnectionID conn, ConstStr255Param name, void *out)
{
    CFragSymbolClass cls;
    return FindSymbol(conn, name, (Ptr *)out, &cls);
}

static OSStatus LoadUSB(void)
{
    CFragConnectionID conn;
    Ptr mainAddr;
    Str255 why;
    OSStatus err = GetSharedLibrary("\pUSBServicesLib", kPowerPCCFragArch, kReferenceCFrag, &conn, &mainAddr, why);
    if (err == noErr) err = Find(conn, "\pUSBConfigureInterface", &fpConfigureInterface);
    if (err == noErr) err = Find(conn, "\pUSBDeviceRequest", &fpDeviceRequest);
    if (err == noErr) err = Find(conn, "\pUSBFindNextPipe", &fpFindNextPipe);
    if (err == noErr) err = Find(conn, "\pUSBIntRead", &fpIntRead);
    if (err == noErr) err = Find(conn, "\pUSBClearPipeStallByReference", &fpClearStall);
    if (err == noErr) err = Find(conn, "\pUSBAbortPipeByReference", &fpAbortPipe);
    if (err == noErr) err = Find(conn, "\pUSBResetDevice", &fpResetDevice);
    return err;
}

/* At system task time. Anything wrong with the file leaves the defaults. */
static void LoadPrefs(void)
{
    short vRef, ref;
    long dir, n = sizeof(TpPrefs);
    FSSpec spec;
    TpPrefs p;
    gPrefs = kTpDefaults;
    if (FindFolder(kOnSystemDisk, kPreferencesFolderType, kDontCreateFolder, &vRef, &dir) == noErr &&
        FSMakeFSSpec(vRef, dir, kTpPrefsFile, &spec) == noErr && FSpOpenDF(&spec, fsRdPerm, &ref) == noErr) {
        if (FSRead(ref, &n, &p) == noErr && n == sizeof(TpPrefs) && TpPrefsValid(&p)) gPrefs = p;
        (void)FSClose(ref);
    }
    if (NewGestaltValue(kTpPrefsSelector, (long)&gPrefs) != noErr)
        (void)ReplaceGestaltValue(kTpPrefsSelector, (long)&gPrefs);
}

/* At system task time: the system takes memory and reads a resource for it. */
static void MakeCursor(void)
{
    CursorDevicePtr dev = nil;
    OSErr err;
    if (gCursor) return;
    err = CursorDeviceNewDevice(&dev);
    if (err != noErr || !dev) { gBlk.cursorErr = err; return; }
    dev->refCon = (long)&gBlk;                          /* how CursorThere knows it */
    (void)CursorDeviceSetAcceleration(dev, 0x00010000);
    (void)CursorDeviceSetButtons(dev, 1);
    gBlk.dpi = kTpPointerDpi[gPrefs.pointerSpeed - 1];
    (void)CursorDeviceUnitsPerInch(dev, (Fixed)gBlk.dpi << 16);
    gBlk.cursorMade++;
    gBlk.cursor = dev;
    gCursor = dev;                                      /* last: reports may come in between */
}

/* A sleep makes the system throw away all cursor devices and set up its own again, without a word to this driver.
 * Moving the old one would then write to memory that is no longer ours, so every report looks for it in the system's
 * list first. If it is gone, a notification without any alert gets us to system task time, where a new one can be made. */
static NMRec gNote;
static NMUPP gNoteProc;

static UInt32 gNoteTick;

static pascal void NoteDone(NMRecPtr note)
{
    (void)NMRemove(note);
    if (!gRemoving) MakeCursor();
}

static void AskForCursor(void)
{
    if (!gNoteProc || gRemoving) return;
    gNoteTick = TickCount() | 1;
    gNote.qType = nmType;
    gNote.nmResp = gNoteProc;                           /* no mark, icon, sound or text */
    (void)NMRemove(&gNote);                             /* never in the queue twice */
    (void)NMInstall(&gNote);
}

static Boolean CursorThere(void)
{
    CursorDevicePtr dev = nil;
    int i;
    if (!gCursor) {                                     /* not made yet, or that failed: ask again now and then */
        if (gNoteTick && TickCount() - gNoteTick > kNoteAgain) { gBlk.cursorAgain++; AskForCursor(); }
        return false;
    }
    for (i = 0; i < 64; i++) {
        if (CursorDeviceNextDevice(&dev) != noErr || !dev) break;
        if (dev == gCursor && dev->refCon == (long)&gBlk) return true;
    }
    gCursor = nil;
    gBlk.cursor = nil;
    gButton = 0;
    ControlKey(0);
    gBlk.cursorLost++;
    AskForCursor();
    return false;
}

static void DropCursor(void)
{
    (void)NMRemove(&gNote);                             /* one still waiting must not run */
    if (!CursorThere()) return;
    PressButton(0, 0);
    gBlk.cursor = nil;
    (void)CursorDeviceDisposeDevice(gCursor);
    gCursor = nil;
}

static OSStatus ValidateHW(USBDeviceRef device, USBDeviceDescriptorPtr desc)
{
#pragma unused(device, desc)
    return noErr;
}

static OSStatus InitDevice(USBDeviceRef device, USBDeviceDescriptorPtr desc, UInt32 power)
{
#pragma unused(device, desc, power)
    return noErr;
}

static OSStatus InitInterface(UInt32 num, USBInterfaceDescriptorPtr iface,
                              USBDeviceDescriptorPtr dev, USBInterfaceRef ref)
{
#pragma unused(dev)
    OSStatus err;
    /* The mouse interface only; the system's own driver may have anything else. */
    if (iface == nil || iface->interfaceClass != 3 || iface->interfaceProtocol != 2) return paramErr;
    if (gIface == ref && !gRemoving) return noErr;
    /* First load, or the system took the device away (sleep) and is handing it back. */
    gStalls = gReinits = gDepth = 0;
    gMotion.started = gMotion.touching = gMotion.have = gMotion.click = gMotion.twoRecently = gMotion.scrolling = 0;
    gMotion.hold = gMotion.dragging = gMotion.again = gMotion.button = 0;
    gBlk.inits++;

    gBlk.magic = kTpMagic;
    gBlk.ifaceNum = num;
    if (NewGestaltValue(kTpSelector, (long)&gBlk) != noErr)
        (void)ReplaceGestaltValue(kTpSelector, (long)&gBlk);
    gScroll.magic = kTpScrollMagic;
    if (NewGestaltValue(kTpScrollSelector, (long)&gScroll) != noErr)
        (void)ReplaceGestaltValue(kTpScrollSelector, (long)&gScroll);

    err = LoadUSB();
    if (err != noErr) { Fail(err); return err; }

    LoadPrefs();
    if (!gNoteProc) gNoteProc = NewNMUPP(NoteDone);
    if (!CursorThere()) MakeCursor();
    LoadScrolling();
    if (gHook) gHook->speed = kTpScrollRate[gPrefs.scrollSpeed - 1];
    gIface = ref;
    gRemoving = 0;
    gAsleep = gRetries = gWait = gWakeLook = 0;
    gFirst = 1;
    gStage = kTpStConfigure;
    Step();
    StartTimer();
    return noErr;
}

static OSStatus Finalize(USBDeviceRef device, USBDeviceDescriptorPtr desc)
{
#pragma unused(device, desc)
    gRemoving = 1;
    StopTimer();
    gIface = 0;
    DropCursor();
    return noErr;
}

static OSStatus Notify(USBDriverNotification what, void *pointer, UInt32 refcon)
{
#pragma unused(pointer, refcon)
    if (what == kNotifyDriverBeingRemoved) gRemoving = 1;
    if (what == kNotifySystemSleepDemand) { gBlk.sleeps++; gAsleep = 1; Event('S', (SInt32)gStage); }
    if (what == kNotifySystemSleepWakeUp) {             /* Tick starts the reads again if they stopped */
        gBlk.wakes++;
        Event('W', (SInt32)gStage);
        gRetries = gWait = 0;
        gFirst = 1;
        gWakeReads = gBlk.reads;
        gWakeLook = kWakeLook;
        gAsleep = 0;
    }
    return noErr;
}

USBDriverDescription TheUSBDriverDescription = {
    kTheUSBDriverDescriptionSignature,
    kCurrentUSBShimDescVers,
    { kVendorApple, kProductTrackpad, 0, 0 },
    { 0, 0, 3, 1, 2 },                                  /* HID, boot, mouse */
    { "\pTrackpad Driver", 3, 0, { 1, 1, developStage, 1 } },
    kUSBDoNotMatchGenericDevice | kUSBProtocolMustMatch | kUSBInterfaceMatchOnly
};

USBClassDriverPluginDispatchTable TheClassDriverPluginDispatchTable = {
    kClassDriverPluginVersion,
    ValidateHW,
    InitDevice,
    InitInterface,
    Finalize,
    Notify
};

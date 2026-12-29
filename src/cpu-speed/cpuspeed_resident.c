/*
 * cpuspeed_resident.c -- the CPU Speed control panel, part 2 of 3: the resident PowerPC driver. Written 2026-12-19
 * for run 47.
 * SPDX-License-Identifier: GPL-2.0-or-later (the KeyWest code it includes is ported from Linux: keywest_i2c.h)
 *
 * WHAT IT DOES. A PowerBook's or iBook's 7447A runs at full clock or half (1.5 GHz or 750 MHz on the PowerBook5,4) by
 * HID1's DFS bit, with the core voltage chosen by mac-io's cpu-vcore-select GPIO. This driver:
 *   - runs the mode the panel saved (Full, Half or Automatic) from start-up on, before the desktop;
 *   - samples the processor's load every 100 ms: the share of the time the NanoKernel's idle task did NOT get
 *     (MP call 60, cpuspeed_nk.h; QEMU, 2026-12-19: 85% idle at an idle Finder, 0.3% while an app spins);
 *   - in Automatic, switches by Mac OS X's own rule (cpuspeed_logic.h), and every switch in OS X's and Linux's
 *     order: voltage up, 1 ms, DFS clear; or DFS set, 100 us, voltage down. DFS goes through the ROM's MP call 113
 *     (r3s4fdgk), since HID1 is a supervisor register;
 *   - goes to full speed in the sleep queue's sleep demand, so every sleep is at full clock on full voltage (run
 *     20: the only state OS 9's wake gets through), and runs the mode again after the wake;
 *   - keeps the last minute of load, a point a second, with the clock that ran, for the panel's graph;
 *   - (0.1d2; on every laptop it can switch since 1.2) brakes for heat as Mac OS X does on the same model
 *     (cpuspeed_heat.h): every 5 s it reads the temperature chip's three sensors, and from the moment one reaches its
 *     limit (76, 75 or 82 C on the PowerBook5,4) the processor runs at half speed in Full and Automatic, until every
 *     one is back at its second limit or below (74, 73 and 80 C). Since 0.1d4 the reads run at secondary interrupt
 *     level, so a game cannot hold them off (run 48: 124 s in UT under 0.1d2);
 *   - logs every switch, sleep message, fault and heat-brake change to "CPU Speed Log" in the System Folder.
 * On a Mac where the speed cannot be switched (not a 7447A, a ROM without call 113, no cpu-vcore-select: QEMU is
 * all three) it still samples the load, runs Automatic's rule and keeps the graph, and switches nothing.
 *
 * SHAPE: Keyboard Light's vehicle (kbdlight_resident.c): the 68K INIT (cpuspeed_init.c) writes the log's banner and
 * Mixed-Mode-calls InstallMe, which NewPtrSys-copies this PEF and InstallDriverFromMemory's it; DoDriverIO
 * (kInitialize) then runs CsInstall in the resident copy. The panel (cpuspeed_app.c, an application) finds the shared block
 * through Gestalt 'AbCs' and calls CsPanelCall through a routine descriptor (cpuspeed_shared.h).
 *
 * EXECUTION LEVELS (irq-audit.py checks the call graph; re-run it after any change that moves work):
 *   CsTickTask   Time Manager, every 100 ms: interrupt level. The sample, Automatic, the graph, the switch,
 *                PostNM. Memory, MP calls 60 and 113, the GPIO byte. With virtual memory on, OS 9 defers a Time
 *                Manager task that comes while it brings a page in, and runs it afterwards at task level ("Inside
 *                Macintosh: Memory", 3-12; the iBook in run 12: 670 of 6545 ticks). Nothing here minds: from
 *                task level QueueSecondaryInterruptHandler runs the pass at once, inside the tick, at secondary
 *                interrupt level (it calls CallSecondaryInterruptHandler2: read in the ROM's DriverServicesLib).
 *   CsUpTask     Time Manager, one-shot, 2 ms after an up switch raised the voltage: interrupt level. The switch.
 *   CsSleepProc  the sleep queue: called by the Power Manager at whatever level it sleeps from; treated as
 *                interrupt level. The switch (synchronous full speed), ring records, flags.
 *   PostNM       any level: CompareAndSwap, then NMInstall.
 *   HeatSih      (0.1d4) the heat brake's pass, a secondary interrupt handler the tick queues every 5 s
 *                (QueueSecondaryInterruptHandler; cpuspeed_heat.h's HeatDue says when): SECONDARY INTERRUPT LEVEL.
 *                The KeyWest transfers to the temperature chip, the sensors' states, the brake, and its records
 *                (gRh); no log line and no TickCount. The controller is shared: Keyboard Light writes the LMU on it
 *                (channel 0), and the CPU temperature module reads this same chip. OS 9 runs one secondary interrupt
 *                handler at a time, and from Keyboard Light 0.2d2 and the module's test build 1.9t1 on (with VM off),
 *                each makes its transfers inside one too (CallSecondaryInterruptHandler2 from task level), so no
 *                transfer can cut into another. With VM on the module reads at task level, and a pass can come in the
 *                middle of its transfer: since 1.2 the pass looks at the controller's BUSY bit first and then leaves
 *                it alone (HeatYield). BUSY is set from the module's start to its stop. Two short gaps stay: while it
 *                sets its registers before the start, and between the stop and its next look. A pass that lands there
 *                can cost the module one reading (a wrong one, or none); the brake's own readings are right either way.
 *                (0.1d2 and 0.1d3 read from accRun to stay at task level with them; run 48 showed a game gives accRun
 *                nothing: 124 s in UT.) The waits are timed by the timebase (KwTicks), not TickCount.
 *   HeatTestSih  (0.1d4) the brake test's bands, by CallSecondaryInterruptHandler2 from the panel's call: SECONDARY
 *                INTERRUPT LEVEL, so the pass never sees them half changed.
 *   HeatLog      DoDriverIO's accRun: OS 9's SystemTask gives an open driver with dNeedTime a Control call every
 *                dCtlDelay ticks, from inside an application's WaitNextEvent: TASK LEVEL (the 1994 ROM's
 *                DeskMgr.a SysTLoop, and the Process Manager's GiveLocalDriversTime: ControlImmed, csCode accRun).
 *                Since 0.1d4 the log's time only: the rings drained, a temperature line a minute. No transfer.
 *   everything else, and every log line: TASK LEVEL (CsInstall at INIT time, CsNmResp, CsPanelCall, HeatLog).
 *                HeatFind's transfers at INIT time are made at task level: the tick is not installed yet, and the
 *                other two programs start theirs from task level, so nothing can run one meanwhile.
 * The rings (cpuspeed_logic.h) have one producer each: the two Time Manager tasks share gRt (at interrupt level they
 * never interrupt each other; inside one that virtual memory put off to task level the other leaves the switch alone,
 * SwEnter, and at worst one record is lost or two are mixed into one), the sleep proc has gRs (it may be interrupted by
 * the tasks, never the other way round), and the heat pass has gRh (the secondary interrupt handlers run one at a time;
 * at INIT time HeatFind fills it before any).
 *
 * IDLE SLEEP. Every NMInstall counts as activity to OS 9's idle-sleep clock (measured: a program that posts one more
 * often than every 10 s keeps the Mac from sleeping by itself). So this driver posts only
 * when it has task-level work: once at start-up, after each wake, when a ring is half full, and after a fault.
 * Logging otherwise waits for the panel (CsPanelCall drains and flushes) or the next such post. The log's other
 * task-level time is accRun, which posts nothing: SystemTask's driver loop is a Control call with no _IdleUpdate
 * ($A285) in it [read in the 1994 ROM source; not measured on 9.2.2]. HeatLog writes the log only at its first call
 * and when it drained a heat record that matters (the brake on or off, a failed read, the first pass; its other
 * lines wait in the buffer), so the disk is not kept spinning. The heat pass itself (secondary interrupt level)
 * posts nothing either: during a game its records wait in gRh, and the game's end brings accRun back.
 *
 * CS_QTEST (QEMU only, never staged; Keyboard Light's KL_QTEST is the model): QEMU's Mac has no temperature chip, so a
 * stand-in plays one, for the model CS_QTEST_MODEL names (54 = PowerBook5,4). Its sensors give made-up readings that
 * follow the load, each "transfer" a 0.5 ms spin on the timebase. Everything above the transfer (the sensors' pairing,
 * the chip's ID and format, the pass's schedule and handler, the records, the log) is the Macs' own code. A different
 * build, for that one test.
 */
#include <MacTypes.h>
#include <MacMemory.h>
#include <Resources.h>
#include <OSUtils.h>
#include <Devices.h>
#include <DriverServices.h>
#include <NameRegistry.h>
#include <CodeFragments.h>
#include <Timer.h>
#include <MixedMode.h>
#include <Files.h>
#include <Folders.h>
#include <Errors.h>
#include <Notification.h>
#include <DateTimeUtils.h>
#include <Script.h>
#include <Gestalt.h>
#include <Power.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <stddef.h>

#include "cpuspeed_ver.h"

_Static_assert(offsetof(TMTask, tmAddr) == 6 && offsetof(TMTask, tmCount) == 10, "TMTask is not the 68K layout");
_Static_assert(offsetof(NMRec, nmResp) == 28 && offsetof(NMRec, nmRefCon) == 32 && sizeof(NMRec) == 36,
               "NMRec is not the 68K layout");
_Static_assert(offsetof(SleepQRec, sleepQProc) == 6 && offsetof(SleepQRec, sleepQFlags) == 10,
               "SleepQRec is not the 68K layout");

#define kLMVia        0x01D4UL                       /* low memory's VIA: mac-io + 0x16000 on KeyLargo and Intrepid */
#define kMacIOVia     0x16000UL
#define kVcoreDefault 0x6BUL                         /* cpu-vcore-select's reg on the AlBook (run 11's ioreg) */

/* ------------------------------------------------------------------------------- the hardware, for the logic -- */
static volatile UInt8 *gGpioAddr;                    /* mac-io + cpu-vcore-select's reg; NULL when not found */

static inline void Eieio(void) { __asm__ volatile ("eieio" : : : "memory"); }
static inline UInt32 LmRead32(UInt32 a)              /* a low-memory word (a plain load; gcc sees no object there) */
{
    UInt32 v;
    __asm__ volatile ("lwz %0,0(%1)" : "=r" (v) : "b" (a) : "memory");
    return v;
}
#define CS_SYNC()      Eieio()
#define CS_PREEMPT(n)  do { } while (0)

#include "cpuspeed_nk.h"

static void HwTb(UInt32 *hi, UInt32 *lo) { NKReadTB(hi, lo); }
static UInt8 HwGpioRd(void)
{
    UInt8 v = 0;
    if (gGpioAddr == NULL) return 0;
    __asm__ __volatile__ ("lbz %0,0(%1)\n\teieio" : "=r" (v) : "b" (gGpioAddr) : "memory");
    return v;
}
static void HwGpioWr(UInt8 v)
{
    if (gGpioAddr == NULL) return;
    __asm__ __volatile__ ("stb %0,0(%1)\n\teieio" : : "r" (v), "b" (gGpioAddr) : "memory");
    (void)HwGpioRd();                                /* the read pushes the write out */
}
static long HwDfs(UInt32 op, UInt32 *hid1) { return NKDfs(op, hid1); }

#include "cpuspeed_logic.h"
#include "cpuspeed_heat.h"

_Static_assert(offsetof(DCtlEntry, dCtlFlags) == 4 && offsetof(DCtlEntry, dCtlCurTicks) == 26
               && offsetof(DCtlEntry, dCtlDelay) == 34, "DCtlEntry is not the 68K layout (SysEqu.a: $1A, $22)");

/* ---------------------------------------------------------------------------------------------- the log ---- */
/* TASK LEVEL ONLY. Lines collect in a buffer; LogFlush appends them to "CPU Speed Log" in the System Folder and
 * closes it. The 68K INIT writes each startup's "===" banner (and starts the file over past 2 MB); read from the
 * LAST banner. The file never passes 10 MB (the project's cap): past that nothing more is written. */
#define kLogMax   10000000L
static char    gLog[16 * 1024];
static long    gLogLen;
static Boolean gLogCapped;
static short   gLogVRef;
static long    gLogDir;
static Boolean gLogReady;

static Boolean LogFolder(void)
{
    if (gLogReady) return true;
    if (FindFolder(kOnSystemDisk, kSystemFolderType, kDontCreateFolder, &gLogVRef, &gLogDir) != noErr) return false;
    gLogReady = true;
    return true;
}

static void LogFlush(void)
{
    FSSpec sp; short ref; long n, eof = 0; OSErr e;
    if (gLogLen == 0 || gLogCapped) { gLogLen = 0; return; }
    if (!LogFolder()) return;
    e = FSMakeFSSpec(gLogVRef, gLogDir, "\p" CS_LOG_NAME, &sp);
    if (e == fnfErr) e = FSpCreate(&sp, 'ttxt', 'TEXT', smSystemScript);
    if (e != noErr && e != dupFNErr) return;
    if (FSpOpenDF(&sp, fsRdWrPerm, &ref) != noErr) return;
    if (GetEOF(ref, &eof) != noErr) eof = 0;
    if (eof + gLogLen > kLogMax) {
        static const char kCap[] = "\r!! the log reached its 10 MB cap: nothing more is written until the next start\r";
        n = (long)sizeof kCap - 1;
        if (SetFPos(ref, fsFromStart, eof) == noErr) (void)FSWrite(ref, &n, kCap);   /* the last line it gets */
        gLogCapped = true;
    } else {
        n = gLogLen;
        if (SetFPos(ref, fsFromStart, eof) == noErr) (void)FSWrite(ref, &n, gLog);   /* a log: nothing to retry */
    }
    gLogLen = 0;
    (void)FSClose(ref);
    (void)FlushVol(NULL, gLogVRef);
}

static void Lg(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void Lg(const char *fmt, ...)
{
    char b[400]; va_list ap; int n;
    va_start(ap, fmt); n = vsnprintf(b, sizeof b - 2, fmt, ap); va_end(ap);
    if (n < 0) return;
    if (n > (int)sizeof b - 3) n = (int)sizeof b - 3;      /* a cut line: the CR goes over vsnprintf's NUL */
    b[n++] = '\r';
    if (gLogLen + n > (long)sizeof gLog) LogFlush();
    if (gLogLen + n > (long)sizeof gLog) return;
    memcpy(gLog + gLogLen, b, (size_t)n);
    gLogLen += n;
}

static void LgStamp(char *b, int max)
{
    unsigned long secs = 0; DateTimeRec dt;
    GetDateTime(&secs); SecondsToDate(secs, &dt);
    snprintf(b, (size_t)max, "%04u-%02u-%02u %02u:%02u:%02u", (unsigned)dt.year % 10000u, (unsigned)dt.month % 100u,
             (unsigned)dt.day % 100u, (unsigned)dt.hour % 100u, (unsigned)dt.minute % 100u, (unsigned)dt.second % 100u);
}

/* ------------------------------------------------------ KeyWest (../keywest/keywest_i2c.h, ported from Linux) ---- */
/* Keyboard Light's block, word for word: byte registers AAPL,address-step apart; every write is pushed out with a
 * read of SUBADDR (as Linux's low_i2c.c does). SECONDARY INTERRUPT LEVEL (the pass), and INIT time: see EXECUTION
 * LEVELS. The waits are timed by the timebase, in units of 2^16 of its ticks (3.56 ms on the AlBook's 18,432,000
 * Hz), since whether TickCount moves while a secondary interrupt handler polls has not been measured here, and a
 * wait that never ends there would hang the Mac. gKwWait, about 117 ms in those units (the 7 sixtieths AlBook Probe
 * and 0.1d3 waited), is set at install from the timebase's frequency; 64 until then. */
static UInt32 gKwWait = 64;
#define KW_WAIT_TICKS gKwWait
struct KW { UInt32 base; int shift; };
typedef struct KW KW;
static UInt8 KwRd(const KW *k, int r)
{
    UInt8 v = 0xFF;
    __asm__ __volatile__ ("lbz %0,0(%1)" : "+r" (v) : "b" (k->base + ((UInt32)r << k->shift)) : "memory");
    return v;
}
static void KwWr(const KW *k, int r, UInt8 v)
{
    __asm__ __volatile__ ("stb %0,0(%1)\n\teieio" : : "r" (v), "b" (k->base + ((UInt32)r << k->shift)) : "memory");
    (void)KwRd(k, 6);                         /* KW_SUBADDR: the read only pushes the write out */
}
static UInt32 KwTicks(void)                         /* the timebase / 2^16: any level */
{
    UInt32 hi, lo;
    NKReadTB(&hi, &lo);
    return (hi << 16) | (lo >> 16);
}
#define LogF Lg
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../keywest/keywest_i2c.h"
#pragma GCC diagnostic pop

/* ------------------------------------------------------------------------------------------ the state ---- */
static CsShared         *gSh;                 /* the panel's view (system heap, held); NULL until installed     */
static CsSwitch          gSw;
static CsPolicy          gPol;
static CsRing            gRt;                 /* the Time Manager tasks' events                                 */
static CsRing            gRs;                 /* the sleep proc's events                                        */
static UInt32            gCaps;
static UInt32            gTbHz = 18432000UL, gTbMs = 18432UL;
static UInt32            gStartHi, gStartLo;  /* the timebase at the load: the log's t+ times                   */
static UInt32            gLoadTicks;
static UInt32            gIdleTask, gBlueTask;

/* the Time Manager's (interrupt level) */
static volatile UInt32   gTick;               /* 100 ms ticks since the load                                    */
static UInt32            gPrevTb, gPrevIdle;
static Boolean           gBase;
static UInt32            gSecTb, gSecSum, gSecN, gSecBits;
static volatile UInt32   gUpArmed;
static volatile UInt32   gSampleErrs, gSampleOdd, gSampleErrLast;
static UInt32            gFaultsPosted;       /* gSw.faults when the tick last asked for task level            */

/* shared between levels: single aligned words */
static volatile UInt32   gMode = kCsModeFull; /* written at task level (panel, install), read by the ticks      */
static volatile UInt32   gResetWanted;        /* 1: the next tick restarts Automatic's history and the sampler  */
static volatile UInt32   gSleeping;           /* from a sleep demand to its wake                                */
static volatile UInt32   gSleepTick;
static volatile UInt32   gStuckLogged;        /* the stuck-demand record was made for this demand               */
static volatile UInt32   gOtherMsgs, gOtherLast;  /* sleep-queue messages not recorded (not a sleep's): counted */
static volatile UInt32   gWakeSeen;           /* 1: a wake came; the task-level pass measures the clock         */
static volatile UInt32   gPosted, gNmPosts, gNmErr, gPasses;

static TMTask            gTickTM, gUpTM;
static TimerUPP          gTickUPP, gUpUPP;
static NMRecPtr          gNM;
static NMUPP             gNmUPP;
static SleepQRec        *gSq;
static SleepQUPP         gSqUPP;
static UniversalProcPtr  gPanelUPP;

/* the heat brake (0.1d2). Since 0.1d4 the sensors' state is written by the pass (HeatSih) and the brake test
 * (HeatTestSih), both at secondary interrupt level, where the OS runs one handler at a time, and by HeatFind at INIT
 * time before either can run; task level reads it, for the log and the panel. */
#define kHeatMax        kHeatRegs             /* the chip's three temperatures                                  */
#define kRunTicks       300                   /* accRun every 5 s (dCtlDelay): the log's task-level time        */
#define kHeatTraceTicks 3600UL                /* a temperature line in the log at most once a minute ...        */
#define kHeatQuietTicks 36000UL               /* ... and at least every 10 minutes                              */
/* kHeatGapLong, a gap of 15 s between passes (or accRuns), is cpuspeed_heat.h's, with accRun's gap rule */
#define kAdtId          0x3D                  /* the chip's device ID ...                                       */
#define kChipADT7460    0x27                  /* ... of an ADT7460 (read on the AlBook, 2026-12-08), and        */
#define kChipADT7467    0x68                  /* ... of an ADT7467 (its data sheet's register map)              */
#define kAdtCompany     0x3E                  /* its maker: 0x41, Analog Devices                                */
#define kAdtConfig5     0x7C                  /* the ADT7467's alone: bit 0, its number format (HeatDecode)     */
#define kHeatFailFmt    0x100                 /* in kEvHeatFail's a: it was the format register's read ...      */
#define kHeatFailId     0x200                 /* ... or the device ID's (HeatFormat makes both)                 */
typedef struct HeatSensor {
    UInt32   id;                              /* its sensor number, Mac OS X's: the row of this Mac's limits    */
    UInt8    reg;                             /* its register on the chip: 0x26, 0x25 or 0x27                   */
    char     where[28];                       /* its name in the tree's "hwsensor-location"                     */
    HeatBand band[kHeatStates];               /* the bands in force: this Mac's own, or the brake test's        */
    UInt32   state;                           /* 0-3, or kHeatOver                                              */
    SInt32   t, tMax, tTraced;                /* the last reading (kHeatNoRead: none), the highest, the last logged */
    UInt32   fails, failRun;                  /* reads that failed; in a row                                    */
} HeatSensor;
static HeatSensor        gHs[kHeatMax];
static int               gHn;                 /* sensors read: 0 = no brake on this Mac                         */
static const HeatRow    *gHeatTab;            /* this Mac's limits (cpuspeed_heat.h); NULL = none               */
static UInt32            gHeatBits;           /* kCsHeat*                                                       */
static KW                gKw;
static int               gKwChan;
static UInt8             gKwRate, gAdt7;
static UInt8             gHeatChip;           /* the chip's device ID: 0x27 an ADT7460, 0x68 an ADT7467 ...     */
static Boolean           gHeatChipSeen;       /* ... once it has told one: see HeatIdOpen                       */
static UInt8             gHeatFmt;            /* an ADT7467's register 0x7C, as last read ...                   */
static Boolean           gHeatFmtSeen, gHeatOff64;   /* ... if it was; its readings are Offset 64 (bit 0 clear) */
static UInt32            gHeatBusy, gHeatBusyRun;    /* passes given up to a busy controller: all; in a row     */
static UInt32            gHeatPlat;           /* the Mac's thermal state, as Mac OS X counts it                 */
static UInt32            gHeatPasses, gHeatPassTick, gHeatGapMax, gHeatGapsLong, gHeatFails, gHeatDeadPasses;
static UInt32            gHeatWakesSeen, gHeatOnAt, gHeatOns;
static CsRing            gRh;                 /* the heat pass's events (0.1d4): its handler is the one producer */
static KWRes             gHeatFailRes;        /* the transfer of the failure gHeatFailSeq names: its trace       */
static volatile UInt32   gHeatFailSeq;        /* (sensor << 24) | its failures, as in that failure's record      */
/* task level: accRun's own figures (HeatLog), and the trace line's clock; gRunWakesAt is gHeatWakes at the last
 * accRun, so a gap with a wake in it is told apart from one a game made */
static UInt32            gRunPasses, gRunTick, gRunGapMax, gRunGapsLong, gRunPassesAt, gRunWakesAt, gHeatTraceAt;
/* shared between levels: single aligned words */
static volatile UInt32   gHeatBrake;          /* 1: the brake holds half speed. Written by the pass and the wake;
                                                 read by Target at interrupt level                              */
static volatile UInt32   gHeatWakes;          /* wakes so far, from the sleep proc: every sensor starts again at 0 */
static HeatSched         gHsc;                /* the pass's schedule (cpuspeed_heat.h): the tick's alone         */
static volatile UInt32   gHeatQueued;         /* 1: a pass is queued and has not run (the tick sets, it clears) */
static volatile UInt32   gHeatQErrs, gHeatQErrLast;   /* QueueSecondaryInterruptHandler refusals, the last error */
/* gTickAt: the 100 ms tick's runs by CurrentExecutionLevel (0-7); gQAt: the heat pass's queue calls the same way.
 * QEMU's runs of 0.1d4's first builds kept only the first tick's level: hardware interrupt level in most boots,
 * secondary interrupt level in one; the next build's bit for each level showed both, in every boot. The tick queues
 * the pass from whichever it runs at, so the log counts both. gSihLevel: CurrentExecutionLevel + 1 at the first
 * pass. */
static volatile UInt32   gTickAt[8], gQAt[8], gSihLevel;

static const char *kModeName[kCsModeCount] = { "Full", "Half", "Automatic" };
static const char *ModeName(UInt32 m) { return m < kCsModeCount ? kModeName[m] : "?"; }

/* ------------------------------------------------------------------------------- task level, posted ---- */
static void PostNM(void)                                   /* ANY LEVEL */
{
    if (gNM == NULL) return;
    if (!CompareAndSwap(0, 1, (UInt32 *)&gPosted)) return; /* one request in flight */
    if (NMInstall(gNM) == noErr) gNmPosts++;
    else { gNmErr++; gPosted = 0; }
}

/* ------------------------------------------------------------------------------- the 100 ms tick ---- */
static UInt32 Target(UInt32 avg, UInt16 *src)               /* ANY LEVEL: the clock wanted now */
{
    if (gSleeping) { *src = kSrcSleep; return kCsClkFull; }  /* as Mac OS X (actionFullPower): whatever the heat */
    *src = kSrcMode;
    if (gMode == kCsModeHalf) return kCsClkHalf;
    if (gHeatBrake) { *src = kSrcHeat; return kCsClkHalf; }  /* the heat brake: Full and Automatic halved */
    if (gMode == kCsModeAuto) {
        if (!(gCaps & kCsCapLoad)) return kCsClkFull;     /* no load figures: Automatic runs at full speed */
        *src = kSrcAuto;
        return PolicyWantsFull(avg) ? kCsClkFull : kCsClkHalf;
    }
    return kCsClkFull;
}

static void Publish(void)                                   /* ANY LEVEL: the switch's state, for the panel */
{
    Boolean hold = gSw.held && (SInt32)(gTick - gSw.holdUntil) < 0;
    gSh->clock = gSw.clock;
    gSh->switches = gSw.switches;
    gSh->flags = (gSleeping ? kCsFlagSleeping : 0) | (hold ? kCsFlagHold : 0) | (gHeatBrake ? kCsFlagHeat : 0);
}

static OSStatus HeatSih(void *p1, void *p2);               /* the heat pass's handler, below with the pass */

static pascal void CsTickTask(TMTaskPtr t)                  /* INTERRUPT LEVEL, every 100 ms */
{
    UInt32 hi, lo, ihi = 0, ilo = 0, pid = 0, load = kCsLoadNone, avg, target;
    UInt16 src;
    long st;
    UInt32 lvl = (UInt32)CurrentExecutionLevel() & 7;
    gTickAt[lvl]++;                                         /* the log says every level the tick ran at */
    gTick++;
    NKReadTB(&hi, &lo);
    if (gResetWanted) {                                     /* a wake, or Automatic chosen again */
        gResetWanted = 0;
        PolicyReset(&gPol);
        gBase = false;
        gSh->avgLoad = 0;
        gSecTb = lo;
        gSecSum = gSecN = gSecBits = 0;
    }

    /* 1. the load: the share of the time since the last tick that the idle task did not get */
    if (gCaps & kCsCapLoad) {
        st = NKTaskCpu(gIdleTask, &ihi, &ilo, &pid);
        if (st == 0) {
            if (gBase) {
                UInt32 dtb = lo - gPrevTb, did = ilo - gPrevIdle;
                if (dtb >= 20 * gTbMs && dtb <= 5000 * gTbMs && did <= dtb + dtb / 50) {
                    UInt32 idlePm = (did >= dtb) ? 1000 : did / (dtb / 1000);
                    load = idlePm >= 1000 ? 0 : 1000 - idlePm;
                } else gSampleOdd++;                        /* a late tick or a sleep between: start again */
            }
            gPrevTb = lo; gPrevIdle = ilo; gBase = true;
        } else {
            gBase = false; gSampleErrs++; gSampleErrLast = (UInt32)st;
        }
    }
    gSh->nowLoad = load;

    /* 2. Automatic's rule: a step per valid sample */
    if (load != kCsLoadNone) { avg = PolicyStep(&gPol, load); gSh->avgLoad = avg; }
    else avg = gSh->avgLoad;

    /* 3. the graph: a point a second of timebase */
    if (load != kCsLoadNone) { gSecSum += load; gSecN++; }
    if (gSw.clock == kCsClkFull) gSecBits |= kCsPtFull;     /* an unknown clock (no switching here) marks nothing */
    else if (gSw.clock == kCsClkHalf) gSecBits |= kCsPtHalf;
    if (lo - gSecTb >= gTbHz) {
        UInt32 h = gSh->head, i = h % kCsGraphN;
        gSh->load[i] = (UInt16)(gSecN ? gSecSum / gSecN : kCsLoadNone);
        gSh->speed[i] = (UInt8)gSecBits;
        Eieio();
        gSh->head = h + 1;
        gSecSum = gSecN = gSecBits = 0;
        gSecTb = (lo - gSecTb >= 2 * gTbHz) ? lo : gSecTb + gTbHz;   /* behind by 2 s or more: start over */
    }

    /* 4. the switch */
    if (gCaps & kCsCapSwitch) {
        target = Target(avg, &src);
        if (SwStep(&gSw, &gRt, target, src, avg, gTick) == 1 && !gUpArmed) {
            gUpArmed = 1;
            PrimeTime((QElemPtr)&gUpTM, 2);
        }
        if (!gSleeping && gSw.state == kSwIdle && (gTick % 10) == 0) SwVerify(&gSw, &gRt, gTick);
        Publish();
    }

    /* 5. a sleep demand with no wake message after 30 s of ticks (the ticks stop while asleep). The speed STAYS
     * full: a sleep may still follow (a slow sleep path), and full speed is the safe state for one (run 20), so
     * only a wake message ends the hold. One record, so the log says so. */
    if (gSleeping && !gStuckLogged && gTick - gSleepTick > 300) {
        gStuckLogged = 1;
        RingPut(&gRt, kEvStuck, 0, gTick - gSleepTick, 0);
    }

    /* 6. (0.1d4) the heat brake's pass: every 5 s, queued to run at secondary interrupt level, where it runs whatever
     * the application does (run 48: Unreal Tournament gave accRun nothing for 124 s). HeatDue (cpuspeed_heat.h) says
     * when; a refused queue is counted, cleared, and tried again 5 s later. */
    if (gHn) {
        UInt32 stale = gHsc.stale;
#ifdef CS_QTEST
        /* QEMU with virtual memory on: the first tick at task level brings a pass, so every such run shows one queued
         * from there (few ticks run there, and chance alone gave them none) */
        if (lvl == kTaskLevel && gHeatPasses && !gQAt[kTaskLevel] && !gHeatQueued) gHsc.qTick = gTick - kHeatEvery;
#endif
        if (HeatDue(&gHsc, gTick, gHeatWakes, gSleeping != 0, &gHeatQueued)) {
            OSStatus qs = QueueSecondaryInterruptHandler(HeatSih, NULL, NULL, NULL);
            gQAt[lvl]++;                                    /* queued from this level: the log counts each */
            if (qs != noErr) {
                gHeatQueued = 0;                            /* not queued: the guard must not latch */
                gHeatQErrs++;
                gHeatQErrLast = (UInt32)qs;
                RingPut(&gRt, kEvHeatQErr, (UInt16)lvl, (UInt32)qs, gHeatQErrs);
            }
        }
        if (gHsc.stale != stale) RingPut(&gRt, kEvHeatStale, 0, gHsc.stale, 0);
    }

    /* 7. task level only when there is something for it: a wake, a ring half full, a new fault, a stuck demand */
    if (gWakeSeen == 1 || RingCount(&gRt) >= kCsRingN / 2 || RingCount(&gRs) >= kCsRingN / 2
        || RingCount(&gRh) >= kCsRingN / 2 || gSw.faults != gFaultsPosted || gStuckLogged == 1) {
        gFaultsPosted = gSw.faults;
        if (gStuckLogged == 1) gStuckLogged = 2;
        if (gWakeSeen == 1) gWakeSeen = 2;
        PostNM();
    }
    PrimeTime((QElemPtr)t, 100);
}

static pascal void CsUpTask(TMTaskPtr t)                    /* INTERRUPT LEVEL: an up switch's second half */
{
    UInt16 src;
    UInt32 target = Target(gSh->avgLoad, &src);
    gUpArmed = 0;
    if (SwStep(&gSw, &gRt, target, src, gSh->avgLoad, gTick) == 1) {
        gUpArmed = 1;
        PrimeTime((QElemPtr)t, 1);
    }
    Publish();
}

/* ---------------------------------------------------------------------------------- the sleep queue ---- */
static pascal long CsSleepProc(long message, SleepQRecPtr q)  /* ANY LEVEL: never denies */
{
    UInt32 hid1 = 0, g = 0;
    (void)q;
    switch (message) {                                      /* a sleep's messages are recorded; any other is counted */
    case kSleepRequest: case kSleepDemand: case kSleepWakeUp: case kSleepRevoke: case kSleepNow:
    case kSuspendRequest: case kSuspendDemand: case kSuspendRevoke: case kSuspendWakeUp:
        RingPut(&gRs, kEvSleepMsg, (UInt16)message, (UInt32)CurrentExecutionLevel() + 1, 0);
        break;
    default:                                                /* e.g. idle messages: never a reason to post */
        gOtherMsgs++; gOtherLast = (UInt32)message;
        return 0;
    }
    switch (message) {
    case kSleepDemand:
    case kSuspendDemand:
        gSleepTick = gTick;
        gStuckLogged = 0;
        gSleeping = 1;                                      /* first: from here every tick asks for full speed */
        if (gCaps & kCsCapSwitch) (void)SwFullNow(&gSw, &gRs);   /* its result is in gRs: kEvSleepFull or kEvFault */
        if (gSh) Publish();
        break;
    case kSleepWakeUp:
    case kSuspendWakeUp:
        if (gCaps & kCsCapSwitch) {
            if (HwDfs(kNKDFSRead, &hid1) != 0) hid1 = 0;
            g = HwGpioRd();
            RingPut(&gRs, kEvWake, 0, hid1, g);
            SwLeave(&gSw);                                  /* no step outlives a sleep: this look is never refused */
            SwVerify(&gSw, &gRs, gTick);                    /* the clock as it came back; a low select fixed */
        }
        gResetWanted = 1;                                   /* Automatic, the sampler and the graph start afresh */
        gHeatBrake = 0;                                     /* restoreThermalState: the Mac's thermal state and */
        gHeatWakes++;                                       /* every sensor's back to 0; the next pass reads */
        gSleeping = 0;                                      /* last: the ticks run the mode again */
        gWakeSeen = 1;
        if (gSh) Publish();
        break;
    case kSleepRevoke:
    case kSuspendRevoke:
        gSleeping = 0;
        if (gSh) Publish();
        break;
    default:
        break;
    }
    return 0;
}

/* --------------------------------------------------------------------------- task level: the log's text ---- */
static void GpioText(UInt32 g, char *b, int max)
{
    snprintf(b, (size_t)max, "0x%02lX = %s, level %lu written, pin %s", (unsigned long)(g & 0xFF),
             (g & kGpioOE) ? "output enabled" : "OUTPUT OFF", (unsigned long)(g & kGpioLevel),
             (g & kGpioPin) ? "high (high voltage)" : "low (low voltage)");
}
static const char *Hid1Text(UInt32 h) { return (h & kHID1_DFS) ? "DFS set: half clock" : "DFS clear: full clock"; }
static const char *SrcText(UInt16 s)
{
    switch (s) {
    case kSrcMode: return "the mode"; case kSrcAuto: return "Automatic"; case kSrcSleep: return "a sleep";
    case kSrcStart: return "start-up"; case kSrcHeat: return "the heat brake"; default: return "?";
    }
}
static const char *SleepMsgText(UInt32 m)
{
    static const char *n[] = { "?", "sleep request", "sleep demand", "sleep wakeup", "sleep revoke", "sleep deny",
        "sleep now", "doze demand", "doze wakeup", "doze request", "enter standby", "enter run", "suspend request",
        "suspend demand", "suspend revoke", "suspend wakeup", "get power level", "set power level",
        "device-initiated wake", "wake to doze", "doze to full wakeup", "get power info", "get wake-on-net info",
        "suspend wake to doze", "enter idle", "still idle", "exit idle" };
    return m < (sizeof n / sizeof n[0]) ? n[m] : "(unknown)";
}
static const char *FaultText(UInt16 f)
{
    switch (f) {
    case kFltGpioUp:   return "the voltage select's write did not read back (output enabled, level 1): stays at half speed";
    case kFltPinUp:    return "the voltage select's pin never read high: DFS not cleared, stays at half speed";
    case kFltDfsUp:    return "call 113 did not clear DFS: stays at half speed (on the high select)";
    case kFltDfsDown:  return "call 113 did not set DFS: stays at full speed, the select stays high";
    case kFltPinDown:  return "the select's pin still reads high after it was lowered (half clock either way)";
    case kFltSleepPin: return "SLEEP: the select's pin never read high, so DFS was left set: this sleep is at HALF speed";
    case kFltSleepDfs: return "SLEEP: call 113 did not clear DFS: this sleep is at HALF speed";
    default:           return "?";
    }
}

/* t+ seconds since the load, from a timebase stamp */
static void TText(UInt32 hi, UInt32 lo, char *b, int max)
{
    unsigned long long d = (((unsigned long long)hi << 32) | lo) - (((unsigned long long)gStartHi << 32) | gStartLo);
    unsigned long long ms = d * 1000ULL / gTbHz;
    snprintf(b, (size_t)max, "t+%lu.%03lu s", (unsigned long)(ms / 1000), (unsigned long)(ms % 1000));
}

/* The wall clock at an event: now, less the timebase's time since its stamp. A heat record made during a game is
 * written only after it, so its own time is what the log shows. TASK LEVEL. */
static void EvStamp(const CsEvent *e, char *b, int max)
{
    unsigned long secs = 0;
    UInt32 hi, lo;
    unsigned long long now, ev, ago = 0;
    DateTimeRec dt;
    GetDateTime(&secs);
    NKReadTB(&hi, &lo);
    now = ((unsigned long long)hi << 32) | lo;
    ev = ((unsigned long long)e->tbHi << 32) | e->tbLo;
    if (now > ev) ago = (now - ev + gTbHz / 2) / gTbHz;
    SecondsToDate(secs - (unsigned long)ago, &dt);
    snprintf(b, (size_t)max, "%04u-%02u-%02u %02u:%02u:%02u", (unsigned)dt.year % 10000u, (unsigned)dt.month % 100u,
             (unsigned)dt.day % 100u, (unsigned)dt.hour % 100u, (unsigned)dt.minute % 100u, (unsigned)dt.second % 100u);
}

/* An execution level as the tick and the pass keep it: CurrentExecutionLevel + 1, 0 for not seen yet. */
static const char *LevelText(UInt32 l)
{
    switch (l) {
    case 0:                            return "not seen yet";
    case kTaskLevel + 1:               return "task level";
    case kSoftwareInterruptLevel + 1:  return "software interrupt level";
    case kAcceptFunctionLevel + 1:     return "accept function level";
    case kKernelLevel + 1:             return "kernel level";
    case kSIHAcceptFunctionLevel + 1:  return "SIH accept function level";
    case kSecondaryInterruptLevel + 1: return "secondary interrupt level";
    case kHardwareInterruptLevel + 1:  return "hardware interrupt level";
    case kMPTaskLevel + 1:             return "MP task level";
    default:                           return "an unknown level";
    }
}

static const char *LevelsText(const volatile UInt32 *at, char *b, size_t n)   /* TASK LEVEL: gTickAt or gQAt */
{
    UInt32 l;
    size_t k;
    b[0] = 0;
    for (l = 0; l < 8; l++) {
        if (!at[l]) continue;
        k = strlen(b);
        if (at[l] == 1) snprintf(b + k, n - k, "%s%s once", k ? " and " : "", LevelText(l + 1));
        else snprintf(b + k, n - k, "%s%s %lu times", k ? " and " : "", LevelText(l + 1), (unsigned long)at[l]);
    }
    if (!b[0]) snprintf(b, n, "%s", LevelText(0));
    return b;
}

static const char *QueuedText(char *b, size_t n)            /* TASK LEVEL: the levels the tick queued the pass from */
{
    char lv[112];
    UInt32 l, any = 0;
    for (l = 0; l < 8; l++) any |= gQAt[l];
    if (!any) snprintf(b, n, "not queued yet");
    else snprintf(b, n, "queued at %s", LevelsText(gQAt, lv, sizeof lv));
    return b;
}

/* What an ADT7467's bytes are, by bit 0 of its register 0x7C (cpuspeed_heat.h, HeatDecode). */
static const char *FormatText(Boolean off64) { return off64 ? "Offset 64 (the byte less 64)" : "two's complement"; }

static const char *ChipName(UInt8 id)                       /* TASK LEVEL: a device ID, for the log */
{
    return id == kChipADT7460 ? "an ADT7460" : id == kChipADT7467 ? "an ADT7467"
         : "neither an ADT7460's nor an ADT7467's: its readings are taken as two's complement";
}

static const char *ChipText(char *b, size_t n)              /* TASK LEVEL: the chip, and an ADT7467's number format */
{
    if (!gHeatChipSeen) snprintf(b, n, "it has not told its device ID yet, so no sensor is read");
    else if (gHeatChip == kChipADT7467 && gHeatFmtSeen)
        snprintf(b, n, "an ADT7467, its register 0x7C 0x%02X: %s", (unsigned)gHeatFmt, FormatText(gHeatOff64));
    else if (gHeatChip == kChipADT7467) snprintf(b, n, "an ADT7467, its number format not read yet");
    else if (gHeatChip == kChipADT7460) snprintf(b, n, "an ADT7460");
    else snprintf(b, n, "device ID 0x%02X, neither an ADT7460 nor an ADT7467: every pass asks again", (unsigned)gHeatChip);
    return b;
}

/* "51 / 53 / 57 C" from a record's packed readings ("-" for no reading). */
static void PackedTemps(UInt32 w, char *b, int max)
{
    int i, o = 0, n = (int)(w & 0xFF), wr;
    b[0] = 0;
    for (i = 0; i < n && i < 3 && o < max; i++) {
        SInt32 t = HeatUnpack(w, i);
        wr = (t == kHeatNoRead) ? snprintf(b + o, (size_t)(max - o), "%s-", i ? " / " : "")
                                : snprintf(b + o, (size_t)(max - o), "%s%ld", i ? " / " : "", (long)t);
        if (wr < 0) break;
        o += wr;
    }
    if (o < max) snprintf(b + o, (size_t)(max - o), " C");
}

/* One record into the log. Returns true for a heat record worth writing to the disk at once (HeatLog's flush). */
static Boolean EvLine(const CsEvent *e)
{
    char t[24], g[96];
    TText(e->tbHi, e->tbLo, t, sizeof t);
    switch (e->kind) {
    case kEvUpStart:
        GpioText(e->b, g, sizeof g);
        if (e->a == kSrcAuto)
            Lg("%s  up (%s, its average %lu.%lu%%): the voltage select raised, GPIO %s", t, SrcText(e->a),
               (unsigned long)(e->c / 10), (unsigned long)(e->c % 10), g);
        else
            Lg("%s  up (%s): the voltage select raised, GPIO %s", t, SrcText(e->a), g);
        break;
    case kEvUpDone:
        Lg("%s  up: DFS cleared after %lu us on the high select: HID1 0x%08lX, %s", t,
           (unsigned long)((unsigned long long)e->c * 1000000ULL / gTbHz), (unsigned long)e->b, Hid1Text(e->b));
        break;
    case kEvDown:
        GpioText(e->c, g, sizeof g);
        Lg("%s  down (%s): HID1 0x%08lX, %s; then the select lowered, GPIO %s", t, SrcText(e->a),
           (unsigned long)e->b, Hid1Text(e->b), g);
        break;
    case kEvFault:
        Lg("%s  !! FAULT %u: %s (read 0x%08lX, 0x%08lX)%s", t, (unsigned)e->a, FaultText(e->a), (unsigned long)e->b,
           (unsigned long)e->c, e->a <= kFltDfsDown ? "; no new switch for 10 s" : "");   /* SwFault's four hold it off */
        break;
    case kEvSleepMsg:                                       /* 1.2: with the level the Power Manager called it at */
        Lg("%s  the sleep queue: message %u (%s), at %s", t, (unsigned)e->a, SleepMsgText(e->a), LevelText(e->b));
        break;
    case kEvSleepFull:
        GpioText(e->c, g, sizeof g);
        Lg("%s  full speed now (%s): HID1 0x%08lX, %s; GPIO %s", t,
           e->a ? "switched up from half" : "already full on a high select", (unsigned long)e->b, Hid1Text(e->b), g);
        break;
    case kEvWake:
        GpioText(e->c, g, sizeof g);
        Lg("%s  the wake: HID1 0x%08lX, %s; GPIO %s", t, (unsigned long)e->b, Hid1Text(e->b), g);
        break;
    case kEvMismatch:
        GpioText(e->c, g, sizeof g);
        Lg("%s  !! the hardware disagrees: the driver had %s, HID1 0x%08lX says %s (GPIO %s); HID1 believed", t,
           e->a == kCsClkFull ? "full" : "half", (unsigned long)e->b, Hid1Text(e->b), g);
        break;
    case kEvStuck:
        Lg("%s  !! no wake message %lu ticks (100 ms) after the sleep demand: still held at full speed until one comes",
           t, (unsigned long)e->b);
        break;
    case kEvVoltFix:
        GpioText(e->c, g, sizeof g);
        Lg("%s  !! FULL CLOCK ON A LOW SELECT (HID1 0x%08lX, GPIO %s): the select raised at once", t,
           (unsigned long)e->b, g);
        break;
    /* 0.1d4: the heat pass's records (gRh), and the tick's two about queueing it (gRt) */
    case kEvHeatPass1: {
        char lv[128];
        Lg("%s  --- the heat brake's first sensor pass, at %s (queued by the tick every 5 s; the tick has run at %s so "
           "far): from here the sensors are read whatever an application does", t, LevelText(e->c),
           LevelsText(gTickAt, lv, sizeof lv));
        return true;
    }
    case kEvHeatState: {
        UInt32 i = (UInt32)(e->a >> 8), nw = (UInt32)(e->a & 0xFF), old = e->b & 0xFF;
        int lo = (int)((e->b >> 8) & 0xFF), hi = (int)((e->b >> 16) & 0xFF);
        const HeatSensor *h = (i < (UInt32)gHn) ? &gHs[i] : NULL;
        if (nw == kHeatOver)
            Lg("%s  heat: sensor %lu (%s) read %ld C: state %lu -> outside every band; the Mac's thermal state then "
               "stays as it was", t, (unsigned long)(h ? h->id : i), h ? h->where : "?", (long)(SInt32)e->c,
               (unsigned long)old);
        else
            Lg("%s  heat: sensor %lu (%s) read %ld C: state %lu -> %lu (it holds while %d < t < %d)", t,
               (unsigned long)(h ? h->id : i), h ? h->where : "?", (long)(SInt32)e->c, (unsigned long)old,
               (unsigned long)nw, lo, hi);
        return false;
    }
    case kEvHeatBrake: {
        char st[32], tl[48];
        if (e->a == 2) {
            Lg("%s  heat: the Mac's thermal state %lu -> %lu (the brake stays %s)", t, (unsigned long)e->c,
               (unsigned long)e->b, e->b ? "on" : "off");
            return false;
        }
        EvStamp(e, st, sizeof st);
        PackedTemps(e->c, tl, sizeof tl);
        if (!(gCaps & kCsCapSwitch))                        /* 1.2: say so: a ROM without the speed call, QEMU */
            Lg("--- %s (%s): the heat brake %s (the Mac's thermal state %lu): %s; a reading only: this Mac's speed is not "
               "switched", st, t, e->a ? "ON" : "OFF", (unsigned long)e->b, tl);
        else if (e->a)
            Lg("--- %s (%s): the heat brake ON (the Mac's thermal state %lu): %s; the processor runs at half speed in "
               "Full and Automatic until every sensor is back in its first band%s", st, t, (unsigned long)e->b, tl,
               gMode == kCsModeHalf ? " (Half is already half speed)" : "");
        else
            Lg("--- %s (%s): the heat brake OFF (thermal state 0): %s; %s runs again", st, t, tl, ModeName(gMode));
        return true;
    }
    case kEvHeatFail: {
        UInt32 i = e->a & 0xFFUL, seq = (i << 24) | (e->c & 0xFFFFFFUL);
        const HeatSensor *h = (i < (UInt32)gHn) ? &gHs[i] : NULL;
        SInt32 res = (SInt32)e->b;
        if (res == KWR_ACK)
            Lg("%s  heat: !! sensor %lu (%s, register 0x%02X) gave no reading (its fault byte: a remote diode open or "
               "shorted): %lu so far; its state stays", t, (unsigned long)(h ? h->id : i), h ? h->where : "?",
               (unsigned)(h ? h->reg : 0), (unsigned long)e->c);
        else {
            KWRes r;
            Lg("%s  heat: !! sensor %lu (%s, register 0x%02X): the read%s failed (%s), %lu so far; its state stays:", t,
               (unsigned long)(h ? h->id : i), h ? h->where : "?", (unsigned)(h ? h->reg : 0),
               (e->a & kHeatFailId) ? " of the chip's device ID (register 0x3D)"
               : (e->a & kHeatFailFmt) ? " of the chip's number format (register 0x7C)" : "", KwResName((int)res),
               (unsigned long)e->c);
            /* the pass writes the trace, then its number: a copy is whole if the number is the same after it (Eieio's
             * memory clobber keeps the compiler from moving the copy out from between the two looks) */
            if (gHeatFailSeq == seq) {
                Eieio();
                r = gHeatFailRes;
                Eieio();
                if (gHeatFailSeq == seq) { KwLog("    ", "the transfer", gKwChan, gKwRate, KW_XM_COMBINED, &r, NULL, 0); return true; }
            }
            Lg("    (its trace was replaced by a later failure's before it could be written)");
        }
        return true;
    }
    case kEvHeatBus:
        if (e->a) Lg("%s  heat: !! no sensor has answered for 3 passes in a row: one try a minute from now on, until one "
                     "does", t);
        else Lg("%s  heat: the sensors answer again: a pass every 5 s", t);
        return true;
    case kEvHeatWake:
        Lg("%s  heat: the first pass after the wake put every sensor and the Mac back in state 0 (the Mac's was %u): "
           "the brake is off until a reading says otherwise", t, (unsigned)e->a);
        return true;
    case kEvHeatQErr:
        Lg("%s  !! the heat pass could not be queued: QueueSecondaryInterruptHandler %ld, called at %s (%lu so far); the "
           "next try in 5 s", t, (long)(SInt32)e->b, LevelText((UInt32)e->a + 1), (unsigned long)e->c);
        return true;
    case kEvHeatStale:
        Lg("%s  !! a queued heat pass did not run within 5 s: given up and queued again (%lu so far)", t,
           (unsigned long)e->b);
        return true;
    /* 1.2 */
    case kEvHeatBusy:
        Lg("%s  heat: the pass came in the middle of another program's transfer on the chip's controller, and left it "
           "alone: the sensors wait for the next pass (%lu so far)", t, (unsigned long)e->b);
        return true;
    case kEvHeatFormat:
        Lg("%s  heat: the chip's register 0x7C reads 0x%02lX, was 0x%02lX: its readings are %s %s, and are taken as that",
           t, (unsigned long)e->b, (unsigned long)e->c, ((e->b ^ e->c) & 0x01) ? "now" : "still", FormatText(e->a != 0));
        return true;
    case kEvHeatChip:
        if (e->a) Lg("%s  heat: the chip's device ID reads 0x%02lX now (%s), was 0x%02lX", t, (unsigned long)e->b,
                     ChipName((UInt8)e->b), (unsigned long)e->c);
        else Lg("%s  heat: the chip answers now: its device ID is 0x%02lX (%s)", t, (unsigned long)e->b,
                ChipName((UInt8)e->b));
        return true;
    default:
        Lg("%s  (event %u: %u 0x%08lX 0x%08lX)", t, (unsigned)e->kind, (unsigned)e->a, (unsigned long)e->b,
           (unsigned long)e->c);
        break;
    }
    return false;
}

static Boolean RingTake(CsRing *r, CsEvent *out)            /* TASK LEVEL: the consumer */
{
    UInt32 t = r->tail;
    if (t == r->head) return false;
    *out = r->e[t % kCsRingN];
    r->tail = t + 1;
    return true;
}

static Boolean TbBefore(const CsEvent *x, const CsEvent *y)
{
    return x->tbHi < y->tbHi || (x->tbHi == y->tbHi && x->tbLo <= y->tbLo);
}

/* The three rings (the ticks', the sleep proc's, the heat pass's), in timebase order. TASK LEVEL. Returns true if a
 * heat record worth an immediate flush was among them. */
static Boolean Drain(void)
{
    CsEvent a, b, c;
    Boolean ha = RingTake(&gRt, &a), hb = RingTake(&gRs, &b), hc = RingTake(&gRh, &c), worth = false;
    static UInt32 sDropsT, sDropsS, sDropsH;
    while (ha || hb || hc) {
        const CsEvent *pick = NULL;
        int which = 0;
        if (ha) { pick = &a; which = 1; }
        if (hb && (pick == NULL || TbBefore(&b, pick))) { pick = &b; which = 2; }
        if (hc && (pick == NULL || TbBefore(&c, pick))) { pick = &c; which = 3; }
        if (EvLine(pick)) worth = true;
        if (which == 1) ha = RingTake(&gRt, &a);
        else if (which == 2) hb = RingTake(&gRs, &b);
        else hc = RingTake(&gRh, &c);
    }
    if (gRt.drops != sDropsT || gRs.drops != sDropsS || gRh.drops != sDropsH) {
        Lg("  !! the event rings were full: %lu, %lu and %lu records lost so far (the ticks', the sleep proc's, the "
           "heat pass's)", (unsigned long)gRt.drops, (unsigned long)gRs.drops, (unsigned long)gRh.drops);
        sDropsT = gRt.drops; sDropsS = gRs.drops; sDropsH = gRh.drops;
        worth = true;
    }
    return worth;
}

/* ------------------------------------------------------------------------------ the clock, measured ---- */
/* The R3xx CPU Probe's method (cpu_probe.c AddChain): dependent adds retire one a cycle on a G4, so 2,000,000 of
 * them take 2,000,000 cycles; timed against the timebase, best of 5. TASK LEVEL: about 13 ms at half clock. */
static UInt32 gSink;
static void AddChain(UInt32 loops)
{
    UInt32 x = 0, y = 3;
    while (loops--) {
        __asm__ volatile (".rept 100\n\tadd %0,%0,%1\n\t.endr" : "+r"(x) : "r"(y));
    }
    gSink += x;
}
static UInt32 Measure(void)                                 /* MHz x 10, or 0 if a switch ran meanwhile */
{
    UInt32 i, best = 0xFFFFFFFFUL, sw0 = gSw.switches, h, t0, t1, mhz10;
    if (gSw.state != kSwIdle) return 0;
    for (i = 0; i < 5; i++) {
        NKReadTB(&h, &t0);
        AddChain(20000);
        NKReadTB(&h, &t1);
        if (t1 - t0 < best) best = t1 - t0;
    }
    if (gSw.switches != sw0 || gSw.state != kSwIdle || best == 0) return 0;
    mhz10 = (20UL * gTbHz + best / 2) / best;              /* 2,000,000 cycles / best ticks x gTbHz / 1e6 x 10 */
    if (gSh) gSh->mhz10 = mhz10;
    return mhz10;
}
static void LgMeasure(const char *when)
{
    UInt32 m = Measure();
    if (m) Lg("  the clock %s: %lu.%lu MHz by the add chain (%s)", when, (unsigned long)(m / 10),
              (unsigned long)(m % 10), gSw.clock == kCsClkFull ? "the driver has full speed" :
              gSw.clock == kCsClkHalf ? "the driver has half speed" : "the driver does not know the speed");
    else Lg("  the clock %s: not measured (a switch was running)", when);
}

/* ---------------------------------------------------------------------------- the preferences ---- */
typedef struct { UInt32 magic; UInt16 layout, mode; UInt32 r1, r2; } CsPrefs;   /* 16 bytes, the data fork */

static OSErr PrefsSpec(FSSpec *sp, Boolean create)
{
    short v; long d; OSErr e;
    e = FindFolder(kOnSystemDisk, kPreferencesFolderType, create ? kCreateFolder : kDontCreateFolder, &v, &d);
    if (e != noErr) return e;
    return FSMakeFSSpec(v, d, "\p" CS_PREFS_NAME, sp);
}
static UInt32 LoadPrefs(void)                               /* TASK LEVEL; logs what it found */
{
    FSSpec sp; short ref; long n = (long)sizeof(CsPrefs); CsPrefs p; OSErr e;
    e = PrefsSpec(&sp, false);
    if (e == fnfErr) { Lg("  preferences: none yet (\"%s\"), so Full, as before this panel", CS_PREFS_NAME); return kCsModeFull; }
    if (e != noErr) { Lg("  preferences: not found (error %d), so Full", (int)e); return kCsModeFull; }
    e = FSpOpenDF(&sp, fsRdPerm, &ref);
    if (e != noErr) { Lg("  preferences: open error %d, so Full", (int)e); return kCsModeFull; }
    memset(&p, 0, sizeof p);
    e = FSRead(ref, &n, &p);
    (void)FSClose(ref);
    if (e != noErr || n != (long)sizeof p || p.magic != kCsSelector || p.layout != 1 || p.mode >= kCsModeCount) {
        Lg("  preferences: unreadable (error %d, %ld bytes, magic 0x%08lX, layout %u, mode %u), so Full", (int)e, n,
           (unsigned long)p.magic, (unsigned)p.layout, (unsigned)p.mode);
        return kCsModeFull;
    }
    Lg("  preferences: %s", ModeName(p.mode));
    return p.mode;
}
static OSErr SavePrefs(UInt32 mode)                         /* TASK LEVEL */
{
    FSSpec sp; short ref; long n = (long)sizeof(CsPrefs); CsPrefs p; OSErr e;
    e = PrefsSpec(&sp, true);
    if (e == fnfErr) e = FSpCreate(&sp, 'AbCs', 'pref', smSystemScript);
    if (e != noErr && e != dupFNErr) return e;
    e = FSpOpenDF(&sp, fsRdWrPerm, &ref);
    if (e != noErr) return e;
    memset(&p, 0, sizeof p);
    p.magic = kCsSelector; p.layout = 1; p.mode = (UInt16)mode;
    e = SetFPos(ref, fsFromStart, 0);
    if (e == noErr) e = FSWrite(ref, &n, &p);
    if (e == noErr) e = SetEOF(ref, (long)sizeof p);
    (void)FSClose(ref);
    (void)FlushVol(NULL, sp.vRefNum);
    return e;
}

/* --------------------------------------------------------------------------------- the heat brake ---- */
static void HeatPublish(void)        /* ANY LEVEL, memory only (the pass, the brake test, HeatFind): the panel's figures */
{
    int i;
    if (!gSh) return;
    for (i = 0; i < kCsHeatN; i++) {
        gSh->temp[i] = gSh->tempMax[i] = (SInt8)kCsTempNone;
        gSh->limitOn[i] = gSh->limitOff[i] = gSh->state[i] = 0;
    }
    for (i = 0; i < gHn; i++) {
        UInt32 id = gHs[i].id;
        if (id >= kCsHeatN) continue;
        gSh->temp[id] = (SInt8)(gHs[i].t == kHeatNoRead ? kCsTempNone : gHs[i].t);
        gSh->tempMax[id] = (SInt8)(gHs[i].tMax == kHeatNoRead ? kCsTempNone : gHs[i].tMax);
        gSh->limitOn[id] = (UInt8)gHs[i].band[0].hi;       /* on at this or above: state 0 holds while t < hi  */
        gSh->limitOff[id] = (UInt8)gHs[i].band[1].lo;      /* off at this or below: state 1 holds while t > lo */
        gSh->state[id] = (UInt8)gHs[i].state;
    }
    gSh->heatPasses = gHeatPasses;
    gSh->heatFails = gHeatFails;
    gSh->heatGapMax = gHeatGapMax;
    gSh->heatOnAt = gHeatOnAt;
    gSh->heat = gHeatBits;
}

/* "51 / 53 / 57 C", the sensors in kHeatReg's order: the chip's own, remote 1, remote 2 ("-" for no reading). */
static void HeatTemps(char *b, int max, Boolean highest)
{
    int i, o = 0, w;
    b[0] = 0;
    for (i = 0; i < gHn && o < max; i++) {
        SInt32 t = highest ? gHs[i].tMax : gHs[i].t;
        if (t == kHeatNoRead) w = snprintf(b + o, (size_t)(max - o), "%s-", i ? " / " : "");
        else w = snprintf(b + o, (size_t)(max - o), "%s%ld", i ? " / " : "", (long)t);
        if (w < 0) break;
        o += w;
    }
    if (o < max) snprintf(b + o, (size_t)(max - o), " C");
}

/* The chip and its controller, the only two things a CS_QTEST build has other code for. SECONDARY INTERRUPT LEVEL (the
 * pass), and INIT time (HeatFind): see EXECUTION LEVELS.
 * AdtRd: one register of the chip. KWR_ACK with *b set, or the transfer's KWR_* with *b as it was.
 * HeatBusBusy: is a transfer under way on the controller? It is then another program's, which the pass interrupted. */
#ifndef CS_QTEST
static int AdtRd(UInt8 reg, UInt8 *b, KWRes *r)
{
    return KwXfer(&gKw, gKwChan, gKwRate, KW_XM_COMBINED, gAdt7, 1, reg, b, 1, r);
}
static int HeatBusBusy(void) { return (KwRd(&gKw, KW_STATUS) & KW_ST_BUSY) != 0; }
#else
/* QEMU only (CS_QTEST): no such chip there, so a stand-in for the model CS_QTEST_MODEL (54: PowerBook5,4). A "transfer"
 * spins 0.5 ms on the timebase, about a KeyWest read's time, so the pass holds secondary interrupt level about as long
 * as on the AlBook. The readings follow Automatic's average load (tenths of a percent): the first register's (0x26, the
 * chip's own) is that sensor's limit less 10, plus load / 50, so on the PowerBook5,4 69 C at an idle Finder's 15% and
 * 86 C at 100%: over its 76 while the Mac is busy and back under 74 once it is idle. The other two stay far below: their
 * limits less 20, plus load / 100. An ADT7467's number format changes every 10 passes: its bytes jump by 64, and the
 * readings in the log must not. The controller is "in use" at the 4th and 5th pass, both to be given up, and from the
 * 10th to the 13th, of which the 13th goes ahead (HeatYield). As a PowerBook5,5 and 5,6 the chip does not tell its device
 * ID at start-up, nor to the first two passes: the third must read the sensors (HeatFormat). As a 5,7 it answers the first
 * question with a wrong byte, 0xFF, and the next question must put that right (HeatIdOpen). On the 5,6 and the 5,7 the
 * first ten passes are the Offset 64 ones: a chip taken for another would show 64 C too much from the first reading. */
#ifndef CS_QTEST_MODEL
#define CS_QTEST_MODEL 54
#endif
#define kQtAdt7467  (CS_QTEST_MODEL == 56 || CS_QTEST_MODEL == 57 || CS_QTEST_MODEL == 65 || CS_QTEST_MODEL == 67 \
                     || CS_QTEST_MODEL == 68)
#define kQtLate     (CS_QTEST_MODEL == 55 || CS_QTEST_MODEL == 56)
#define kQtWrongId  (CS_QTEST_MODEL == 57)
#define kQtOffFirst (CS_QTEST_MODEL == 56 || CS_QTEST_MODEL == 57)
static int AdtRd(UInt8 reg, UInt8 *b, KWRes *r)
{
    static UInt32 idReads;
    UInt32 h, t0, t1, l = gSh ? gSh->avgLoad : 0;
    Boolean off64 = kQtAdt7467 && ((gHeatPasses / 10) & 1) != (kQtOffFirst ? 1 : 0);
    int k;
    memset(r, 0, sizeof *r);
    NKReadTB(&h, &t0);
    do NKReadTB(&h, &t1); while (t1 - t0 < gTbMs / 2);
    if (l > 1000) l = 1000;
    if (reg == kAdtId && kQtLate && gHeatPasses < 3) { r->result = KWR_ADDR_NAK; return KWR_ADDR_NAK; }
    if (reg == kAdtId) *b = kQtWrongId && idReads++ == 0 ? 0xFF : kQtAdt7467 ? kChipADT7467 : kChipADT7460;
    else if (reg == kAdtCompany) *b = 0x41;
    else if (reg == kAdtConfig5) *b = off64 ? 0x00 : 0x01;
    else {
        for (k = 0; k < kHeatRegs && kHeatReg[k] != reg; k++) ;
        if (k == kHeatRegs) { r->result = KWR_ADDR_NAK; return KWR_ADDR_NAK; }    /* no such register: a mistake */
        *b = (UInt8)(gHeatTab[k][0].hi - (k ? 20 : 10) + (SInt32)(l / (k ? 100 : 50)) + (off64 ? 64 : 0));
    }
    r->result = KWR_ACK;
    return KWR_ACK;
}
static int HeatBusBusy(void)
{
    UInt32 p = gHeatPasses;
    return p == 4 || p == 5 || (p >= 10 && p <= 13);
}
#endif

/* Must the chip be asked for its device ID? Until it has told one (1.2: up to 1.1 one failed read at start-up cost the
 * brake until a restart), and for as long as what it told is neither chip's: such a byte may come from a bad transfer,
 * and believed for good it would have an ADT7467's Offset 64 readings taken 64 C too high until the next restart. */
static Boolean HeatIdOpen(void)
{
    return !gHeatChipSeen || (gHeatChip != kChipADT7460 && gHeatChip != kChipADT7467);
}

/* What the bytes of a pass's readings mean (cpuspeed_heat.h, HeatDecode), read before them: an ADT7467 has two number
 * formats, and a change is recorded in gRh. Every other chip has one, and nothing is read. The device ID comes first,
 * while it is open. KWR_ACK, or the failed transfer's KWR_*. SECONDARY INTERRUPT LEVEL, and INIT time. */
static int HeatFormat(KWRes *r)
{
    UInt8 b = 0;
    int i, res;
    if (HeatIdOpen()) {
        res = AdtRd(kAdtId, &b, r);
        if (res != KWR_ACK) return res;
        if (!gHeatChipSeen || b != gHeatChip) {
            RingPut(&gRh, kEvHeatChip, (UInt16)(gHeatChipSeen ? 1 : 0), b, gHeatChip);
            for (i = 0; i < gHn; i++) gHs[i].tMax = kHeatNoRead;   /* what was read as another chip's does not count */
        }
        gHeatChip = b;
        gHeatChipSeen = true;
    }
    if (gHeatChip != kChipADT7467) return KWR_ACK;
    res = AdtRd(kAdtConfig5, &b, r);
    if (res != KWR_ACK) return res;
    if (gHeatFmtSeen && b != gHeatFmt) RingPut(&gRh, kEvHeatFormat, (UInt16)((b & 0x01) ? 0 : 1), b, gHeatFmt);
    gHeatFmt = b;
    gHeatFmtSeen = true;
    gHeatOff64 = (b & 0x01) == 0;
    return KWR_ACK;
}

/* One sensor. fmt is this pass's HeatFormat: with that read failed, no byte can be believed, so none is read, and the
 * failure is this sensor's (its trace is still in *r). KWR_ACK with *t set (kHeatNoRead: the chip's fault byte), or the
 * transfer's KWR_* with *t = kHeatNoRead. SECONDARY INTERRUPT LEVEL, and INIT time. */
static int HeatRead(int i, int fmt, SInt32 *t, KWRes *r)
{
    UInt8 b = 0;
    int res = (fmt == KWR_ACK) ? AdtRd(gHs[i].reg, &b, r) : fmt;
    *t = (res == KWR_ACK) ? HeatDecode(b, gHeatOff64) : kHeatNoRead;
    return res;
}

/* A sensor's new reading into its state (cpuspeed_heat.h, HeatStep); a change is recorded in gRh for the log. SECONDARY
 * INTERRUPT LEVEL (and INIT time): no log line here. */
static void HeatTake(int i)
{
    UInt32 old = gHs[i].state, nw = HeatStep(gHs[i].band, old, gHs[i].t);
    const HeatBand *bd;
    if (nw == old) return;
    gHs[i].state = nw;
    bd = &gHs[i].band[nw == kHeatOver ? 0 : nw];            /* outside every band: the log names none */
    RingPut(&gRh, kEvHeatState, (UInt16)(((UInt32)i << 8) | nw),
            old | ((UInt32)(UInt8)bd->lo << 8) | ((UInt32)(UInt8)bd->hi << 16), (UInt32)gHs[i].t);
}

/* The Mac's thermal state from the sensors' (HeatPlatform), and the brake from it; a change is recorded in gRh. Returns 1
 * if the brake changed (the ticks act on gHeatBrake within 100 ms). SECONDARY INTERRUPT LEVEL (and INIT time). */
static int HeatDecide(void)
{
    UInt32 st[kHeatMax], plat, old = gHeatPlat;
    SInt32 tv[kHeatMax];
    int i;
    for (i = 0; i < gHn; i++) { st[i] = gHs[i].state; tv[i] = gHs[i].t; }
    plat = HeatPlatform(st, gHn, old);
    gHeatPlat = plat;
    if ((plat != 0) == (gHeatBrake != 0)) {
        if (plat != old) RingPut(&gRh, kEvHeatBrake, 2, plat, old);
        return 0;
    }
    gHeatBrake = (plat != 0);
    if (gSh) Publish();
    if (gHeatBrake) { gHeatOnAt = gTick; gHeatOns++; }
    RingPut(&gRh, kEvHeatBrake, (UInt16)(gHeatBrake ? 1 : 0), plat, HeatPack3(tv, gHn));
    return 1;
}

/* The sensors' pass, every 5 s (0.1d4): the tick queues HeatSih, which runs this. SECONDARY INTERRUPT LEVEL: memory,
 * the KeyWest transfers, RingPut into gRh; no log line (the File Manager), no TickCount, no snprintf. The order is
 * 0.1d2's HeatPass, which ran at accRun and was the same rule; only the logging moved to records. */
static void HeatScan(void)
{
    UInt32 now = gTick, wakes = gHeatWakes;
    int i, ok = 0, res, fmt;
    Boolean dead = false;
    KWRes r;

    gHeatPasses++;
    if (gHeatPasses > 1) {                                  /* gTick stops while asleep: a sleep is no gap */
        UInt32 gap = now - gHeatPassTick;
        if (gap > gHeatGapMax) gHeatGapMax = gap;
        if (gap >= kHeatGapLong) gHeatGapsLong++;
    } else RingPut(&gRh, kEvHeatPass1, 0, now, gSihLevel);
    gHeatPassTick = now;
    gHeatBits |= kCsHeatRead;
    if (wakes != gHeatWakesSeen) {                          /* Mac OS X's restoreThermalState */
        gHeatWakesSeen = wakes;
        for (i = 0; i < gHn; i++) gHs[i].state = 0;
        if (gHeatPlat) RingPut(&gRh, kEvHeatWake, (UInt16)gHeatPlat, 0, 0);
        gHeatPlat = 0;
    }
    if (gHn == 0 || ((gHeatBits & kCsHeatBusDown) && (gHeatPasses % 12) != 0)) { HeatPublish(); return; }
    if (HeatYield(HeatBusBusy(), &gHeatBusyRun)) {          /* 1.2: another program's transfer: leave it alone */
        if (++gHeatBusy % 100 == 1) RingPut(&gRh, kEvHeatBusy, 0, gHeatBusy, 0);    /* the 1st, the 101st ... */
        HeatPublish();
        return;
    }

    fmt = HeatFormat(&r);                                   /* 1.2: an ADT7467: what its bytes mean in this pass */
    for (i = 0; i < gHn; i++) {
        SInt32 t;
        if (dead) { gHs[i].t = kHeatNoRead; continue; }     /* the bus timed out: the rest wait for the next pass */
        res = HeatRead(i, fmt, &t, &r);
        gHs[i].t = t;
        if (t != kHeatNoRead) {
            ok++;
            gHs[i].failRun = 0;
            if (gHs[i].tMax == kHeatNoRead || t > gHs[i].tMax) gHs[i].tMax = t;
            continue;
        }
        gHs[i].fails++; gHs[i].failRun++; gHeatFails++;
        if (gHs[i].fails == 1 || gHs[i].fails % 100 == 0) {
            if (res != KWR_ACK) {                           /* the trace for the log: the trace, then its number */
                gHeatFailRes = r;
                Eieio();
                gHeatFailSeq = ((UInt32)i << 24) | (gHs[i].fails & 0xFFFFFFUL);
            }
            RingPut(&gRh, kEvHeatFail, (UInt16)(i | (fmt == KWR_ACK ? 0 : HeatIdOpen() ? kHeatFailId : kHeatFailFmt)),
                    (UInt32)res, gHs[i].fails);
        }
        if (res == KWR_TIMEOUT || res == KWR_BUSY) dead = true;
    }
    if (ok == 0) {
        if (++gHeatDeadPasses == 3 && !(gHeatBits & kCsHeatBusDown)) {
            gHeatBits |= kCsHeatBusDown;
            RingPut(&gRh, kEvHeatBus, 1, 0, 0);
        }
    } else {
        if (gHeatBits & kCsHeatBusDown) RingPut(&gRh, kEvHeatBus, 0, 0, 0);
        gHeatBits &= ~(UInt32)kCsHeatBusDown;
        gHeatDeadPasses = 0;
    }

    for (i = 0; i < gHn; i++) HeatTake(i);
    if (wakes != gHeatWakes) { HeatPublish(); return; }     /* a wake came during this pass: the next pass decides */
    (void)HeatDecide();                                     /* records its own change, if any */
    HeatPublish();
}

/* The pass's secondary interrupt handler: the tick queues it every 5 s (QueueSecondaryInterruptHandler). OS 9 runs it
 * before returning to whatever the tick interrupted, and one such handler at a time, so it never meets another
 * KeyWest transfer (see EXECUTION LEVELS). The flag is cleared last: the tick queues no other meanwhile. */
static OSStatus HeatSih(void *p1, void *p2)
{
    (void)p1; (void)p2;
    if (!gSihLevel) gSihLevel = (UInt32)CurrentExecutionLevel() + 1;
    HeatScan();
    gHeatQueued = 0;
    return noErr;
}

/* OS 9's accRun, every 5 s while an application calls WaitNextEvent: since 0.1d4 the log's time, not the sensors'.
 * The rings drained; a temperature line a minute while a reading moves, and one every 10 minutes regardless; the
 * flush only when something worth it came (see IDLE SLEEP). TASK LEVEL. */
static void HeatLog(void)
{
    UInt32 now = gTick, tk;
    int i;
    Boolean first, flush = false, moved = false;
    char stamp[32], tl[48];

    gRunPasses++;
    first = (gRunPasses == 1);
    if (!first) {                                           /* a game holds accRun off: run 48's 124 s */
        UInt32 gap = now - gRunTick;
        int kind = HeatRunGap(gap, gHeatWakes != gRunWakesAt, &gRunGapMax, &gRunGapsLong);   /* cpuspeed_heat.h */
        if (kind != kGapNone) {
            /* the records first, so the line follows what happened in the gap */
            (void)Drain();
            LgStamp(stamp, sizeof stamp);
            Lg("--- %s: accRun came back after %lu.%lu s (%s); the heat brake read the sensors %lu times meanwhile, "
               "at secondary interrupt level; the brake %s", stamp, (unsigned long)(gap / 10), (unsigned long)(gap % 10),
               kind == kGapSleep ? "a sleep and its wake came between: not counted as a gap"
                                 : "an application kept the Mac from SystemTask: a game, say",
               (unsigned long)(gHeatPasses - gRunPassesAt), gHn ? (gHeatBrake ? "ON" : "off") : "(none on this Mac)");
            flush = true;
        }
    }
    gRunTick = now;
    gRunPassesAt = gHeatPasses;
    gRunWakesAt = gHeatWakes;
    if (first) {
        LgStamp(stamp, sizeof stamp);
        Lg("--- the first accRun (OS 9's SystemTask reaches the driver), %s, %lu s after the load: the log is written "
           "from here while an application calls WaitNextEvent%s", stamp, (unsigned long)((TickCount() - gLoadTicks) / 60),
           gHn ? "" : "; no heat brake on this Mac");
        flush = true;
    }
    if (Drain()) flush = true;
    if (gHn) {
        tk = TickCount();
        for (i = 0; i < gHn; i++)
            if (gHs[i].t != kHeatNoRead && gHs[i].t != gHs[i].tTraced) moved = true;
        if (first || (tk - gHeatTraceAt >= kHeatTraceTicks && (moved || tk - gHeatTraceAt >= kHeatQuietTicks))) {
            UInt32 l = gSh ? gSh->nowLoad : kCsLoadNone;
            char ld[16];
            if (l == kCsLoadNone) strcpy(ld, "-");
            else snprintf(ld, sizeof ld, "%lu.%lu%%", (unsigned long)(l / 10), (unsigned long)(l % 10));
            LgStamp(stamp, sizeof stamp);
            HeatTemps(tl, sizeof tl, false);
            char lq[128];
            Lg("  heat %s: %s; the brake %s; clock %s, load %s; %lu passes (%s)", stamp + 11, tl,
               gHeatBrake ? "ON" : "off", gSw.clock == kCsClkFull ? "full" : (gSw.clock == kCsClkHalf ? "half" : "unknown"),
               ld, (unsigned long)gHeatPasses, QueuedText(lq, sizeof lq));
            for (i = 0; i < gHn; i++) gHs[i].tTraced = gHs[i].t;
            gHeatTraceAt = tk;
        }
    }
    if (flush) LogFlush();
}

/* The brake test's bands, changed where the pass runs, so a pass never meets them half changed. SECONDARY INTERRUPT
 * LEVEL (HeatTest's CallSecondaryInterruptHandler2). p1: non-zero on, 0 off; p2: an int, set to how many sensors'
 * limits were lowered, or -1 if a sensor has no reading (nothing is then changed). Memory only. */
static OSStatus HeatTestSih(void *p1, void *p2)
{
    int i, n = 0, *out = (int *)p2;
    if (p1 != NULL) {
        for (i = 0; i < gHn; i++) if (gHs[i].t == kHeatNoRead) { *out = -1; return noErr; }
        for (i = 0; i < gHn; i++) n += HeatTestBands(gHs[i].band, gHeatTab[gHs[i].id], gHs[i].t);
        gHeatBits |= kCsHeatTest;
    } else {
        for (i = 0; i < gHn; i++) memcpy(gHs[i].band, gHeatTab[gHs[i].id], sizeof gHs[i].band);
        gHeatBits &= ~(UInt32)kCsHeatTest;
    }
    HeatPublish();
    *out = n;
    return noErr;
}

/* "76/74, 75/73, 82/80": the on and off limits of the sensors read, this Mac's own or those in force. TASK LEVEL. */
static void HeatLimits(char *b, int max, Boolean own)
{
    int i, o = 0, w;
    b[0] = 0;
    for (i = 0; i < gHn && o < max; i++) {
        const HeatBand *bd = own ? gHeatTab[gHs[i].id] : gHs[i].band;
        w = snprintf(b + o, (size_t)(max - o), "%s%d/%d", i ? ", " : "", bd[0].hi, bd[1].lo);
        if (w < 0) break;
        o += w;
    }
}

/* The run-48 brake test (development builds; the panel's Test menu): on, the bands of every sensor with a reading
 * move to 5 C (on) and 3 C (off) above that reading, until a restart; off, this Mac's own again. The states are left
 * for the next pass to judge, as Mac OS X re-arms a sensor's thresholds and waits for it to report. TASK LEVEL: the
 * bands change at secondary interrupt level (HeatTestSih), the log line here. */
static long HeatTest(long on)
{
    char stamp[32], b[64], own[64];
    int n = 0;
    OSStatus s;
    if (gHn == 0) return -1;
    s = CallSecondaryInterruptHandler2(HeatTestSih, NULL, on ? (void *)1 : NULL, &n);
    if (s != noErr) {
        Lg("  !! the brake test: CallSecondaryInterruptHandler2 %ld: the limits are unchanged", (long)s);
        LogFlush();
        return -1;
    }
    if (n < 0) return -1;
    HeatLimits(b, sizeof b, false);
    HeatLimits(own, sizeof own, true);
    LgStamp(stamp, sizeof stamp);
    if (on) {
        char tl[48];
        HeatTemps(tl, sizeof tl, false);
        Lg("--- %s: the brake TEST: on/off limits %s C (%d of %d lowered: 5 and 3 C above the readings %s), until a "
           "restart; this Mac's own are %s", stamp, b, n, gHn, tl, own);
    } else Lg("--- %s: the brake test ended: this Mac's own limits %s C again", stamp, b);
    LogFlush();
    return noErr;
}

/* ------------------------------------------------------------------- the task-level pass, and the panel ---- */
static void StateLine(const char *head)
{
    UInt32 l = gSh->nowLoad, a = gSh->avgLoad;
    char nl[16], lv[128];
    if (l == kCsLoadNone) strcpy(nl, "none"); else snprintf(nl, sizeof nl, "%lu.%lu%%", (unsigned long)(l / 10), (unsigned long)(l % 10));
    Lg("%s mode %s, clock %s%s, load now %s, Automatic's average %lu.%lu%%, %lu switches, %lu faults; samples: "
       "%lu errors (last %ld), %lu odd; NM posts %lu (%lu refused); other sleep-queue messages %lu (last %lu, %s)",
       head, ModeName(gMode),
       gSw.clock == kCsClkFull ? "full" : (gSw.clock == kCsClkHalf ? "half" : "unknown"),
       gSleeping ? " (held full: a sleep demand)" : "", nl, (unsigned long)(a / 10), (unsigned long)(a % 10),
       (unsigned long)gSw.switches, (unsigned long)gSw.faults, (unsigned long)gSampleErrs, (long)gSampleErrLast,
       (unsigned long)gSampleOdd, (unsigned long)gNmPosts, (unsigned long)gNmErr, (unsigned long)gOtherMsgs,
       (unsigned long)gOtherLast, gOtherMsgs ? SleepMsgText(gOtherLast) : "none");
    if (gHn) {
        char tl[48], tm[48], ct[96];
        HeatTemps(tl, sizeof tl, false);
        HeatTemps(tm, sizeof tm, true);
        Lg("%s heat: %s (the highest since start-up %s); the brake %s, thermal state %lu%s, on %lu times; %lu sensor "
           "passes (%s), the longest gap %lu.%lu s, %lu gaps of 15 s or more; %lu failed reads; %s; %lu "
           "passes not queued (last error %ld), %lu given up", head, tl, tm, gHeatBrake ? "ON" : "off",
           (unsigned long)gHeatPlat, (gHeatBits & kCsHeatTest) ? ", TEST limits" : "", (unsigned long)gHeatOns,
           (unsigned long)gHeatPasses, LevelText(gSihLevel), (unsigned long)(gHeatGapMax / 10),
           (unsigned long)(gHeatGapMax % 10), (unsigned long)gHeatGapsLong, (unsigned long)gHeatFails,
           QueuedText(lv, sizeof lv), (unsigned long)gHeatQErrs, (long)(SInt32)gHeatQErrLast,
           (unsigned long)gHsc.stale);
        Lg("%s the sensors' chip: %s; %lu passes left it alone, another program's transfer being under way", head,
           ChipText(ct, sizeof ct), (unsigned long)gHeatBusy);
    } else Lg("%s heat: no brake on this Mac", head);
    Lg("%s the log's time, OS 9's accRun: %lu calls, the longest gap %lu.%lu s, %lu gaps of 15 s or more; the 100 ms "
       "tick has run at %s", head, (unsigned long)gRunPasses, (unsigned long)(gRunGapMax / 10),
       (unsigned long)(gRunGapMax % 10), (unsigned long)gRunGapsLong, LevelsText(gTickAt, lv, sizeof lv));
}

static pascal void CsNmResp(NMRecPtr r)                     /* TASK LEVEL */
{
    char st[32];
    (void)NMRemove(r);
    gPosted = 0;                                            /* after the remove: a post from here on is a new one */
    gPasses++;
    Drain();
    if (gPasses == 1) {
        LgStamp(st, sizeof st);
        Lg("--- the first task-level pass, %s (%lu s after the load)", st,
           (unsigned long)((TickCount() - gLoadTicks) / 60));
        StateLine("   ");
    }
    if (gWakeSeen == 2) {
        gWakeSeen = 0;
        LgStamp(st, sizeof st);
        Lg("--- after the wake, %s:", st);
        StateLine("   ");
        LgMeasure("after the wake");
    }
    LogFlush();
}

static pascal long CsPanelCall(long sel, long arg)          /* TASK LEVEL: the panel, through gPanelUPP */
{
    char st[32];
    UInt32 old;
    OSErr e;
    switch (sel) {
    case kCsCallOpen:
        Drain();
        LgStamp(st, sizeof st);
        Lg("--- the panel opened, %s: %s; its window %s; the graph %s (0x%02lX)", st,
           (arg & kCsOpenApp) ? "the application control panel" : "NOT the application control panel (an old copy?)",
           (arg & kCsOpenColour) ? "in colour" : "NOT in colour", (arg & kCsOpenOffscreen) ? "offscreen" : "drawn direct",
           (unsigned long)arg);
        StateLine("   ");
        LogFlush();
        return noErr;
    case kCsCallClose:
        Drain();
        LgStamp(st, sizeof st);
        Lg("--- the panel closed, %s:", st);
        StateLine("   ");
        LogFlush();
        return noErr;
    case kCsCallSetMode:
        if (arg < 0 || arg >= kCsModeCount) return paramErr;
        Drain();
        old = gMode;
        if ((UInt32)arg == kCsModeAuto && old != kCsModeAuto) gResetWanted = 1;   /* Automatic starts from scratch */
        gMode = (UInt32)arg;
        gSh->mode = (UInt32)arg;
        e = SavePrefs((UInt32)arg);
        LgStamp(st, sizeof st);
        Lg("--- %s: the panel chose %s (was %s); saved: %s (%d)%s", st, ModeName(arg), ModeName(old),
           e == noErr ? "yes" : "NO", (int)e, (gCaps & kCsCapSwitch) ? "" : "; this Mac's speed cannot be switched");
        LogFlush();
        return noErr;
    case kCsCallMeasure:
        return (long)Measure();
    case kCsCallFlush:
        Drain();
        LogFlush();
        return noErr;
    case kCsCallHeatTest:
        Drain();
        return HeatTest(arg);
    default:
        return paramErr;
    }
}

/* ------------------------------------------------------------------------------------ installation ------- */
static long PropRead(const RegEntryID *e, const char *name, void *buf, long cap)
{
    RegPropertyValueSize sz = 0, got;
    if (RegistryPropertyGetSize(e, name, &sz) != noErr) return -1;
    if ((long)sz > cap) return (long)sz;
    got = sz;
    if (sz > 0 && RegistryPropertyGet(e, name, buf, &got) != noErr) return -1;
    return (long)sz;
}
static Boolean PropU32(const RegEntryID *e, const char *name, UInt32 *out)
{
    UInt32 v[16];
    long n = PropRead(e, name, v, (long)sizeof v);
    if (n < 4 || n > (long)sizeof v) return false;
    *out = v[0];
    return true;
}
static void PropStr(const RegEntryID *e, const char *name, char *out, long cap)
{
    char raw[256];
    long n = PropRead(e, name, raw, (long)sizeof raw), i, o = 0;
    out[0] = 0;
    if (n <= 0 || n > (long)sizeof raw) return;
    for (i = 0; i < n && o < cap - 1; i++) {
        char c = raw[i];
        if (c == 0) { if (i + 1 < n && raw[i + 1] != 0) out[o++] = '|'; }
        else out[o++] = (c >= 32 && c < 127) ? c : '?';
    }
    out[o] = 0;
}
static Boolean ParentOf(const RegEntryID *e, RegEntryID *parent)
{
    RegEntryIter it;
    Boolean done = false;
    OSStatus err;
    if (RegistryEntryIterateCreate(&it) != noErr) return false;
    err = RegistryEntryIterateSet(&it, e);
    if (err == noErr) err = RegistryEntryIterate(&it, kRegIterParents, parent, &done);
    RegistryEntryIterateDispose(&it);
    return err == noErr && !done;
}
static void EntryPath(const RegEntryID *e, char *path, int cap)
{
    memset(path, 0, (size_t)cap);
    if (RegistryCStrEntryToPath(e, path, (RegPathNameSize)(cap - 1)) != noErr) strcpy(path, "?");
}

/* The first node with a property named prop (and, if want is not NULL, "name" equal to want). */
static Boolean FindNode(const char *prop, const char *want, RegEntryID *out)
{
    RegEntryIter it;
    RegEntryID node;
    Boolean done = false, first = true, found = false;
    char name[64];
    if (RegistryEntryIterateCreate(&it) != noErr) return false;
    for (;;) {
        OSStatus err = RegistryEntryIterate(&it, first ? kRegIterDescendants : kRegIterContinue, &node, &done);
        RegPropertyValueSize sz = 0;
        first = false;
        if (err != noErr || done) break;
        if (RegistryPropertyGetSize(&node, prop, &sz) == noErr) {
            if (want) PropStr(&node, "name", name, (long)sizeof name);
            if (!want || !strcmp(name, want)) { (void)RegistryEntryIDCopy(&node, out); found = true; }
        }
        (void)RegistryEntryIDDispose(&node);
        if (found) break;
    }
    RegistryEntryIterateDispose(&it);
    return found;
}

static void FindTimebase(void)
{
    RegEntryID n;
    UInt32 hz = 0;
    char path[200];
    if (FindNode("timebase-frequency", NULL, &n)) {
        EntryPath(&n, path, (int)sizeof path);
        if (PropU32(&n, "timebase-frequency", &hz) && hz >= 1000000UL && hz <= 100000000UL) {
            gTbHz = hz;
            Lg("  the timebase: %lu Hz (%s's timebase-frequency)", (unsigned long)hz, path);
        } else Lg("  the timebase: %s's timebase-frequency unreadable or odd (%lu): %lu Hz assumed", path,
                  (unsigned long)hz, (unsigned long)gTbHz);
        (void)RegistryEntryIDDispose(&n);
    } else Lg("  the timebase: no timebase-frequency in the Name Registry: %lu Hz assumed (the AlBook's, run 10)",
              (unsigned long)gTbHz);
    gTbMs = gTbHz / 1000;
}

/* The voltage select: cpu-vcore-select's reg, from mac-io's base. The base is believed only when two sources
 * agree: low memory's VIA less 0x16000 (Sleep Trace's and the wake recorder's way) and the mac-io node's own
 * AAPL,address. */
static void FindGpio(void)
{
    RegEntryID n, cur, par;
    UInt32 reg = 0, via = LmRead32(kLMVia), viaBase, aapl = 0, off;
    Boolean haveMacio = false;
    char path[200], name[64];
    int up;
    viaBase = via - kMacIOVia;
    if (!FindNode("reg", "cpu-vcore-select", &n)) {
        Lg("  the voltage select: no cpu-vcore-select node: the speed is not switched on this Mac");
        return;
    }
    EntryPath(&n, path, (int)sizeof path);
    if (!PropU32(&n, "reg", &reg)) reg = 0;
    cur = n;
    for (up = 0; up < 6 && !haveMacio; up++) {
        if (!ParentOf(&cur, &par)) break;
        if (up > 0) (void)RegistryEntryIDDispose(&cur);
        PropStr(&par, "name", name, (long)sizeof name);
        if (!strcmp(name, "mac-io") && PropU32(&par, "AAPL,address", &aapl)) haveMacio = true;
        cur = par;
    }
    if (up > 0) (void)RegistryEntryIDDispose(&cur);
    (void)RegistryEntryIDDispose(&n);
    off = (reg && reg < 0x50) ? reg + 0x50 : reg;          /* Linux's read_gpio: a reg below 0x50 is from 0x50 */
    Lg("  the voltage select: %s, reg 0x%lX -> mac-io + 0x%lX; mac-io's AAPL,address %s0x%08lX; low memory's VIA "
       "0x%08lX less 0x16000 = 0x%08lX", path, (unsigned long)reg, (unsigned long)off, haveMacio ? "" : "(not found) ",
       (unsigned long)aapl, (unsigned long)via, (unsigned long)viaBase);
    if (!reg || off != kVcoreDefault) {
        Lg("  !! cpu-vcore-select's offset is 0x%lX, not the AlBook's 0x6B: not used", (unsigned long)off);
        return;
    }
    if (!haveMacio || aapl != viaBase || (aapl & 0xFFFFUL)) {
        Lg("  !! mac-io's base is not agreed by both sources: the voltage select is not used");
        return;
    }
    gGpioAddr = (volatile UInt8 *)(aapl + off);
    gCaps |= kCsCapGpio;
    {
        char g[96];
        GpioText(HwGpioRd(), g, (int)sizeof g);
        Lg("  the voltage select at 0x%08lX reads %s", (unsigned long)gGpioAddr, g);
    }
}

static void C4(UInt32 v, char *s)
{
    int i;
    for (i = 0; i < 4; i++) {
        char c = (char)(v >> (24 - 8 * i));
        s[i] = (c >= 32 && c < 127) ? c : '?';
    }
    s[4] = 0;
}

/* The NanoKernel's idle task, by MP call 37 (every task) and call 60 (its name). */
static void FindIdle(void)
{
    UInt32 id = 0, next = 0, name = 0, queue = 0, state = 0, weight = 0, hi = 0, lo = 0, pid = 0, n = 0;
    long st;
    char nm[8];
    Lg("  the NanoKernel's tasks (MP call 37, class 2; names and time by call 60):");
    while (n < 64 && (st = NKNextTask(id, &next)) == 0) {
        id = next;
        n++;
        if (NKTaskNames(id, &name, &queue, &state, &weight) != 0) { Lg("    task 0x%08lX: no name (call 60 refused)", (unsigned long)id); continue; }
        if (NKTaskCpu(id, &hi, &lo, &pid) != 0) hi = lo = pid = 0;
        C4(name, nm);
        Lg("    task 0x%08lX '%s' process 0x%08lX weight %lu: %lu ms of processor time", (unsigned long)id, nm,
           (unsigned long)pid, (unsigned long)weight,
           (unsigned long)(((((unsigned long long)hi) << 32) | lo) * 1000ULL / gTbHz));
        if (name == 0x69646C65UL && !gIdleTask) gIdleTask = id;          /* 'idle' */
        if (name == 0x626C7565UL && !gBlueTask) gBlueTask = id;          /* 'blue' */
    }
    Lg("    (%lu tasks; the walk ended with %ld)", (unsigned long)n, (long)st);
    if (gIdleTask && NKTaskCpu(gIdleTask, &hi, &lo, &pid) == 0) {
        gCaps |= kCsCapLoad;
        Lg("  the load: from the idle task 0x%08lX ('blue' is 0x%08lX)", (unsigned long)gIdleTask, (unsigned long)gBlueTask);
    } else Lg("  !! no idle task found: no load figures, so no graph, and Automatic runs at full speed");
}

/* The heat brake's sensors, at start-up: the limits for this model (HeatTableFor); from the Name Registry the chip's
 * node and its KeyWest controller (CPU Temp 1.9's find_tree_adt and keywest_props) and the node's lists of its sensors,
 * which pair the chip's registers with Mac OS X's sensor numbers (cpuspeed_heat.h, WHICH REGISTER IS WHICH SENSOR); the
 * chip's ID and number format; and a first reading of each. TASK LEVEL (INIT time: no other user of the bus is running
 * yet). Needs gSh (HeatPublish). */
typedef struct HeatLists {                                  /* the chip node's lists, as the tree has them */
    UInt32 vers;                                            /* "hwsensor-params-version"; 0: none */
    UInt32 ids[16];                                         /* "hwsensor-id" */
    int    nid;                                             /* the numbers in it; 0: no such property */
    char   type[256], where[256];                           /* "hwsensor-type", "hwsensor-location": strings, each ended
                                                               by a 0 byte */
    long   ntype, nwhere;                                   /* their bytes; 0: no such property */
} HeatLists;

/* Steps 1 and 2: the chip's node, its lists, and its controller. False, with the reason in the log: no brake. */
#ifndef CS_QTEST
static long PropList(const RegEntryID *e, const char *name, void *buf, long cap)   /* its bytes; 0: none, or over cap */
{
    long n = PropRead(e, name, buf, cap);
    return (n > 0 && n <= cap) ? n : 0;
}

static Boolean HeatFindBus(HeatLists *l)
{
    RegEntryIter it;
    RegEntryID node, adt, p1, ctl;
    Boolean done = false, first = true, found = false, haveCtl = false;
    char compat[256], name[64], path[200];
    UInt32 reg = 0, bus = 0, aa = 0, step = 0x10, rate = 0;
    int shift;

    /* 1. the ADT746x */
    if (RegistryEntryIterateCreate(&it) != noErr) { Lg("  !! the heat brake: the Name Registry refused an iterator: no brake"); return false; }
    for (;;) {
        OSStatus err = RegistryEntryIterate(&it, first ? kRegIterDescendants : kRegIterContinue, &node, &done);
        first = false;
        if (err != noErr || done) break;
        PropStr(&node, "compatible", compat, (long)sizeof compat);
        if (strstr(compat, "adt7460") || strstr(compat, "adt7467")) { (void)RegistryEntryIDCopy(&node, &adt); found = true; }
        (void)RegistryEntryIDDispose(&node);
        if (found) break;
    }
    RegistryEntryIterateDispose(&it);
    if (!found) { Lg("  !! the heat brake: no adt7460 or adt7467 node in the Name Registry: no brake"); return false; }
    if (!PropU32(&adt, "hwsensor-params-version", &l->vers)) l->vers = 0;
    l->nid = (int)(PropList(&adt, "hwsensor-id", l->ids, (long)sizeof l->ids) / 4);
    l->ntype = PropList(&adt, "hwsensor-type", l->type, (long)sizeof l->type);
    l->nwhere = PropList(&adt, "hwsensor-location", l->where, (long)sizeof l->where);
    EntryPath(&adt, path, (int)sizeof path);
    if (!PropU32(&adt, "reg", &reg) || (reg & 0xFF) == 0) {
        Lg("  !! the heat brake: %s has no usable reg (0x%lX): no brake", path, (unsigned long)reg);
        (void)RegistryEntryIDDispose(&adt);
        return false;
    }

    /* 2. its controller: the parent, or the parent of an i2c-bus parent (whose reg is then the channel) */
    if (ParentOf(&adt, &p1)) {
        PropStr(&p1, "name", name, (long)sizeof name);
        if (!strcmp(name, "i2c-bus")) {
            if (!PropU32(&p1, "reg", &bus)) bus = 0;
            gKwChan = (int)(bus & 0x0F);
            haveCtl = ParentOf(&p1, &ctl);
            (void)RegistryEntryIDDispose(&p1);
        } else {
            gKwChan = (int)((reg >> 8) & 0x0F);
            ctl = p1;
            haveCtl = true;
        }
    }
    (void)RegistryEntryIDDispose(&adt);
    if (!haveCtl) { Lg("  !! the heat brake: %s has no controller above it: no brake", path); return false; }
    PropStr(&ctl, "compatible", compat, (long)sizeof compat);
    if ((!strstr(compat, "keywest-i2c") && !strstr(compat, "uni-n-i2c")) || !PropU32(&ctl, "AAPL,address", &aa) || aa == 0) {
        Lg("  !! the heat brake: the controller above %s is not a mapped KeyWest (compatible \"%s\", AAPL,address "
           "0x%08lX): no brake", path, compat, (unsigned long)aa);
        (void)RegistryEntryIDDispose(&ctl);
        return false;
    }
    if (!PropU32(&ctl, "AAPL,address-step", &step) || step == 0) step = 0x10;
    if (!PropU32(&ctl, "AAPL,i2c-rate", &rate)) rate = 0;
    (void)RegistryEntryIDDispose(&ctl);
    for (shift = 0; shift < 9 && (1UL << shift) != step; shift++) ;
    if (shift >= 9) {
        Lg("  !! the heat brake: AAPL,address-step 0x%lX is not a power of two: no brake", (unsigned long)step);
        return false;
    }
    gKw.base = aa; gKw.shift = shift;
    gKwRate = KwRateBits(rate);
    gAdt7 = (UInt8)((reg & 0xFF) >> 1);
    Lg("  the heat brake: %s (\"%s\"), reg 0x%lX: KeyWest channel %d, address 0x%02X; the controller at 0x%08lX, "
       "step 0x%lX, AAPL,i2c-rate %lu (%s)", path, strstr(compat, "uni-n") ? "uni-n-i2c" : "keywest-i2c",
       (unsigned long)reg, gKwChan, (unsigned)gAdt7, (unsigned long)aa, (unsigned long)step, (unsigned long)rate,
       KwRateName(gKwRate));
    return true;
}
#else
/* QEMU's build (CS_QTEST): its Mac has no such chip, so the stand-in's lists: the AlBook's own (SensorProbe's log,
 * 2026-12-08), with other locations, by which such a build is known. NEVER FOR A MAC. */
static Boolean HeatFindBus(HeatLists *l)
{
    static const UInt32 kIds[6] = { 0, 1, 2, 0x10, 0x20, 0x21 };
    static const char kType[] = "temperature\0temperature\0temperature\0voltage\0fanspeed\0fanspeed";
    static const char kWhere[] = "STAND-IN LOCAL\0STAND-IN CPU\0STAND-IN PWR\0STAND-IN CORE\0STAND-IN FAN\0STAND-IN FAN";
    _Static_assert(sizeof kIds <= sizeof l->ids && sizeof kType <= sizeof l->type && sizeof kWhere <= sizeof l->where,
                   "the stand-in's lists do not fit");
    (void)gKw; (void)gAdt7;                                 /* no KeyWest here: the stand-in reads make no transfer */
    l->vers = 1;
    memcpy(l->ids, kIds, sizeof kIds);
    l->nid = (int)(sizeof kIds / sizeof kIds[0]);
    memcpy(l->type, kType, sizeof kType);
    l->ntype = (long)sizeof kType;
    memcpy(l->where, kWhere, sizeof kWhere);
    l->nwhere = (long)sizeof kWhere;
    return true;
}
#endif

/* Step 3: which sensor each register is, with its limits, into gHs. TASK LEVEL (INIT time). */
static void HeatSensors(const HeatLists *l)
{
    static const char *const kWhich[kHeatRegs] = { "the chip's own", "remote 1", "remote 2" };
    static const UInt32 kPlain[kHeatRegs] = { 0, 1, 2 };
    Boolean lists = l->vers == 1 && l->nid > 0 && l->ntype > 0;     /* what Apple's driver for the chip asks for */
    int k, j;
    if (lists) Lg("  its sensors, by the node's lists, as Mac OS X pairs them (hwsensor-params-version 1, %d in hwsensor-id):",
                  l->nid);
    else Lg("  !! its node has no lists of its sensors as Mac OS X reads them (hwsensor-params-version %lu, %d in hwsensor-id, "
            "%ld bytes of hwsensor-type): numbered 0, 1, 2, as in every tree seen so far:", (unsigned long)l->vers, l->nid,
            l->ntype);
    for (k = 0; k < kHeatRegs; k++) {
        char type[32], where[64];
        HeatSensor *h;
        long id;
        if (!lists) strcpy(type, "temperature");
        else if (!HeatListPart(l->type, l->ntype, k, type, (int)sizeof type)) strcpy(type, "none");
        if (!HeatListPart(l->where, l->nwhere, k, where, (int)sizeof where) || !where[0]) strcpy(where, kWhich[k]);
        id = HeatSensorId(lists ? l->ids : kPlain, lists ? l->nid : kHeatRegs, k, type, gHeatTab);
        if (id < 0) {
            Lg("    register 0x%02X (%s): not read: number %ld, type \"%s\", \"%s\"", (unsigned)kHeatReg[k], kWhich[k],
               (lists && k < l->nid) ? (long)l->ids[k] : -1L, type, where);
            continue;
        }
        h = &gHs[gHn++];
        h->id = (UInt32)id;
        h->reg = kHeatReg[k];
        for (j = 0; j < (int)sizeof h->where - 1 && where[j]; j++) h->where[j] = where[j];   /* cut to fit */
        h->where[j] = 0;
        memcpy(h->band, gHeatTab[id], sizeof h->band);
        h->state = 0;
        Lg("    sensor %ld, \"%s\": register 0x%02X (%s): the brake on at %d C, off at %d C", id, where, (unsigned)h->reg,
           kWhich[k], h->band[0].hi, h->band[1].lo);
    }
}

/* Steps 1 to 4: the limits, the chip, its controller, its sensors, its ID. True if the brake has sensors to read. TASK
 * LEVEL (INIT time). */
static Boolean HeatFindChip(const char *model)
{
    static HeatLists l;                                     /* 600 bytes: not on an INIT's stack */
    UInt8 idb = 0, co = 0;
    int r1, r2;
    KWRes r;
#ifdef CS_QTEST
    char qm[16];
    snprintf(qm, sizeof qm, "PowerBook%d,%d", CS_QTEST_MODEL / 10, CS_QTEST_MODEL % 10);
    Lg("  the heat brake: CS_QTEST, QEMU's build, NEVER FOR A MAC: a stand-in for a %s's chip, whose readings follow the "
       "load: sensor 0 its limit - 10 C + Automatic's average / 50, sensors 1 and 2 theirs - 20 C + the average / 100; "
       "each read spins 0.5 ms", qm);
    model = qm;
#endif
    gHeatTab = HeatTableFor(model);
    if (gHeatTab == NULL) {
        Lg("  the heat brake: none here: it has limits for the laptops whose speed can be switched, and this is %s",
           model[0] ? model : "a Mac with no model property");
        return false;
    }
    gHeatBits |= kCsHeatTable;
    if (!HeatFindBus(&l)) return false;
    HeatSensors(&l);
    if (gHn == 0) { Lg("  !! the heat brake: none of the chip's registers is a sensor with a limit: no brake"); return false; }

    /* 4. the chip answers: its device ID and its maker. (SensorProbe read 0x27 and 0x41 on the AlBook, 2026-12-08.) If
     * it does not, it is asked again by every pass (HeatFormat). */
    r1 = AdtRd(kAdtId, &idb, &r);
    if (r1 != KWR_ACK) {
        Lg("  !! the chip did not answer the read of its device ID: it is asked again before every pass, and no sensor is "
           "read until it has told it:");
        KwLog("    ", "the transfer", gKwChan, gKwRate, KW_XM_COMBINED, &r, NULL, 0);
        return true;
    }
    gHeatChip = idb;
    gHeatChipSeen = true;
    r2 = AdtRd(kAdtCompany, &co, &r);
    Lg("  the chip: device ID 0x%02X (%s), company 0x%02X (%s)", (unsigned)idb, ChipName(idb), (unsigned)co,
       r2 != KWR_ACK ? "the read failed" : (co == 0x41 ? "Analog Devices" : "not 0x41, Analog Devices' code"));
    return true;
}

/* The heat brake's sensors at start-up, and a first reading of each. TASK LEVEL (INIT time, before the tick is
 * installed: nothing else makes a transfer meanwhile; see EXECUTION LEVELS). */
static void HeatFind(const char *model)
{
    int i, fmt;
    KWRes r;

    for (i = 0; i < kHeatMax; i++) gHs[i].t = gHs[i].tMax = gHs[i].tTraced = kHeatNoRead;
    if (!HeatFindChip(model)) return;

    /* 5. a first reading of each: Mac OS X's sensors report at once if they start above state 0's band */
    fmt = HeatFormat(&r);
    if (fmt != KWR_ACK)
        Lg("  !! the chip's %s could not be read (%s): no reading until it can",
           HeatIdOpen() ? "device ID, register 0x3D," : "number format, register 0x7C,", KwResName(fmt));
    else if (gHeatChip == kChipADT7467)
        Lg("  its number format: register 0x7C reads 0x%02X: %s%s", (unsigned)gHeatFmt, FormatText(gHeatOff64),
           gHeatOff64 ? ", the chip's own way at power-on" : ", as Open Firmware sets it");
    for (i = 0; i < gHn; i++) {
        SInt32 t;
        int res = HeatRead(i, fmt, &t, &r);
        gHs[i].t = gHs[i].tMax = t;
        if (t == kHeatNoRead) {
            gHs[i].fails++; gHeatFails++;
            Lg("  !! sensor %lu (%s): no reading at start-up (%s)", (unsigned long)gHs[i].id, gHs[i].where,
               res == KWR_ACK ? "its fault byte: a remote diode open or shorted" : KwResName(res));
        }
        HeatTake(i);
    }
    gHeatBits |= kCsHeatFound;
    (void)HeatDecide();
    (void)Drain();                                          /* HeatTake's and HeatDecide's records, in order */
    {
        char tl[48];
        HeatTemps(tl, sizeof tl, false);
        /* the wait in microseconds; QEMU's 0.1d4 run 1 printed seconds under "ms" ("0.120 ms" for 120 ms) */
        unsigned long long us = (gKwWait * 65536ULL * 1000000ULL) / gTbHz;
        Lg("  at start-up: %s; the Mac's thermal state %lu, the brake %s. Sensor 3, the battery's, is not read: OS 9 has "
           "no call for the battery's temperature. A pass every 5 s from the 100 ms tick, at secondary interrupt "
           "level; the KeyWest's waits end after %lu.%lu ms at most (%lu x 2^16 timebase ticks)",
           tl, (unsigned long)gHeatPlat, gHeatBrake ? "ON" : "off", (unsigned long)(us / 1000ULL),
           (unsigned long)((us % 1000ULL) / 100ULL), (unsigned long)gKwWait);
    }
    HeatPublish();
}

/* Allocate in the system heap. TASK LEVEL (INIT time). */
static Boolean MakeParts(void)
{
    enum { kPanelCallInfo = kPascalStackBased | RESULT_SIZE(SIZE_CODE(sizeof(long)))
                            | STACK_ROUTINE_PARAMETER(1, SIZE_CODE(sizeof(long)))
                            | STACK_ROUTINE_PARAMETER(2, SIZE_CODE(sizeof(long))) };
    THz z = GetZone();
    SetZone(SystemZone());
    gSh       = (CsShared *)NewPtrSysClear((Size)sizeof(CsShared));
    gTickUPP  = NewTimerUPP(CsTickTask);
    gUpUPP    = NewTimerUPP(CsUpTask);
    gNmUPP    = NewNMUPP(CsNmResp);
    gSqUPP    = NewSleepQUPP(CsSleepProc);
    gPanelUPP = NewRoutineDescriptor((ProcPtr)CsPanelCall, kPanelCallInfo, kPowerPCISA);
    gNM       = (NMRecPtr)NewPtrSysClear((Size)sizeof(NMRec));
    gSq       = (SleepQRec *)NewPtrSysClear((Size)sizeof(SleepQRec));
    SetZone(z);
    if (!gSh || !gTickUPP || !gUpUPP || !gNmUPP || !gSqUPP || !gPanelUPP || !gNM || !gSq) return false;
    (void)HoldMemory(gSh, (unsigned long)sizeof(CsShared));
    gNM->qType = nmType;
    gNM->nmResp = gNmUPP;
    gNM->nmRefCon = (long)kCsSelector;                     /* silent: no mark, icon, sound or text */
    gSq->sleepQType = slpQType;
    gSq->sleepQProc = gSqUPP;
    gSq->sleepQFlags = 0;
    return true;
}

static void CsInstall(void)                                 /* TASK LEVEL: DoDriverIO kInitialize, INIT time */
{
    char model[64], st[32];
    RegEntryID root;
    UInt32 hid1 = 0, i;
    long r;
    SInt32 have = 0;
    OSErr e;
    gLoadTicks = TickCount();
    NKReadTB(&gStartHi, &gStartLo);
    Lg("  the resident part: built " __DATE__ " " __TIME__ "; TickCount %lu", (unsigned long)gLoadTicks);
    model[0] = 0;
    if (RegistryCStrEntryLookup(NULL, "Devices:device-tree", &root) == noErr) {
        PropStr(&root, "model", model, (long)sizeof model);
        (void)RegistryEntryIDDispose(&root);
    }
    if (Gestalt(gestaltVMAttr, &have) != noErr) have = 0;   /* 1.2: with VM on, CPU Temp reads the chip at task level */
    Lg("  this Mac: %s; virtual memory is %s", model[0] ? model : "(no model property)",
       (have & (1L << gestaltVMPresent)) ? "on" : "off");
    have = 0;
    {   /* 1.2: what the ticks and the pass touch must never page out. Apple: OS 9 "automatically keeps the entire system
         * heap in physical memory at all times" (Inside Macintosh: Memory, Virtual Memory Manager). The code is in the
         * held image (InstallMe) and the panel's block is held (MakeParts); this copy's data is where the Code Fragment
         * Manager put it, so say where that is. Low memory's SysZone, and the zone's first word, its end */
        UInt32 zone = LmRead32(0x02A6UL), end = zone ? LmRead32(zone) : 0, data = (UInt32)&gTickTM;
        Boolean in = data > zone && data < end;
        Lg("  %sthe driver's data at 0x%08lX is %s the system heap (0x%08lX to 0x%08lX)%s", in ? "" : "!! ",
           (unsigned long)data, in ? "in" : "NOT in", (unsigned long)zone, (unsigned long)end,
           in ? ", which virtual memory never pages out" : "");
    }
    if (Gestalt(kCsSelector, &have) == noErr) {
        Lg("!! Gestalt 'AbCs' is already 0x%08lX: another CPU Speed runs (two copies installed?): this one stands down",
           (unsigned long)have);
        LogFlush();
        return;
    }
    FindTimebase();
    /* the KeyWest's wait, about 117 ms in units of 2^16 timebase ticks, and 2 more for the units' rounding (34 on the
     * AlBook, 121 ms); gTbMs is 1,000 to 100,000, so the product stays far inside 32 bits */
    gKwWait = ((117UL * gTbMs) >> 16) + 2;
#ifdef CS_QTEST
    Lg("  !! CS_QTEST: QEMU's build, with stand-in sensors: NEVER FOR A MAC");
#endif

    /* the processor and the ROM's call */
    r = NKDfs(kNKDFSRead, &hid1);
    if (r == 0) {
        gCaps |= kCsCap7447A | kCsCapCall;
        Lg("  MP call 113: present; a 7447A; HID1 0x%08lX, %s", (unsigned long)hid1, Hid1Text(hid1));
    } else if (r == kNKDFSNot7447A) {
        gCaps |= kCsCapCall;
        Lg("  MP call 113: present; the processor is not a 7447A (PVR 0x%08lX): the speed is not switched",
           (unsigned long)hid1);
    } else if (r == kNKDFSNoCall) {
        Lg("  MP call 113: NOT in this ROM (-4; the ROMs of MacOS9-G4-Laptop-ROMs have it): the speed is not switched");
    } else Lg("  !! MP call 113: status %ld, r4 0x%08lX: the speed is not switched", r, (unsigned long)hid1);
    if ((gCaps & (kCsCap7447A | kCsCapCall)) == (kCsCap7447A | kCsCapCall)) FindGpio();
    else Lg("  the voltage select: not looked for");
    if ((gCaps & (kCsCap7447A | kCsCapCall | kCsCapGpio)) == (kCsCap7447A | kCsCapCall | kCsCapGpio))
        gCaps |= kCsCapSwitch;
    FindIdle();
    if (!(gCaps & (kCsCapSwitch | kCsCapLoad))) {
        Lg("  nothing to switch and no load figures: CPU Speed stands down: nothing is installed");
        LogFlush();
        return;
    }
    gMode = LoadPrefs();

    if (!MakeParts()) {
        Lg("!! the system heap refused a part: CPU Speed stands down");
        LogFlush();
        return;
    }
    gSw.waitTb = gTbMs;                                     /* 1 ms */
    gSw.settleTb = gTbMs / 10;                              /* 100 us */
    gSw.clock = kCsClkUnknown;
    if (gCaps & kCsCapSwitch) gSw.clock = (hid1 & kHID1_DFS) ? kCsClkHalf : kCsClkFull;
    for (i = 0; i < kCsGraphN; i++) { gSh->load[i] = kCsLoadNone; gSh->speed[i] = 0; }
    gSh->layout = kCsLayout;
    gSh->size = (UInt16)sizeof(CsShared);
    gSh->vers = ((UInt32)CS_VERS_MAJOR << 24) | ((UInt32)CS_VERS_MINOR << 16) | ((UInt32)CS_VERS_STAGE_BYTE << 8) | CS_VERS_REV;
    gSh->caps = gCaps;
    gSh->panelCall = (UInt32)gPanelUPP;
    gSh->mode = gMode;
    gSh->nowLoad = kCsLoadNone;
    gSh->hid1 = hid1;
    gSh->gpio = (gCaps & kCsCapGpio) ? (0x100UL | HwGpioRd()) : 0;
    gSh->machine = !strcmp(model, "PowerBook5,4") ? kCsMacPB54 : !strcmp(model, "PowerBook6,7") ? kCsMacPB67
                 : kCsMacOther;                             /* 1.1's About read it; from 1.2 on nothing does */
    HeatFind(model);                                        /* the heat brake's sensors, and a first reading */
    HeatPublish();
    Publish();
    gSh->magic = kCsSelector;
    e = NewGestaltValue(kCsSelector, (SInt32)gSh);
    if (e != noErr) {
        Lg("!! NewGestaltValue('AbCs') error %d: the panel could not find this driver: CPU Speed stands down", (int)e);
        LogFlush();
        return;
    }

    /* the saved mode, now, before the desktop: Automatic is left to the ticks, which start at once */
    if (gCaps & kCsCapSwitch) {
        Lg("  start-up: %s, from %s", ModeName(gMode), gSw.clock == kCsClkFull ? "full speed" : "half speed");
        SwVerify(&gSw, &gRt, 0);                            /* full clock on a low select is raised at once */
        /* Both record their outcome, a done switch or a fault with what was read, in gRt, and Drain logs it: */
        if (gMode == kCsModeFull && gSw.clock != kCsClkFull && !gHeatBrake) (void)SwFullNow(&gSw, &gRt);
        else if (gMode == kCsModeHalf && gSw.clock != kCsClkHalf) (void)SwStep(&gSw, &gRt, kCsClkHalf, kSrcStart, 0, 0);
        Drain();
        Publish();
    }

    memset(&gTickTM, 0, sizeof gTickTM);
    gTickTM.tmAddr = gTickUPP;
    InsXTime((QElemPtr)&gTickTM);
    memset(&gUpTM, 0, sizeof gUpTM);
    gUpTM.tmAddr = gUpUPP;
    InsXTime((QElemPtr)&gUpTM);
    NKReadTB(&i, &gSecTb);
    PrimeTime((QElemPtr)&gTickTM, 100);
    SleepQInstall(gSq);
    LgMeasure("at start-up");
    LgStamp(st, sizeof st);
    Lg("  installed %s: caps 0x%02lX (%s%s%s%s), mode %s; Gestalt 'AbCs' = 0x%08lX; the 100 ms tick, the sleep "
       "queue proc 0x%08lX, the panel's call 0x%08lX", st, (unsigned long)gCaps,
       (gCaps & kCsCap7447A) ? "7447A " : "", (gCaps & kCsCapCall) ? "call-113 " : "",
       (gCaps & kCsCapGpio) ? "voltage-select " : "", (gCaps & kCsCapLoad) ? "load" : "", ModeName(gMode),
       (unsigned long)gSh, (unsigned long)gSqUPP, (unsigned long)gPanelUPP);
    if (!(gCaps & kCsCapSwitch)) Lg("  this Mac's speed is not switched: the graph and Automatic's figures only");
    PostNM();
    LogFlush();
}

/* -------------------------------------------------------------- native-driver shape (NECQuiet's) ---- */
typedef struct { UInt8 len; char s[31]; } DStr31;
typedef struct { UInt8 a, b, c, d; } DNumVer;
typedef struct { OSType category, type; DNumVer version; } DServiceInfo;
typedef struct {
    OSType sig; UInt32 descVersion; DStr31 nameInfoStr; DNumVer typeVersion;
    UInt32 driverRuntime; DStr31 driverName; UInt32 reserved[8];
    UInt32 nServices; DServiceInfo service0;
} ResidentDriverDesc;
ResidentDriverDesc TheDriverDescription = {
    0x6d74656aUL /* 'mtej' */, 0,
    { 11, "cspd,resdnt" }, { CS_VERS_MAJOR, CS_VERS_MINOR, CS_VERS_STAGE_BYTE, CS_VERS_REV },
    0x00000003UL,
    { 12, "CPUSpeedDrvr" }, { 0,0,0,0,0,0,0,0 }, 1,
    { 0x6e647276UL /*'ndrv'*/, 0x6d697363UL /*'misc'*/, { CS_VERS_MAJOR, CS_VERS_MINOR, CS_VERS_STAGE_BYTE, CS_VERS_REV } }
};

/* Called by the 68K INIT through Mixed Mode, in the TRANSIENT copy: make this fragment resident, which runs
 * DoDriverIO(kInitialize) in the resident copy. */
void InstallMe(void)
{
    Handle h; Ptr img; Size sz; RegEntryID devices, node; DriverRefNum ref = 0; OSErr err;
    h = Get1Resource('PPC ', 128);
    if (h == NULL) { Lg("!! InstallMe: Get1Resource('PPC ',128) is NULL: nothing installed"); LogFlush(); return; }
    sz = GetHandleSize(h);
    img = NewPtrSys(sz);
    if (img == NULL) { Lg("!! InstallMe: NewPtrSys(%ld) failed: nothing installed", (long)sz); LogFlush(); return; }
    HLock(h); BlockMoveData(*h, img, sz); HUnlock(h);
    (void)HoldMemory(img, sz);                              /* VM: the resident code never pages out */
    if (RegistryCStrEntryLookup(NULL, "Devices", &devices) != noErr) {
        Lg("!! InstallMe: no Devices node: nothing installed"); LogFlush(); DisposePtr(img); return;
    }
    err = RegistryCStrEntryCreate(&devices, "CPUSpeed", &node);
    (void)RegistryEntryIDDispose(&devices);
    if (err != noErr) {
        Lg("!! InstallMe: creating Devices:CPUSpeed: error %d: nothing installed", (int)err);
        LogFlush(); DisposePtr(img); return;
    }
    err = InstallDriverFromMemory(img, (long)sz, "\pCPUSpeedDrvr", &node, 48, 127, &ref);
    Lg("  (InstallMe: InstallDriverFromMemory %d%s, driver %d)", (int)err,
       err == noErr ? ": the resident copy's kInitialize ran above" : ": NOT INSTALLED", (int)ref);
    if (err == noErr) {
        /* The log's time (accRun; the heat brake's sensors until 0.1d3): SystemTask calls an OPEN driver whose DCE has
         * dNeedTime, and not drvrActive, every dCtlDelay ticks (the 1994 ROM's DeskMgr.a: flags AND 0x20A0 must equal
         * 0x2020). The open is the Device Manager's; the two fields are ours to set (classicvirtio's native driver
         * sets dNeedTime the same way). */
        OSErr oe = OpenInstalledDriver(ref, fsRdWrPerm);
        DCtlHandle dce = GetDCtlEntry(ref);
        short fl = 0;
        if (dce != NULL && *dce != NULL) {
            (*dce)->dCtlDelay = kRunTicks;
            (*dce)->dCtlFlags |= dNeedTimeMask;
            fl = (*dce)->dCtlFlags;
        }
        Lg("  (InstallMe: OpenInstalledDriver %d; the DCE %s: flags 0x%04X = %s, %s, %s; dCtlDelay %d ticks: %s)",
           (int)oe, dce ? "found" : "NOT FOUND", (unsigned)(UInt16)fl, (fl & dNeedTimeMask) ? "dNeedTime" : "no dNeedTime",
           (fl & dOpenedMask) ? "dOpened" : "NOT OPENED", (fl & drvrActiveMask) ? "drvrActive" : "not active",
           kRunTicks, (fl & 0x20A0) == 0x2020 ? "SystemTask will call it"
                      : "!! SystemTask will NOT call it: the heat brake's records wait for the panel");
    }
    LogFlush();
}

OSErr DoDriverIO(AddressSpaceID spaceID, IOCommandID cmdID, IOCommandContents contents, IOCommandCode code,
                 IOCommandKind kind)
{
    OSErr err = noErr;
    (void)spaceID;
    switch (code) {
    case kInitializeCommand: CsInstall(); err = noErr; break;   /* always noErr: a failure stands down, never unloads */
    case kOpenCommand: case kCloseCommand:
    case kFinalizeCommand: case kSupersededCommand:
    case kReplaceCommand: case kKillIOCommand:  err = noErr; break;
    case kReadCommand: case kWriteCommand:      err = ioErr; break;
    case kControlCommand:                       /* accRun: SystemTask's driver time, TASK LEVEL (see EXECUTION LEVELS) */
        if (contents.pb != NULL && contents.pb->cntrlParam.csCode == accRun) HeatLog();
        err = noErr;
        break;
    case kStatusCommand:  err = statusErr; break;
    default:              err = paramErr; break;
    }
    if (kind & kImmediateIOCommandKind) return err;
    return (OSErr)IOCommandIsComplete(cmdID, (short)err);
}

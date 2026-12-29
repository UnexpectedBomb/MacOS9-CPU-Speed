/* cpuspeed_shared.h -- what the CPU Speed driver (PowerPC, resident) and its control panel's window (cpuspeed_app.c,
 * a PowerPC application) share.
 * Written 2026-12-19 for run 47; layout 2 (0.1d2, the same day) adds the heat brake's figures after byte 256.
 *
 * The driver puts one CsShared in the system heap (held) and publishes its address as Gestalt selector 'AbCs'. The
 * panel reads it, draws the graph from it, and asks for a mode through panelCall, a routine descriptor for the
 * driver's CsPanelCall, called from the panel through CallUniversalProc at TASK LEVEL ONLY.
 *
 * Both compilers lay the block out alike: every field is naturally aligned and the block is 304 bytes, which the
 * _Static_asserts at the bottom check in both builds (m68k gcc aligns a long to 2, PowerPC gcc to 4; with every
 * offset of a long a multiple of 4 the two agree).
 *
 * Who writes what: the driver writes everything but nothing the panel writes; the panel writes nothing here at
 * all (a mode goes through panelCall, which also saves it). The graph: the driver fills load[i] and speed[i] for
 * i = head % kCsGraphN, then advances head (an eieio between), so a reader that reads head first and then the
 * points up to head - 1 sees each one whole or one second stale.
 */
#ifndef CPUSPEED_SHARED_H
#define CPUSPEED_SHARED_H

#include <MacTypes.h>

#define kCsSelector   0x41624373UL      /* 'AbCs': the Gestalt selector, the file's creator, the NM refCon */
#define kCsLayout     2
#define kCsGraphN     60                /* graph points kept: one a second, so the last minute */
#define kCsLoadNone   0xFFFFU           /* a second, or a sample, with no load figure */
#define kCsHeatN      4                 /* the heat figures kept, by Mac OS X's sensor number 0-3 (cpuspeed_heat.h) */
#define kCsTempNone   (-128)            /* temp[i]: no reading (no sensor, a failed read, the ADT7460's 0x80) */

enum { kCsModeFull = 0, kCsModeHalf = 1, kCsModeAuto = 2, kCsModeCount = 3 };
enum { kCsClkFull = 0, kCsClkHalf = 1, kCsClkUnknown = 2 };
enum { kCsPtFull = 1, kCsPtHalf = 2 };  /* a graph point's speed bits: which clock ran during that second */

enum {                                  /* caps: what start-up found */
    kCsCap7447A  = 0x01,                /* the processor is a 7447A (PVR 0x8003) */
    kCsCapCall   = 0x02,                /* the ROM has MP call 113 (r3s4fdgk or later) */
    kCsCapGpio   = 0x04,                /* cpu-vcore-select found, and mac-io's base agreed two ways */
    kCsCapLoad   = 0x08,                /* the NanoKernel's idle task found: the load figures are live */
    kCsCapSwitch = 0x10                 /* the first three: the speed can be switched */
};
enum {                                  /* flags: the driver's state now */
    kCsFlagSleeping = 0x01,             /* from a sleep demand to its wake: held at full speed */
    kCsFlagHold     = 0x02,             /* a switch failed (the log says why): none is tried for 10 s */
    kCsFlagHeat     = 0x04              /* the heat brake holds the processor at half speed */
};
enum {                                  /* heat: what the heat brake has (layout 2) */
    kCsHeatTable    = 0x01,             /* this Mac's limits are known (until 1.1 a PowerBook5,4's alone) */
    kCsHeatFound    = 0x02,             /* the ADT7460 or ADT7467 is in the tree, with sensors to read (1.2: also one
                                         * that has not answered yet: every pass asks it again) */
    kCsHeatRead     = 0x04,             /* a pass has run (0.1d4: the tick queued one); temp[] says what it read */
    kCsHeatTest     = 0x08,             /* the run-48 brake test's limits are in force (development builds) */
    kCsHeatBusDown  = 0x10              /* the sensors stopped answering: read once a minute until they do */
};
enum {                                  /* panelCall selectors: pascal long CsPanelCall(long sel, long arg) */
    kCsCallOpen    = 1,                 /* the panel opened, arg = kCsOpen* bits: log it; returns noErr */
    kCsCallClose   = 2,                 /* the panel closed: log it and flush */
    kCsCallSetMode = 3,                 /* arg = kCsMode*: run it and save it; returns noErr or paramErr */
    kCsCallMeasure = 4,                 /* measure the clock now: returns MHz x 10, or 0 if not now */
    kCsCallFlush   = 5,                 /* write the pending log lines */
    kCsCallHeatTest = 6                 /* arg 1: the brake test's limits (5 C above the readings now) until a
                                           restart; arg 0: the Mac's own again. Returns noErr, or -1 with no
                                           readings */
};
enum {                                  /* machine (1.1): the Mac, by the device tree's model */
    kCsMacOther  = 0,                   /* any other model, or none (QEMU's PowerMac3,1) */
    kCsMacPB54   = 1,                   /* "PowerBook5,4": the 15-inch PowerBook G4 of 2004 */
    kCsMacPB67   = 2                    /* "PowerBook6,7": the iBook G4, Mid 2005 (12- and 14-inch alike) */
};
enum {                                  /* kCsCallOpen's arg: what the panel is and what its window got, for the log */
    kCsOpenApp       = 0x01,            /* the application control panel (0.1d1's second form), not the cdev */
    kCsOpenColour    = 0x02,            /* its window is a colour port (CGrafPort) */
    kCsOpenOffscreen = 0x04             /* the graph is drawn offscreen (a GWorld) and copied */
};

typedef struct CsShared {
    UInt32          magic;              /*   0 kCsSelector */
    UInt16          layout;             /*   4 kCsLayout */
    UInt16          size;               /*   6 sizeof (CsShared) */
    UInt32          vers;               /*   8 the driver's 'vers' numbers: major, minor, stage, revision */
    UInt32          caps;               /*  12 kCsCap* */
    UInt32          panelCall;          /*  16 a UniversalProcPtr to CsPanelCall; 0 = none */
    volatile UInt32 mode;               /*  20 the mode being run, kCsMode* */
    volatile UInt32 clock;              /*  24 kCsClk* now */
    volatile UInt32 flags;              /*  28 kCsFlag* */
    volatile UInt32 head;               /*  32 graph points written since start-up */
    volatile UInt32 nowLoad;            /*  36 the latest 100 ms sample, per mille, or kCsLoadNone */
    volatile UInt32 avgLoad;            /*  40 Automatic's figure (8 samples and the pins), per mille */
    volatile UInt32 switches;           /*  44 speed changes since start-up */
    volatile UInt32 mhz10;              /*  48 the last clock measurement, MHz x 10; 0 = none yet */
    volatile UInt32 hid1;               /*  52 HID1 as last read by call 113; 0 = never */
    volatile UInt32 gpio;               /*  56 0x100 | the voltage GPIO byte as last read; 0 = never */
    UInt32          machine;            /*  60 kCsMac*, from the device tree's model (1.1's About chose its words by it;
                                           1.2's has one text, and nothing reads it; 1.0 left it 0) */
    UInt32          reserved[3];        /*  64 (layout 1 kept a temperature's place at 60; layout 2's are at 256 on) */
    volatile UInt16 load[kCsGraphN];    /*  76 per mille, one a second, or kCsLoadNone */
    volatile UInt8  speed[kCsGraphN];   /* 196 kCsPt* bits */
    /* layout 2: the heat brake. Since 0.1d4 written by the sensor pass at SECONDARY INTERRUPT LEVEL, and by the
     * brake test's handler there (and once at INIT time, before the tick runs). So a task-level reader such as
     * the panel may be interrupted by a pass and see its figures half written, which the panel's next status
     * redraw (every 20 ticks) puts right. The layout did not change. */
    volatile UInt32 heat;               /* 256 kCsHeat* bits */
    volatile UInt32 heatPasses;         /* 260 sensor passes since start-up: every 5 s from the 100 ms tick (0.1d4;
                                           0.1d2 and 0.1d3 counted OS 9's accRun, which a game holds off) */
    volatile UInt32 heatFails;          /* 264 sensor reads that failed since start-up */
    volatile UInt32 heatGapMax;         /* 268 the longest time between two passes, 100 ms ticks */
    volatile SInt8  temp[kCsHeatN];     /* 272 the last readings, whole degrees C, by sensor number; or kCsTempNone.
                                           1.2: 0 is the chip's own (register 0x26), 1 remote 1 (0x25); before, the
                                           other way round */
    volatile SInt8  tempMax[kCsHeatN];  /* 276 the highest reading since start-up, or kCsTempNone */
    volatile UInt8  limitOn[kCsHeatN];  /* 280 the brake's limit in force (state 0's top): on at this or above */
    volatile UInt8  limitOff[kCsHeatN]; /* 284 its release (state 1's bottom): off at this or below; 0 = no sensor */
    volatile UInt8  state[kCsHeatN];    /* 288 each sensor's state, as Mac OS X counts: 0-3, or 4 above the top band */
    volatile UInt32 heatOnAt;           /* 292 the 100 ms tick's count when the brake last went on (0.1d4; it was
                                           TickCount before); 0 = never */
    UInt32          reserved2[2];       /* 296 */
} CsShared;                             /* 304 */

_Static_assert(sizeof(CsShared) == 304, "CsShared is not 304 bytes");
_Static_assert(__builtin_offsetof(CsShared, mode) == 20, "CsShared.mode moved");
_Static_assert(__builtin_offsetof(CsShared, head) == 32, "CsShared.head moved");
_Static_assert(__builtin_offsetof(CsShared, machine) == 60, "CsShared.machine moved");
_Static_assert(__builtin_offsetof(CsShared, load) == 76, "CsShared.load moved");
_Static_assert(__builtin_offsetof(CsShared, speed) == 196, "CsShared.speed moved");
_Static_assert(__builtin_offsetof(CsShared, heat) == 256, "CsShared.heat moved");
_Static_assert(__builtin_offsetof(CsShared, temp) == 272, "CsShared.temp moved");
_Static_assert(__builtin_offsetof(CsShared, heatOnAt) == 292, "CsShared.heatOnAt moved");

#endif

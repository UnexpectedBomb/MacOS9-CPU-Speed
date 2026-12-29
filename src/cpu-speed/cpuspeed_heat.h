/* cpuspeed_heat.h -- the heat brake's decisions, with no OS call in them, so the driver (cpuspeed_resident.c) and its
 * host test (test/heat_test.c; not in the public repository, because it holds Apple's own functions written again, to
 * compare with) run this same text. Written 2026-12-19 for CPU Speed 0.1d2 and the PowerBook5,4; since 1.2 (2026-12-28)
 * for every laptop whose speed CPU Speed can switch.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * MAC OS X'S RULE, in short: the processor runs at half speed from the moment one temperature sensor reaches its limit
 * until every sensor is back at its second, lower limit or below. Read in Apple's sources (none of their code is here:
 * the rules and the limits are followed, in code of our own):
 *     PowerBook5,4 and 5,5            AppleMacRISC2PE-180.0.12 and 187.0.5: Portable2004_PlatformMonitor.cpp
 *     PowerBook6,4, 6,5, 6,7, 6,8     AppleMacRISC2PE-187.0.5: Portable_PlatformMonitor.cpp
 *     PowerBook5,6 and 5,7            AppleMacRISC4PE-186.3.1: PBG4_DPSCtrlLoop.cpp, IOPlatformStateSensor.cpp, and the
 *                                     limits in project.pbxproj (PBG4_ThermalProfile)
 *     the chip with the sensors       AppleFan-109.2.3 and 110.3.1: AppleADT746x.cpp and IOI2CADT746x.cpp
 *     when a sensor reports           AppleHWSensor-155.0.2: IOHWSensor::updateCurrentValue
 *
 * WHICH REGISTER IS WHICH SENSOR. An ADT7460 or ADT7467 measures three temperatures: its own (register 0x26, "local")
 * and those of two remote diodes (0x25 and 0x27). The limits go by sensor number, and Apple's driver for the chip gives
 * the numbers by place: the first in the chip node's "hwsensor-id" list is the chip's own temperature, the second
 * remote 1, the third remote 2 (callPlatformFunction; "hwsensor-params-version" 1). In every tree seen so far (5,4, 5,6,
 * 6,5, 6,7) they are 0, 1 and 2. The node also has sub-nodes, which number the first two the other way round
 * ("remote1-temp" has sensor-id 0, "local-temp" 1); Mac OS X does not read those on these laptops. The chip's own set
 * points, by register, agree with the lists. In the trees of a PowerBook6,5 and a 6,7 the fan starts at local-tmin 56,
 * remote1-tmin 76 and remote2-tmin 85, each 7 C below that sensor's limit (63, 83, 92); in a PowerBook5,6's local-therm
 * is 81, remote1-therm 80 and remote2-therm 87, each 5 C above it (76, 75, 82). CPU Speed 1.0 and 1.1 went by the
 * sub-nodes, so they had the PowerBook5,4's 76 C and 75 C the wrong way round; 1.2 has them right.
 *
 * A SENSOR'S STATE. Each sensor is in a state, state 0 while it is cool, and each state has a band (low, high). The
 * sensor is told its state's band and reports when it reads at or below the low or at or above the high ("val <=
 * fLowThreshold", "val >= fHighThreshold"), polling at its node's polling period (5 s in the four trees above). Then:
 *   - 5,4 and 5,5: four states (kThermalState0-3). lookupThermalStateFromValue: a sensor stays in its state while low <
 *     reading < high, both strict; otherwise, if the reading is above state 0's low (0), it goes to the first state,
 *     counting from 0, whose band holds the reading, or to kMaxThermalStates (4, "over limit") if none does; a reading
 *     of 0 is state 0 ("safely below the lowest threshold"). handleThermalEvent: the Mac's thermal state is the highest
 *     of its sensors', but it is changed only while that highest one is below kMaxThermalStates. platformActionGrid: any
 *     thermal state above 0 runs actionPower1, half speed.
 *   - 6,x: two states and the same lookup; half speed while any sensor is in state 1; a reading above the second band
 *     (127 and up) is ignored.
 *   - 5,6 and 5,7: four states; each report moves the sensor one state up or down, never past the last; half speed
 *     while any sensor is in state 1 or higher. So only the first limit and its release count, and their rows below
 *     have two bands, like the 6,x's.
 * HeatLookup and HeatPlatform are the first rule. With two bands they give the other two rules' answers as well:
 * test/heat_test.c runs all three, written again from Apple's sources, against them. Reading every 5 s and judging each
 * reading by the rule gives every sensor the state Mac OS X's reports give it, but for what is listed below.
 *   - Before a sleep Mac OS X goes to full speed whatever the heat (the driver's sleep proc does the same).
 *   - A sensor that never reports is never timed out: its state stays.
 *
 * WHAT IS NOT MAC OS X'S HERE:
 *   - The battery's sensor (3) is not read, nor the trackpad's (4) on the 5,6 and 5,7: OS 9's Power Manager has no
 *     call for the battery's temperature, and the reply Linux reads from this PMU for its battery
 *     (PMU_SMART_BATTERY_STATE, 0x6f) has no temperature field (via-pmu.c, read 2026-12-19). Their limits are kept
 *     below for the record. (Mac OS X also halves the speed when the power is weak, such as a small adapter with no
 *     battery. That is not about heat, and is not here.)
 *   - The lid: with it closed, the 6,4 and 6,8 allow sensor 0 59 C instead of 54. The driver does not know where the
 *     lid is, so 54 always counts. On the others the lid changes no limit. When it opens or closes, though, Mac OS X
 *     judges every sensor of a 5,4, 5,5 or 6,x afresh, so one between its two limits counts as cool again; here it
 *     goes on holding half speed until it reaches the lower one.
 *   - After a wake: state 0 for every sensor, and the first reading 5 s later, on every model. Mac OS X does that on
 *     the 5,4 and 5,5 (restoreThermalState); on the 6,x it puts them in state 0 and judges each at once by the last
 *     value it has for it; on the 5,6 and 5,7 the states outlive the sleep. So after a hot sleep those six can start at
 *     half speed where this driver is at full for the first 5 s. From the first reading on, the two differ only for a
 *     sensor that stays between its two limits.
 *   - No reading (0x80, a remote diode open or shorted, or a transfer that failed) and a reading below 0 C, which these
 *     Macs do not have while they run, are no report: that sensor's state stays, and the other two keep working
 *     (HeatStep). Mac OS X tests for neither, and would take a 0x80 for -128 C. Its 6,x ignore such a report, as here.
 *     On its 5,4 and 5,5 it is over limit (readings are unsigned there), which holds the Mac's state, the brake
 *     included, for as long as that sensor stays there; on its 5,6 and 5,7 it counts as cool. A sensor that fails while
 *     it is hot holds the brake on here until it answers again, or until the next wake or restart.
 *   - Whole degrees: Apple's driver also reads the quarter degrees (register 0x77). Without them the brake goes on at
 *     the same moment, and can come off up to 0.75 C warmer.
 *   - A reading above 126 counts as 126 (HeatDecode), so the two-band models take a chip at the top of its scale as
 *     hot. (A 5,4 or 5,5 is over limit there, from 117 on.)
 *   - 5,4 and 5,5, over limit (117 C and up): Mac OS X tells the sensor the band at index 4, one past the end of its
 *     table row (with the lid open, the closed-lid state 0 band, the same as state 0's), and its state stays "over
 *     limit" until a reading leaves that band; while it stays, the Mac's state is held. Here the next reading decides,
 *     by the rule above. And Mac OS X works out the Mac's state again only when the reporting sensor's new state
 *     differs from the Mac's; here every pass does. The two agree exactly while no sensor is over limit. After one has
 *     been, this brake can go on where Mac OS X's stays off, and come off where Mac OS X's stays on (a sensor falling
 *     from 117 to below its first limit in one reading).
 *   - 5,6 and 5,7, from 110 C on: Mac OS X takes a sensor down one state a reading, so when it falls from there to
 *     below its lower limit at once, Mac OS X lets go 5 or 10 s after this brake.
 *   - The run-48 brake test (development builds): HeatTestBands moves state 0's top and state 1's bottom to 5 and 3
 *     degrees above the readings when the test began, so ordinary work can show the brake on the hardware.
 *
 * WHEN THE SENSORS ARE READ (0.1d4, 2026-12-20). Run 48 read them from OS 9's accRun, which SystemTask gives a
 * driver only while an application calls WaitNextEvent: Unreal Tournament held it off for 124.1 s, so the brake could
 * not act during a game. From 0.1d4 the 100 ms tick queues the pass as a secondary interrupt handler every 5 s
 * (HeatDue below decides when), and the pass runs there whatever the application does, as Mac OS X's sensors report
 * whatever its applications do. The rule for the schedule, with no OS call in it so the host test runs it:
 *   - a pass every kHeatEvery ticks, timed from the last one queued;
 *   - none from a sleep demand to its wake, and the first one kHeatEvery after the wake (the hardware has just come
 *     back; the pass itself sees the wake and puts the states back to 0);
 *   - one queued at a time; a pass queued and not run within kHeatStale ticks is given up and counted, so a lost one
 *     cannot stop the brake for good (the project's rule: a guard must not latch).
 */
#ifndef CPUSPEED_HEAT_H
#define CPUSPEED_HEAT_H

#define kHeatIds     6                  /* Mac OS X's kMaxSensorIndex: sensor numbers 0-5 */
#define kHeatStates  4                  /* kThermalState0-3 */
#define kHeatOver    4                  /* kMaxThermalStates: the reading is above the top band */
#define kHeatNoRead  (-128)             /* the ADT7460's 0x80, or a failed transfer: no reading */

typedef struct HeatBand { SInt16 lo, hi; } HeatBand;      /* whole degrees C: the state holds while lo < t < hi */
typedef HeatBand HeatRow[kHeatStates];                    /* one sensor's bands, by state */

/* ---- the limits: a table a model, [sensor number][state]. A row of zeros: no such sensor, or no limit ---- */
#define HEAT4(on, off) { {0, (on)}, {(off), 110}, {108, 115}, {113, 117} }     /* the 5,4's and 5,5's four bands */
#define HEAT2(on, off) { {0, (on)}, {(off), 127}, {0, 0}, {0, 0} }             /* two: cool, and hot */

/* 15-inch, 2004: PowerBook5,4 ("Q16a") */
static const HeatRow kHeatPB54[kHeatIds] = {
    { {0, 76},  {74, 110}, {108, 115}, {113, 117} },      /* 0 CPU/INTREPID BOTTOMSIDE: the chip's own, 0x26 */
    { {0, 75},  {73, 110}, {108, 115}, {113, 117} },      /* 1 CPU BOTTOMSIDE: remote 1, 0x25                */
    { {0, 82},  {80, 110}, {108, 115}, {113, 117} },      /* 2 PWR SUPPLY BOTTOMSIDE: remote 2, 0x27         */
    { {0, 42},  {37, 110}, {108, 115}, {113, 117} },      /* 3 BATTERY (via-pmu): not read under OS 9        */
    { {0, 110}, {68, 110}, {78, 93},   {88, 117} },       /* 4 no such sensor on this Mac                    */
    { {0, 0},   {0, 0},    {0, 0},     {0, 0}    }        /* 5 none: Apple's initializer stops at 4          */
};
/* 17-inch, 2004: PowerBook5,5 ("Q41a") */
static const HeatRow kHeatPB55[kHeatIds] = { HEAT4(68, 66), HEAT4(68, 66), HEAT4(68, 66), HEAT4(50, 45) };
/* 15-inch, early 2005: PowerBook5,6. Sensor 4 is the trackpad's */
static const HeatRow kHeatPB56[kHeatIds] = { HEAT2(76, 74), HEAT2(75, 73), HEAT2(82, 80), HEAT2(42, 37), HEAT2(48, 46) };
/* 17-inch, early 2005: PowerBook5,7. Sensor 4 is the trackpad's */
static const HeatRow kHeatPB57[kHeatIds] = { HEAT2(67, 65), HEAT2(67, 65), HEAT2(67, 65), HEAT2(50, 45), HEAT2(49, 47) };
/* 12-inch, 2004 and 2005: PowerBook6,4 ("Q54A") and 6,8 ("Q54B"), the lid open */
static const HeatRow kHeatPB64[kHeatIds] = { HEAT2(54, 52), HEAT2(79, 75), HEAT2(103, 99), HEAT2(42, 40) };
/* iBook G4, 2004 and mid 2005: PowerBook6,5 ("Q72") and 6,7 ("Q72B") */
static const HeatRow kHeatPB65[kHeatIds] = { HEAT2(63, 62), HEAT2(83, 82), HEAT2(92, 91), HEAT2(73, 68) };

/* A Mac's table by its device tree's "model", or NULL: no limits here for it, so no brake. These eight are the laptops
 * CPU Speed can switch: a 7447A with DFS and a voltage select. */
static const HeatRow *HeatTableFor(const char *model)
{
    static const struct { const char *model; const HeatRow *tab; } kModel[] = {
        { "PowerBook5,4", kHeatPB54 }, { "PowerBook5,5", kHeatPB55 }, { "PowerBook5,6", kHeatPB56 },
        { "PowerBook5,7", kHeatPB57 }, { "PowerBook6,4", kHeatPB64 }, { "PowerBook6,5", kHeatPB65 },
        { "PowerBook6,7", kHeatPB65 }, { "PowerBook6,8", kHeatPB64 }
    };
    unsigned i;
    for (i = 0; i < sizeof kModel / sizeof kModel[0]; i++)
        if (!strcmp(model, kModel[i].model)) return kModel[i].tab;
    return NULL;
}

/* ---- the chip: which register is which sensor, and what its byte means ---- */
#define kHeatRegs 3
static const UInt8 kHeatReg[kHeatRegs] = { 0x26, 0x25, 0x27 };        /* Apple's order: local, remote 1, remote 2 */

/* The k-th string (from 0) of a device-tree list of n bytes, each string ended by a 0 byte, cut to fit out. Returns 1
 * if the list has it, else 0 with out empty. */
static int HeatListPart(const char *list, long n, int k, char *out, int cap)
{
    long i = 0;
    int o = 0;
    out[0] = 0;
    while (k > 0 && i < n) if (list[i++] == 0) k--;
    if (k > 0 || i >= n) return 0;
    for (; i < n && list[i] != 0 && o < cap - 1; i++) out[o++] = (list[i] >= 32 && list[i] < 127) ? list[i] : '?';
    out[o] = 0;
    return 1;
}

/* The sensor number of the k-th register of kHeatReg, by its place in the chip node's "hwsensor-id" list (nid numbers)
 * and the same place's "hwsensor-type". -1: the register is not read: no such place, not a "temperature", or a number
 * with no limit in this Mac's table. */
static long HeatSensorId(const UInt32 *ids, int nid, int k, const char *type, const HeatRow *tab)
{
    if (k < 0 || k >= nid || k >= kHeatRegs || strcmp(type, "temperature") != 0) return -1;
    if (ids[k] >= kHeatIds || tab[ids[k]][0].hi == 0) return -1;
    return (long)ids[k];
}

/* A temperature register's byte in whole degrees C, or kHeatNoRead. The ADT7460 has one format, two's complement, 1 C a
 * bit (0x80: a remote diode open or shorted). The ADT7467 has two, by bit 0 of its register 0x7C: 1, two's complement;
 * 0, "Offset 64", the reading plus 64 (0x00: the diode fault), which is how it powers on (ADT7467 data sheet, Tables 7,
 * 8 and 84). Open Firmware sets the bit and Mac OS X never looks at it again. On the iBook it outlives a sleep under Mac
 * OS 9 (run 34); the other Macs with this chip are not known, so the driver reads it in every pass. */
#define kHeatTop 126                    /* the hottest value returned: below 127, the top of the two-band rows */
static SInt32 HeatDecode(UInt8 raw, int offset64)
{
    SInt32 t;
    if (raw == (offset64 ? 0x00 : 0x80)) return kHeatNoRead;
    t = offset64 ? (SInt32)raw - 64 : (SInt32)(SInt8)raw;
    return t > kHeatTop ? kHeatTop : t;
}

/* ---- the rule ---- */
/* lookupThermalStateFromValue, for one sensor in state cur (0-3, or kHeatOver) reading t whole degrees, 0 or more. */
static UInt32 HeatLookup(const HeatBand b[kHeatStates], UInt32 cur, SInt32 t)
{
    UInt32 i;
    if (cur < kHeatStates && t > b[cur].lo && t < b[cur].hi) return cur;
    if (t > b[0].lo) {
        for (i = 0; i < kHeatStates; i++)
            if (t > b[i].lo && t < b[i].hi) return i;
        return kHeatOver;
    }
    return 0;
}

/* One sensor's new state for reading t. No reading (kHeatNoRead), or one below 0 C, changes nothing: no report. */
static UInt32 HeatStep(const HeatBand b[kHeatStates], UInt32 cur, SInt32 t)
{
    if (t < 0) return cur;
    return HeatLookup(b, cur, t);
}

/* handleThermalEvent's platform state: the highest state of the n sensors, unless that is kHeatOver, when the Mac's
 * state stays prev. */
static UInt32 HeatPlatform(const UInt32 *state, int n, UInt32 prev)
{
    UInt32 m = 0;
    int i;
    for (i = 0; i < n; i++) if (state[i] > m) m = state[i];
    return m < kHeatStates ? m : prev;
}

/* The brake test's bands: the Mac's own, with state 0's top at t0 + 5 and state 1's bottom at t0 + 3, when that is
 * below the Mac's own limit; otherwise the Mac's own unchanged. Returns 1 if it lowered them. */
static int HeatTestBands(HeatBand out[kHeatStates], const HeatBand own[kHeatStates], SInt32 t0)
{
    int i;
    for (i = 0; i < kHeatStates; i++) out[i] = own[i];
    if (t0 == kHeatNoRead || t0 + 5 >= own[0].hi || t0 + 3 <= 0) return 0;
    out[0].hi = (SInt16)(t0 + 5);
    out[1].lo = (SInt16)(t0 + 3);
    return 1;
}

/* ---- when the pass runs (0.1d4): see WHEN THE SENSORS ARE READ above ---- */
#define kHeatEvery  50UL                /* 100 ms ticks between passes: 5 s, the tree's polling-period */
#define kHeatStale  50UL                /* a pass queued this long ago and not run is given up */

typedef struct HeatSched {
    UInt32 qTick;                       /* the tick the last pass was queued at, or the last wake's */
    UInt32 wakes;                       /* the wakes this schedule has seen */
    UInt32 stale;                       /* passes given up: queued, and not run within kHeatStale */
} HeatSched;

/* Called by every tick, at now (100 ms ticks), with the wakes so far, whether a sleep demand holds, and the queued
 * flag the pass clears when it has run. Returns 1 when a pass is to be queued now: *queued is then already set, and
 * the caller clears it again if the queue call fails. */
static int HeatDue(HeatSched *s, UInt32 now, UInt32 wakes, int sleeping, volatile UInt32 *queued)
{
    if (wakes != s->wakes) { s->wakes = wakes; s->qTick = now; }  /* a wake: the first pass kHeatEvery after it */
    if (sleeping) return 0;
    if (*queued) {
        if (now - s->qTick < kHeatStale) return 0;
        *queued = 0;                                                /* never ran: given up, counted */
        s->stale++;
    }
    if (now - s->qTick < kHeatEvery) return 0;
    s->qTick = now;
    *queued = 1;
    return 1;
}

/* The controller is in use when a pass comes (1.2): the pass has interrupted another program's transfer half way,
 * which can happen with virtual memory on, when the CPU Temperature Monitor reads at task level. The pass then leaves
 * the controller alone, and the sensors to the next pass. But not for ever: from the fourth in a row on it goes ahead,
 * and the transfer itself waits for the controller (117 ms at most) and reports it. *run is the passes given up in a
 * row. Returns 1 to give this pass up. */
#define kHeatBusyMax 3
static int HeatYield(int busy, UInt32 *run)
{
    if (!busy) { *run = 0; return 0; }
    if (*run >= kHeatBusyMax) return 0;
    (*run)++;
    return 1;
}

/* ---- accRun's gaps (0.1d4; the log's task-level time, HeatLog) ----
 * accRun stops while an application keeps the Mac from SystemTask (a game: run 48's 124 s) and while the Mac sleeps.
 * A gap with a wake in it is the sleep's, not an application's: its line says so, and neither the longest gap nor the
 * count of long gaps takes it (QEMU's first 0.1d4 run logged a 16 s sleep as "a game, say"). gap is in 100 ms ticks.
 * Returns what the log line says: kGapNone, no line (under 15 s); kGapApp, an application's gap; kGapSleep, a sleep's. */
#define kHeatGapLong 150UL              /* a gap of 15 s between passes (or accRuns) is counted */
enum { kGapNone = 0, kGapApp = 1, kGapSleep = 2 };
static int HeatRunGap(UInt32 gap, int slept, UInt32 *gapMax, UInt32 *gapsLong)
{
    if (slept) return gap >= kHeatGapLong ? kGapSleep : kGapNone;
    if (gap > *gapMax) *gapMax = gap;
    if (gap < kHeatGapLong) return kGapNone;
    (*gapsLong)++;
    return kGapApp;
}

/* Three readings in one word for a log record: each as a signed byte (kHeatNoRead is 0x80), the count in the low byte. */
static UInt32 HeatPack3(const SInt32 *t, int n)
{
    UInt32 w = (UInt32)(n & 0xFF);
    int i;
    for (i = 0; i < 3; i++) w |= (UInt32)(UInt8)(i < n ? (SInt8)t[i] : (SInt8)kHeatNoRead) << (24 - 8 * i);
    return w;
}
static SInt32 HeatUnpack(UInt32 w, int i) { return (SInt32)(SInt8)(UInt8)(w >> (24 - 8 * i)); }

#endif

/* cpuspeed_heat.h -- the heat brake's decisions, with no OS call in them, so the driver (cpuspeed_resident.c) and its
 * host test (test/heat_test.c; not in the public repository, because it holds Apple's own functions written again, to
 * compare with) run this same text. Written 2026-12-19 for CPU Speed 0.1d2.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * TIGER'S THERMAL VETO, read 2026-12-19 in Apple's AppleMacRISC2PE-180.0.12 (Portable2004_PlatformMonitor.cpp, the
 * PowerBook5,4 table "Q16a"; IOPlatformMonitor.h for TEMP_SENSOR_FMT). None of its code is here: the rules below and
 * the limits in the table are followed, in code of our own:
 *   - Each temperature sensor is matched by its device-tree "sensor-id" (0-5). It is in one of four states, each a
 *     band (low, high) of whole degrees (TEMP_SENSOR_FMT(x) is x << 16). The sensor is told its state's band and
 *     reports when a reading is at or below the low or at or above the high (IOHWSensor::updateCurrentValue,
 *     AppleHWSensor-155.0.2: "val <= fLowThreshold", "val >= fHighThreshold"), polling at its node's
 *     "polling-period" in seconds (5 on this Mac). lookupThermalStateFromValue then: a sensor stays in its state
 *     while low < reading < high, both strict; otherwise, if the reading is above state 0's low (0), it goes to
 *     the first state, counting from 0, whose band holds the reading, or to kMaxThermalStates (4, "over limit") if
 *     none does; a reading of 0 is state 0 ("safely below the lowest threshold"). Readings are unsigned
 *     (ThermalValue is a UInt32), so a negative one compares above every band: over limit. Reading every 5 s and
 *     judging each reading by this rule gives every sensor the state Tiger's reports give it.
 *   - handleThermalEvent: the Mac's thermal state is the highest state of its sensors, but it is changed only while
 *     that highest state is below kMaxThermalStates: a sensor over the top band leaves the Mac's state as it was.
 *   - platformActionGrid: any thermal state above 0 runs actionPower1, the processor at half speed; full speed needs
 *     thermal state 0 (and Tiger's power state 0, a separate rule that is not a heat rule and is not here).
 *   - Before a sleep, actionFullPower: full speed whatever the heat (the driver's sleep proc already does this).
 *     restoreThermalState, after a wake: the Mac's state and every sensor's back to 0, with state 0's thresholds.
 *   - A sensor that never reports is never timed out: its state stays.
 * For the PowerBook5,4 the clamshell-open and clamshell-closed tables are the same, so the lid plays no part. In
 * practice: half speed from 76 C at the CPU/INTREPID sensor, and full speed again at 74 C or below.
 *
 * WHAT IS NOT TIGER'S HERE:
 *   - Sensor 3, "BATTERY" (a node under via-pmu), is not read: OS 9's Power Manager has no call for the battery's
 *     temperature, and the reply Linux reads from this PMU for its battery (PMU_SMART_BATTERY_STATE, 0x6f) has no
 *     temperature field (via-pmu.c, read 2026-12-19). Its row is kept below for the record.
 *   - A reading of -128 (the ADT7460's 0x80: a remote diode open or shorted, "no reading at all" in CPU Temp's
 *     words) is treated as no report, so it changes nothing. Tiger's ADT7460 reader is not in AppleHWSensor-155.0.2
 *     (its temperature readers there are the AD741x's), so what Tiger makes of 0x80 is not known. Read as a
 *     temperature it would be negative, so over limit, and one sensor stuck there would hold the Mac's state where
 *     it was, the brake included, for good; here the other two sensors keep working.
 *   - Whole degrees: the ADT7460's value registers. Its quarter-degree bits (register 0x77) are not read, so the
 *     brake can come off up to 0.75 C warmer than Tiger's would, if Tiger's reader reads them (not known).
 *   - After a sensor has been over limit, Tiger tells it the band at index 4, one past the end of its table row
 *     (the closed-lid state 0 band, for the PowerBook5,4 the same as state 0's), and its state stays "over limit"
 *     until a reading leaves that band; while it stays, the Mac's state is held. Here the next reading decides, by
 *     the rule above. And Tiger recomputes the Mac's state only when the reporting sensor's new state differs from
 *     the Mac's; here every pass does. The two agree exactly while no sensor is over limit (test/heat_test.c runs
 *     both on 200,000 passes); after one has been, this brake can go on where Tiger's would stay off.
 *   - The run-48 brake test (development builds): HeatTestBands moves state 0's top and state 1's bottom to 5 and 3
 *     degrees above the readings when the test began, so ordinary work can show the brake on the hardware.
 *
 * WHEN THE SENSORS ARE READ (0.1d4, 2026-12-20). Run 48 read them from OS 9's accRun, which SystemTask gives a
 * driver only while an application calls WaitNextEvent: Unreal Tournament held it off for 124.1 s, so the brake could
 * not act during a game. From 0.1d4 the 100 ms tick queues the pass as a secondary interrupt handler every 5 s
 * (HeatDue below decides when), and the pass runs there whatever the application does, as Tiger's sensors report
 * whatever its applications do. The rule for the schedule, with no OS call in it so the host test runs it:
 *   - a pass every kHeatEvery ticks, timed from the last one queued;
 *   - none from a sleep demand to its wake, and the first one kHeatEvery after the wake (the hardware has just come
 *     back; Tiger's restoreThermalState resets the states, and the pass itself sees the wake);
 *   - one queued at a time; a pass queued and not run within kHeatStale ticks is given up and counted, so a lost one
 *     cannot stop the brake for good (the project's rule: a guard must not latch).
 */
#ifndef CPUSPEED_HEAT_H
#define CPUSPEED_HEAT_H

#define kHeatIds     6                  /* Tiger's kMaxSensorIndex: sensor-ids 0-5 */
#define kHeatStates  4                  /* kThermalState0-3 */
#define kHeatOver    4                  /* kMaxThermalStates: the reading is above the top band */
#define kHeatNoRead  (-128)             /* the ADT7460's 0x80, or a failed transfer: no reading */

typedef struct HeatBand { SInt16 lo, hi; } HeatBand;      /* whole degrees C: the state holds while lo < t < hi */

/* The PowerBook5,4's table, [sensor-id][state], clamshell open (closed is the same). */
static const HeatBand kHeatPB54[kHeatIds][kHeatStates] = {
    { {0, 76},  {74, 110}, {108, 115}, {113, 117} },      /* 0 CPU/INTREPID BOTTOMSIDE: the ADT7460's remote 1, 0x25 */
    { {0, 75},  {73, 110}, {108, 115}, {113, 117} },      /* 1 CPU BOTTOMSIDE: the ADT7460's own, 0x26               */
    { {0, 82},  {80, 110}, {108, 115}, {113, 117} },      /* 2 PWR SUPPLY BOTTOMSIDE: the ADT7460's remote 2, 0x27   */
    { {0, 42},  {37, 110}, {108, 115}, {113, 117} },      /* 3 BATTERY (via-pmu): not read under OS 9               */
    { {0, 110}, {68, 110}, {78, 93},   {88, 117} },       /* 4 no such sensor on this Mac                           */
    { {0, 0},   {0, 0},    {0, 0},     {0, 0}    }        /* 5 none: Tiger's initialiser stops at 4                 */
};

/* lookupThermalStateFromValue, for one sensor in state cur (0-3, or kHeatOver) reading t whole degrees. */
static UInt32 HeatLookup(const HeatBand b[kHeatStates], UInt32 cur, SInt32 t)
{
    UInt32 i;
    if (t < 0) return kHeatOver;                          /* Tiger's readings are unsigned: above every band */
    if (cur < kHeatStates && t > b[cur].lo && t < b[cur].hi) return cur;
    if (t > b[0].lo) {
        for (i = 0; i < kHeatStates; i++)
            if (t > b[i].lo && t < b[i].hi) return i;
        return kHeatOver;
    }
    return 0;
}

/* One sensor's new state for reading t: kHeatNoRead changes nothing (Tiger: no report, no change). */
static UInt32 HeatStep(const HeatBand b[kHeatStates], UInt32 cur, SInt32 t)
{
    if (t == kHeatNoRead) return cur;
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

/* The brake test's bands: Tiger's, with state 0's top at t0 + 5 and state 1's bottom at t0 + 3 (Tiger's own gap of
 * two degrees), when that is below Tiger's own limit; otherwise Tiger's unchanged. Returns 1 if it lowered them. */
static int HeatTestBands(HeatBand out[kHeatStates], const HeatBand tiger[kHeatStates], SInt32 t0)
{
    int i;
    for (i = 0; i < kHeatStates; i++) out[i] = tiger[i];
    if (t0 == kHeatNoRead || t0 + 5 >= tiger[0].hi || t0 + 3 <= 0) return 0;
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

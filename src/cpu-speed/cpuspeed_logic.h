/* cpuspeed_logic.h -- the CPU Speed driver's decisions, with no OS call in them: Automatic's rule, the speed switch
 * and its order, and the interrupt-safe event ring. Written 2026-12-19 for run 47.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The includer supplies the hardware, so the same code runs in the driver (cpuspeed_resident.c) and against a
 * model of the hardware on the Mac that builds it (test/logic_test.c; not in the public repository, because it holds
 * Apple's own function written again, to compare with):
 *     static void   HwTb(UInt32 *hi, UInt32 *lo);           the timebase
 *     static UInt8  HwGpioRd(void);                          the core voltage's GPIO byte (cpu-vcore-select)
 *     static void   HwGpioWr(UInt8 v);                       write it and push it out
 *     static long   HwDfs(UInt32 op, UInt32 *hid1);          MP call 113 (cpuspeed_nk.h's NKDfs)
 *     CS_PREEMPT(n)                                          empty in the driver; the test runs a tick there
 *     CS_SYNC()                                              eieio in the driver
 *
 * AUTOMATIC: Mac OS X's rule, DynamicPowerStep 1.4.0 (DynamicPowerStep.c, UpdateDynamicLoad; the 1.4.0 tag and the
 * main branch agree), read 2026-12-19 from github.com/apple-oss-distributions/DynamicPowerStep:
 *     every 0.1 s a load sample (busy ticks over all ticks); the last 8 kept (kNumSamples);
 *     a sample >= 0.70 (kPinThreshold) adds one to gPinsInRow, any other sample halves it (integer division);
 *     average = (the 8 samples + gPinsInRow) / (8 + gPinsInRow);
 *     full speed if average >= 0.50 (kSwitchThreshold), else reduced; one threshold both ways; a request only when
 *     the answer changes. (Both thresholds are divided by the processor count: one here.)
 *   Here a sample is the share of the 100 ms the NanoKernel's idle task did NOT get, in per mille, and the
 *   arithmetic is in integers: (sum + 1000 * pins) / (8 + pins) >= 500 exactly when the real-number average is
 *   >= 0.5, since 500 is a whole number. test/logic_test.c checks the two against each other. Apple keeps
 *   gPinsInRow in a long with no limit; here it stops at 1,000,000 (27.8 hours of unbroken load) so the sum stays
 *   inside 32 bits, which changes nothing a test can see until then.
 *
 * THE SWITCH, in the order OS X and Linux use:
 *     up:   voltage high (GPIO 0x05), then at least waitTb (1 ms, Linux's and Apple's Open Firmware words; OS X
 *           waits 200 us), the pin read back high, then DFS cleared by call 113 and HID1 read back clear;
 *     down: DFS set by call 113 and read back set, settleTb (100 us, Linux's udelay(100)), then voltage low (0x04).
 *   So the clock is never full while the voltage select is low. Every step that the hardware can refuse is read
 *   back; a refusal stops the switch where the processor is safe (half clock, or full clock on high voltage),
 *   records a fault, and holds off any new switch for kHoldTicks.
 *   The up switch waits for its voltage in a one-shot Time Manager task, so the 100 ms tick never spins 1 ms.
 *
 * WHO CALLS WHAT, and why the order is safe without masking interrupts:
 *   - the 100 ms tick and the up switch's one-shot are Time Manager tasks: at interrupt level they never interrupt each
 *     other. With virtual memory on, OS 9 can put one off to task level, and there the other can interrupt it; since
 *     1.2 the one inside then leaves the switch alone (SwEnter);
 *   - the sleep proc may be interrupted by either, never the other way round: a sleep begins at task level (the log gives
 *     the level with each message). A demand inside a down switch could end in that switch's low select at full clock;
 *   - SwFullNow (the sleep proc) is called only after the caller has set its "sleeping" flag, so a tick that runs
 *     inside it can only ask for full speed: it can raise the voltage again or finish an up switch, never lower it.
 *   test/logic_test.c runs a tick at every CS_PREEMPT point, and one task inside the other at every access to the
 *   hardware, and checks, at every hardware write, that the clock is never full unless the voltage select has been high
 *   for waitTb.
 */
#ifndef CPUSPEED_LOGIC_H
#define CPUSPEED_LOGIC_H

#include "cpuspeed_nk.h"
#include "cpuspeed_shared.h"

static void   HwTb(UInt32 *hi, UInt32 *lo);
static UInt8  HwGpioRd(void);
static void   HwGpioWr(UInt8 v);
static long   HwDfs(UInt32 op, UInt32 *hid1);

#define kGpioLevel  0x01            /* the level written (keylargo.h KEYLARGO_GPIO_OUTOUT_DATA) */
#define kGpioPin    0x02            /* the pin's level, read (KEYLARGO_GPIO_INPUT_DATA) */
#define kGpioOE     0x04            /* output enabled (KEYLARGO_GPIO_OUTPUT_ENABLE) */
#define kVoltHigh   0x05            /* output enabled, level 1: set-dfs-high, Linux, OS X */
#define kVoltLow    0x04            /* output enabled, level 0: set-dfs-low, Linux, OS X */

#define kPinPm      700UL           /* kPinThreshold */
#define kSwitchPm   500UL           /* kSwitchThreshold */
#define kPinsCap    1000000UL
#define kHoldTicks  100UL           /* after a fault: 10 s of 100 ms ticks */
#define kBusyTicks  600UL           /* a step takes less than 1 ms: one still open after a minute was never ended */

/* ---------------------------------------------------------------------------------------- the event ring ---- */
/* One producer per ring (the Time Manager tasks share one, the sleep proc has its own, and since 0.1d4 the heat
 * pass's secondary interrupt handler its own), one consumer at task
 * level: the producer fills a slot, syncs, then moves head; the consumer copies slots up to head and then moves
 * tail. Full: the record is counted in drops and lost. */
enum {
    kEvUpStart = 1,     /* a: the target's source (kSrc*); b: GPIO after the write; c: Automatic's average */
    kEvUpDone,          /* b: HID1 after; c: timebase ticks the voltage had been high */
    kEvDown,            /* a: kSrc*; b: HID1 after the DFS set; c: GPIO after the voltage write */
    kEvFault,           /* a: kFlt*; b, c: what was read */
    kEvSleepMsg,        /* a: the sleep queue message; b (1.2): CurrentExecutionLevel + 1 where it came */
    kEvSleepFull,       /* a: 1 = it had been at half speed; b: HID1 after; c: GPIO after */
    kEvWake,            /* b: HID1 at the wake; c: GPIO at the wake */
    kEvMismatch,        /* a: the clock the driver thought; b: HID1; c: GPIO */
    kEvMode,            /* a: the new mode; b: the old mode */
    kEvStuck,           /* b: ticks since the sleep demand: no wake message came */
    kEvVoltFix,         /* b: HID1 (full clock); c: GPIO read low: the voltage was raised at once */
    /* 0.1d4: the heat brake. The pass's records, made at secondary interrupt level, go in a ring of their own */
    kEvHeatPass1,       /* the first pass: b: the 100 ms tick; c: CurrentExecutionLevel + 1 where it ran */
    kEvHeatState,       /* a: (sensor << 8) | new state; b: old state | its new band's lo << 8 | hi << 16; c: reading */
    kEvHeatBrake,       /* a: 1 on, 0 off, 2 the Mac's state moved and the brake stays; b: the Mac's thermal state;
                           c: the readings, HeatPack3 (a = 2: the state before) */
    kEvHeatFail,        /* a: the sensor; b: the transfer's KWR_* (KWR_ACK: it read 0x80); c: its failures so far */
    kEvHeatBus,         /* a: 1 = no sensor answered 3 passes in a row (a try a minute from now on); 0 = again */
    kEvHeatWake,        /* the first pass after a wake put the sensors back in state 0; a: the Mac's state before */
    /* ... and two from the tick (its ring, gRt) */
    kEvHeatQErr,        /* b: QueueSecondaryInterruptHandler's error; c: refusals so far */
    kEvHeatStale,       /* b: passes given up so far: queued and not run within 5 s */
    /* 1.2: three more of the pass's (gRh) */
    kEvHeatBusy,        /* the controller was in use, so the pass left it alone; b: such passes so far */
    kEvHeatFormat,      /* the ADT7467's register 0x7C changed; a: 1 = Offset 64 now, 0 = two's complement; b: the
                           register now; c: before */
    kEvHeatChip         /* the chip's device ID; a: 0 = told now, but not at start-up, 1 = another than before; b: the
                           ID; c: the one before */
};
enum { kSrcMode = 1, kSrcAuto = 2, kSrcSleep = 3, kSrcStart = 4, kSrcHeat = 5 /* the heat brake (0.1d2) */ };
enum { kFltGpioUp = 1, kFltPinUp, kFltDfsUp, kFltDfsDown, kFltPinDown, kFltSleepPin, kFltSleepDfs };

typedef struct CsEvent { UInt32 tbHi, tbLo; UInt16 kind, a; UInt32 b, c; } CsEvent;     /* 20 bytes */
#define kCsRingN 128
typedef struct CsRing { CsEvent e[kCsRingN]; volatile UInt32 head, tail, drops; } CsRing;

static void RingPut(CsRing *r, UInt16 kind, UInt16 a, UInt32 b, UInt32 c)
{
    UInt32 h = r->head;
    CsEvent *e;
    if (h - r->tail >= kCsRingN) { r->drops++; return; }
    e = &r->e[h % kCsRingN];
    HwTb(&e->tbHi, &e->tbLo);
    e->kind = kind; e->a = a; e->b = b; e->c = c;
    CS_SYNC();
    r->head = h + 1;
}
static UInt32 RingCount(const CsRing *r) { return r->head - r->tail; }

/* ------------------------------------------------------------------------------------ Automatic's rule ---- */
typedef struct CsPolicy { UInt16 s[8]; UInt32 pins; } CsPolicy;

static void PolicyReset(CsPolicy *p)
{
    int i;
    for (i = 0; i < 8; i++) p->s[i] = 0;
    p->pins = 0;
}

/* One 100 ms sample, per mille. Returns the average with the pins, per mille. */
static UInt32 PolicyStep(CsPolicy *p, UInt32 load)
{
    UInt32 sum = 0;
    int i;
    if (load > 1000) load = 1000;
    for (i = 7; i > 0; i--) p->s[i] = p->s[i - 1];
    p->s[0] = (UInt16)load;
    if (load >= kPinPm) { if (p->pins < kPinsCap) p->pins++; }
    else p->pins /= 2;
    for (i = 0; i < 8; i++) sum += p->s[i];
    sum += 1000UL * p->pins;
    return sum / (8UL + p->pins);
}

static UInt32 PolicyWantsFull(UInt32 avg) { return avg >= kSwitchPm; }

/* ------------------------------------------------------------------------------------------ the switch ---- */
enum { kSwIdle = 0, kSwUpWait = 1 };
typedef struct CsSwitch {
    UInt32 state;           /* kSwIdle, or kSwUpWait: the voltage is up and DFS still set */
    UInt32 clock;           /* kCsClkFull or kCsClkHalf: what the driver last set or read */
    UInt32 t0;              /* the timebase's low word when the voltage went up */
    UInt32 waitTb;          /* the voltage's settling time before DFS is cleared: 1 ms of timebase */
    UInt32 settleTb;        /* DFS's settling time before the voltage drops: 100 us */
    UInt32 holdUntil;       /* tick count before which no switch starts (after a fault) */
    UInt32 held;            /* 1 while a hold is on */
    UInt32 switches, faults;
    UInt16 src;             /* who asked for the switch in progress (kSrc*) */
    UInt16 pad;
    volatile UInt32 busy;   /* 1 while a task makes a step or a look (SwEnter) ... */
    volatile UInt32 busyAt; /* ... which it began at this tick count: written before busy */
} CsSwitch;

static UInt32 TbLo(void) { UInt32 h, l; HwTb(&h, &l); return l; }

static void SwSpin(UInt32 ticks)
{
    UInt32 t = TbLo();
    while (TbLo() - t < ticks) { }
}

static void SwFault(CsSwitch *sw, CsRing *r, UInt16 which, UInt32 b, UInt32 c, UInt32 tick)
{
    sw->faults++;
    sw->held = 1;
    sw->holdUntil = tick + kHoldTicks;
    RingPut(r, kEvFault, which, b, c);
}

/* 1.2: one task at a time. With virtual memory on, one Time Manager task can come inside the other (WHO CALLS WHAT). The
 * one inside then leaves the switch alone, and the next tick does what it would have done. Without this, a down switch
 * held up long enough for the others to make a whole up switch inside it would go on to lower the select at full clock
 * (seen in test/logic_test.c, 7, and nowhere else). A step that is never ended keeps the others away for kBusyTicks, not
 * for good. That is a minute and not a second, because a step that is taken over and then goes on after all has the same
 * fault. Meanwhile the speed stays as that step left it, at half clock or on a high select; only a sleep does not wait
 * (SwFullNow), nor the look after a wake (CsSleepProc). Returns 1 if the switch is the caller's, who ends with SwLeave. */
static int SwEnter(CsSwitch *sw, UInt32 tick)
{
    if (sw->busy && tick - sw->busyAt < kBusyTicks) return 0;
    sw->busyAt = tick;                                      /* first: no task may see busy with an old time */
    sw->busy = 1;
    CS_SYNC();
    return 1;
}
static void SwLeave(CsSwitch *sw)
{
    CS_SYNC();
    sw->busy = 0;
}

/* SwStep's own work, the switch being the caller's. */
static int SwStepIn(CsSwitch *sw, CsRing *r, UInt32 target, UInt16 src, UInt32 avg, UInt32 tick)
{
    UInt32 hid1 = 0, g, t;
    long st;
    if (sw->state == kSwUpWait) {
        t = TbLo() - sw->t0;
        if (t < sw->waitTb) return 1;
        g = HwGpioRd();
        if (!(g & kGpioPin)) {                              /* the select line never rose: stay at half speed */
            sw->state = kSwIdle;
            SwFault(sw, r, kFltPinUp, g, t, tick);
            return 0;
        }
        st = HwDfs(kNKDFSFull, &hid1);
        if (st != 0 || (hid1 & kHID1_DFS)) {               /* still half: safe at either voltage */
            sw->state = kSwIdle;
            SwFault(sw, r, kFltDfsUp, (UInt32)st, hid1, tick);
            return 0;
        }
        sw->clock = kCsClkFull;
        sw->state = kSwIdle;
        sw->switches++;
        RingPut(r, kEvUpDone, sw->src, hid1, t);
        return 0;
    }
    if (target == sw->clock || target > kCsClkHalf) return 0;
    if (sw->held) {
        if ((SInt32)(tick - sw->holdUntil) < 0) return 0;
        sw->held = 0;
    }
    if (target == kCsClkFull) {
        HwGpioWr(kVoltHigh);
        g = HwGpioRd();
        if ((g & (kGpioOE | kGpioLevel)) != (kGpioOE | kGpioLevel)) {   /* the write did not take: stay at half */
            SwFault(sw, r, kFltGpioUp, g, 0, tick);
            return 0;
        }
        sw->t0 = TbLo();
        sw->state = kSwUpWait;
        sw->src = src;
        RingPut(r, kEvUpStart, src, g, avg);
        return 1;
    }
    /* down: the divider first; the voltage drops only once HID1 reads back half */
    st = HwDfs(kNKDFSHalf, &hid1);
    if (st != 0 || !(hid1 & kHID1_DFS)) {
        SwFault(sw, r, kFltDfsDown, (UInt32)st, hid1, tick);   /* still full: the voltage stays high */
        return 0;
    }
    sw->clock = kCsClkHalf;
    SwSpin(sw->settleTb);
    HwGpioWr(kVoltLow);
    sw->switches++;
    g = HwGpioRd();
    if (g & kGpioPin) RingPut(r, kEvFault, kFltPinDown, g, hid1);   /* half clock either way: only noted */
    RingPut(r, kEvDown, src, hid1, g);
    return 0;
}

/* One step toward target (kCsClkFull or kCsClkHalf), from the 100 ms tick (tick = its count) or the one-shot.
 * Returns 1 when an up switch is waiting for its voltage: call again after waitTb. avg goes into the log only. */
static int SwStep(CsSwitch *sw, CsRing *r, UInt32 target, UInt16 src, UInt32 avg, UInt32 tick)
{
    int again;
    if (!SwEnter(sw, tick)) return 0;
    again = SwStepIn(sw, r, target, src, avg, tick);
    SwLeave(sw);
    return again;
}

/* Full speed now, synchronously: the sleep proc, AFTER its caller has set the sleeping flag (so any tick that runs
 * in here asks for full speed too). Returns 1 if the processor is at full speed on a high voltage select when it
 * returns, 0 if not (a fault was recorded: the select never read high, or DFS did not clear). */
static int SwFullNow(CsSwitch *sw, CsRing *r)
{
    UInt32 hid1 = 0, g;
    long st;
    int wasHalf;
    st = HwDfs(kNKDFSRead, &hid1);
    g = HwGpioRd();
    if (st == 0 && !(hid1 & kHID1_DFS) && (g & kGpioPin)) {     /* already full on a high select */
        sw->clock = kCsClkFull;
        sw->state = kSwIdle;
        RingPut(r, kEvSleepFull, 0, hid1, g);
        return 1;
    }
    wasHalf = (st == 0 && (hid1 & kHID1_DFS)) ? 1 : 0;
    CS_PREEMPT(2);
    HwGpioWr(kVoltHigh);
    CS_PREEMPT(3);
    SwSpin(sw->waitTb);
    CS_PREEMPT(4);
    g = HwGpioRd();
    if (!(g & kGpioPin)) {                                          /* never full on a low select */
        RingPut(r, kEvFault, kFltSleepPin, g, hid1);
        return 0;
    }
    st = HwDfs(kNKDFSFull, &hid1);
    CS_PREEMPT(5);
    if (st != 0 || (hid1 & kHID1_DFS)) {
        RingPut(r, kEvFault, kFltSleepDfs, (UInt32)st, hid1);
        return 0;
    }
    sw->clock = kCsClkFull;
    sw->state = kSwIdle;
    RingPut(r, kEvSleepFull, (UInt16)wasHalf, hid1, g);
    return 1;
}

/* Read the hardware back and believe it (the tick, once a second, not while sleeping; the sleep proc at a wake).
 * Full clock on a low voltage select is the one state that must never last: the select goes high at once. tick as in
 * SwStep. */
static void SwVerify(CsSwitch *sw, CsRing *r, UInt32 tick)
{
    UInt32 hid1 = 0, g, actual;
    if (sw->state != kSwIdle || !SwEnter(sw, tick)) return;
    if (HwDfs(kNKDFSRead, &hid1) == 0) {
        g = HwGpioRd();
        actual = (hid1 & kHID1_DFS) ? kCsClkHalf : kCsClkFull;
        if (actual == kCsClkFull && !(g & kGpioPin)) {
            HwGpioWr(kVoltHigh);
            RingPut(r, kEvVoltFix, 0, hid1, g);
        }
        if (actual != sw->clock) {
            RingPut(r, kEvMismatch, (UInt16)sw->clock, hid1, g);
            sw->clock = actual;
        }
    }
    SwLeave(sw);
}

#endif

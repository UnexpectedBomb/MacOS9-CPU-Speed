/* cpuspeed_nk.h -- the NanoKernel calls the CPU Speed control panel makes, by `sc` with the call number in r0, the
 * way MPLibrary's own glue makes every MP call (li r0,N; sc; blr). Shared by the panel's resident driver and a
 * QEMU test program.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * MP CALL 113, the 7447A's DFS bit. Not in Apple's NanoKernel: only a Mac OS ROM built with `--dfscall` has it
 * (the ROM builder in the repository MacOS9-G4-Laptop-ROMs holds the 26 instructions and their listing):
 *     in:   r3 = op: 0 read, 1 full speed (HID1 DFS bit clear), 2 half speed (DFS bit set); r4 = 'DFS!'
 *     out:  r3 = 0:   r4 = HID1, read back after the write
 *           r3 = -50: a bad op (unsigned, so above 2); r4 = PVR
 *           r3 = -2:  the CPU is not a 7447A (PVR upper half is not 0x8003); r4 = PVR; nothing written
 *           r3 = -4:  unimpErr: no such call. Every older ROM has MPCallBad in this slot, so this is how the
 *                     panel knows the ROM lacks the call. r4 comes back as it went in.
 *   It writes HID1 with Linux's low_choose_7447a_dfs sequence (sync; mtspr; isync; sync), with external interrupts
 *   off, as all kernel code runs. It never touches the core voltage: that is the caller's GPIO, which must be HIGH
 *   (0x05) for at least 1 ms before op 1, and may go LOW (0x04) only after op 2 (Linux's dfs_set_cpu_speed).
 *
 * MP CALL 60, the kernel half of MPExtractTaskState (ELN NanoKernel/NKTasks.s, MPCall_60), kind 5
 * (kMPTaskStateTaskInfo). MPLibrary fills an MPTaskInfo by calling it once per 16-byte group of fields:
 *     in:   r3 = task ID, r4 = 5, r5 = the byte offset of a field group in MPTaskInfo
 *     out:  r3 = status; r6, r7, r8, r9 = up to four words from that offset; r10 = how many bytes it returned
 *           offset 0x14: r6 = process ID, r7:r8 = cpuTime (Task+0xC0/0xC4), r10 = 12
 *           offset 0x04: r6 = name, r7 = queue name, r8 = runState << 16 | lastCPU, r9 = weight, r10 = 16
 *   cpuTime is AbsoluteTime, timebase ticks. The scheduler adds a task's slice to it when the task is switched OUT
 *   (NKScheduler.s, major_0x148ec), so the RUNNING task's own figure lags; the idle task's is current whenever
 *   anyone else reads it, because the reader is running and the idle task therefore is not.
 *
 * MP CALL 37, MPGetNextID (ELN NanoKernel/NKMPCalls.s): the kernel's own walk of every ID of one class, all
 * processes together (MPLibrary's per-process iterators use call 116 instead). Class 2 is a task (Internal/
 * NKOpaque.a, Task.kIDClass):
 *     in:   r3 = class, r4 = the previous ID (0 to start)
 *     out:  r3 = 0 and r4 = the next ID; or r3 = kMPInvalidIDErr (-29299) past the last one
 *   The panel's driver walks it once at start-up to find the task named 'idle'. Added 2026-12-19, after the QEMU
 *   run that proved calls 60 and 113; the panel's own QEMU run is its first test.
 *
 * WHICH REGISTERS COME BACK. The kernel's `sc` path (NKInterrupts.s IntSyscall, NKMPCalls.s kcMPDispatch and
 * CommonMPCallReturnPath) saves r0 and r7-r13 in the task's context block and r14-r31 on entry, and restores them
 * all, with LR and CR, on the way out; r3 and r4 come back as the call left them, r5 too; r6 comes back from the
 * context block. A call that returns words (call 60) writes them into the saved r6-r10. So, to the compiler: r0
 * and r3-r10 are outputs, and the rest is preserved. r11 and r12 are listed as clobbered too, for margin.
 *
 * WHERE THEY MAY RUN. Anywhere, interrupt level included: `sc` with a positive number goes to kcMPDispatch with no
 * other test (IntSyscall), the kernel runs with external interrupts off, and on one CPU its scheduler lock is free
 * whenever user code runs. Neither call allocates, blocks or touches the File Manager.
 */
#ifndef CPUSPEED_NK_H
#define CPUSPEED_NK_H

#include <MacTypes.h>

enum {
    kNKCallDFS        = 113,
    kNKDFSMagic       = 0x44465321UL,     /* 'DFS!' */
    kNKDFSRead        = 0,
    kNKDFSFull        = 1,
    kNKDFSHalf        = 2,
    kNKDFSNot7447A    = -2,
    kNKDFSNoCall      = -4,               /* unimpErr: the ROM has no call 113 (older than r3s4fdgk) */
    kNKCallTaskState  = 60,
    kNKTaskInfoKind   = 5,                /* kMPTaskStateTaskInfo */
    kNKTaskInfoNames  = 0x04,
    kNKTaskInfoTime   = 0x14,
    kNKCallNextID     = 37,
    kNKClassTask      = 2
};

#define kHID1_DFS 0x00400000UL            /* HID1 bit 9 (IBM numbering): divide the core clock by two */

#ifndef CS_HOST_TEST                      /* the host test (test/logic_test.c) takes the constants only */
typedef struct NKRegs {
    UInt32 r3, r4, r5, r6, r7, r8, r9, r10;
} NKRegs;

/* One kernel call. io->r3..r5 go in; io->r3..r10 come back. */
static inline void NKCall(UInt32 call, NKRegs *io)
{
    register UInt32 r0 __asm__("r0") = call;
    register UInt32 r3 __asm__("r3") = io->r3;
    register UInt32 r4 __asm__("r4") = io->r4;
    register UInt32 r5 __asm__("r5") = io->r5;
    register UInt32 r6 __asm__("r6");
    register UInt32 r7 __asm__("r7");
    register UInt32 r8 __asm__("r8");
    register UInt32 r9 __asm__("r9");
    register UInt32 r10 __asm__("r10");
    __asm__ volatile ("sc"
                      : "+r"(r0), "+r"(r3), "+r"(r4), "+r"(r5), "=r"(r6), "=r"(r7), "=r"(r8), "=r"(r9), "=r"(r10)
                      :
                      : "r11", "r12", "memory");
    io->r3 = r3; io->r4 = r4; io->r5 = r5; io->r6 = r6;
    io->r7 = r7; io->r8 = r8; io->r9 = r9; io->r10 = r10;
}

/* Call 113. Returns the status (0, -50, -2 or -4); *r4out gets HID1 (status 0) or the PVR (-50, -2). */
static inline long NKDfs(UInt32 op, UInt32 *r4out)
{
    NKRegs io;
    io.r3 = op; io.r4 = kNKDFSMagic; io.r5 = 0;
    NKCall(kNKCallDFS, &io);
    if (r4out) *r4out = io.r4;
    return (long)io.r3;
}

/* Call 60, kind 5, offset 0x14: a task's accumulated CPU time. Returns the status; on 0, *hi:*lo is cpuTime and
 * *pid the owning process. A status other than 0, or a byte count other than 12, leaves the outputs alone and
 * is returned as is (the count as -1000 - count, so a caller can log what came back). */
static inline long NKTaskCpu(UInt32 task, UInt32 *hi, UInt32 *lo, UInt32 *pid)
{
    NKRegs io;
    io.r3 = task; io.r4 = kNKTaskInfoKind; io.r5 = kNKTaskInfoTime;
    NKCall(kNKCallTaskState, &io);
    if (io.r3 != 0) return (long)io.r3;
    if (io.r10 != 12) return -1000 - (long)io.r10;
    if (pid) *pid = io.r6;
    *hi = io.r7;
    *lo = io.r8;
    return 0;
}

/* Call 60, kind 5, offset 0x04: name, queue name, run state and weight. Same returns as NKTaskCpu (count 16). */
static inline long NKTaskNames(UInt32 task, UInt32 *name, UInt32 *queue, UInt32 *state, UInt32 *weight)
{
    NKRegs io;
    io.r3 = task; io.r4 = kNKTaskInfoKind; io.r5 = kNKTaskInfoNames;
    NKCall(kNKCallTaskState, &io);
    if (io.r3 != 0) return (long)io.r3;
    if (io.r10 != 16) return -1000 - (long)io.r10;
    *name = io.r6; *queue = io.r7; *state = io.r8; *weight = io.r9;
    return 0;
}

/* Call 37, class 2: the task after prev (0 = the first). Returns the status; on 0, *next is the ID. */
static inline long NKNextTask(UInt32 prev, UInt32 *next)
{
    NKRegs io;
    io.r3 = kNKClassTask; io.r4 = prev; io.r5 = 0;
    NKCall(kNKCallNextID, &io);
    if (io.r3 == 0) *next = io.r4;
    return (long)io.r3;
}

/* The timebase, both halves, read consistently (mftb is user-mode on every G4). */
static inline void NKReadTB(UInt32 *hi, UInt32 *lo)
{
    UInt32 h1, l, h2;
    do {
        __asm__ volatile ("mftbu %0" : "=r"(h1));
        __asm__ volatile ("mftb %0" : "=r"(l));
        __asm__ volatile ("mftbu %0" : "=r"(h2));
    } while (h1 != h2);
    *hi = h1;
    *lo = l;
}

/* b - a for two 64-bit counts held as hi:lo, as 32 bits (a 100 ms sample is far below 2^32 ticks). */
static inline UInt32 NKDelta(UInt32 ahi, UInt32 alo, UInt32 bhi, UInt32 blo)
{
    (void)ahi; (void)bhi;     /* the low word's unsigned difference is right across one carry */
    return blo - alo;
}
#endif /* CS_HOST_TEST */

#endif

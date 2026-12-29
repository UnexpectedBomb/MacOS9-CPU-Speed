#!/usr/bin/env python3
"""Static interrupt-path audit for the CPU Speed control panel's resident driver (Keyboard Light's irq-audit.py; the
method is my USB 2.0 driver's audit). Written 2026-12-19 (run 47).

BFSes the call graph from the routines that run below task level and reports every task-level-only primitive they
can reach. Comments and string literals are stripped FIRST (a name inside a comment is a phantom edge). The resident
fragment includes cpuspeed_nk.h and cpuspeed_logic.h as text, so the files are audited as one: a call into SwStep is
followed into SwStep's own body. A function defined twice (an #ifdef CS_QTEST stand-in and the Mac's) is audited as
the union of both bodies, so neither build's calls are missed (0.1d4).

0.1d4: the heat brake's pass runs at secondary interrupt level (HeatSih, queued by the tick; HeatTestSih, called from
the panel's call). Two classes of entry: the hardware-level ones (ENTRIES) may reach nothing in FORBIDDEN or
SIH_ONLY; the handlers (SIH_ENTRIES) may reach SIH_ONLY, the KeyWest transfers and the pass, but nothing in
FORBIDDEN (the log, the clock, the text formatting).

1.2: a name that is neither defined in the sources nor in KNOWN is a finding too. Until then such a name passed in
silence: a review planted LogF, PBWriteSync, Delay and sprintf in HeatScan, and each version was "CLEAN". Every run now
plants calls like those in memory (PLANTED) and fails if it does not find each of them.

Run it again after any change that moves work between execution levels, and after any change to a function that runs
at interrupt level.

    python3 -I irq-audit.py        exit 0 = clean
"""
import collections
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCES = [os.path.join(HERE, "cpuspeed_resident.c"),
           os.path.join(HERE, "cpuspeed_logic.h"),
           os.path.join(HERE, "cpuspeed_nk.h"),
           os.path.join(HERE, "cpuspeed_heat.h"),                              # 0.1d2: the heat brake's rule
           os.path.join(HERE, "..", "keywest", "keywest_i2c.h")]              # 0.1d2: the KeyWest transfer

# Below task level: the two Time Manager tasks, the sleep queue proc (called at whatever level the Power Manager
# sleeps from: treated as interrupt level), and PostNM, which the tick calls.
ENTRIES = ["CsTickTask", "CsUpTask", "CsSleepProc", "PostNM"]

# 0.1d4: secondary interrupt level, the heat brake's two handlers. They are passed as pointers
# (QueueSecondaryInterruptHandler, CallSecondaryInterruptHandler2), which a call graph cannot follow, so they are
# entries of their own. Everything FORBIDDEN is forbidden in them too; SIH_ONLY is allowed in them and forbidden from
# ENTRIES, so a KeyWest transfer can never start at hardware interrupt level, and the pass's state and its ring (gRh,
# one producer) are written by the handlers alone.
SIH_ENTRIES = ["HeatSih", "HeatTestSih"]
SIH_ONLY = {
    "KwXfer": "KeyWest transfer (only in the heat brake's handlers: one secondary interrupt handler at a time)",
    "KwWaitIsr": "KeyWest poll (only in the handlers)", "KwRd": "KeyWest register (only in the handlers)",
    "KwWr": "KeyWest register (only in the handlers)", "HeatRead": "a KeyWest transfer (only in the handlers)",
    # 1.2: one register of the chip, the look at the controller before a pass, and the chip's number format
    "AdtRd": "a KeyWest transfer (only in the handlers)", "HeatBusBusy": "a KeyWest register (only in the handlers)",
    "HeatFormat": "a KeyWest transfer and gRh (only in the handlers)", "HeatYield": "the pass's own count (only in HeatSih)",
    "HeatScan": "the heat pass (only in HeatSih)", "HeatTake": "the sensors' states and gRh (only in the handlers)",
    "HeatDecide": "the brake and gRh (only in the handlers)", "HeatPublish": "the heat figures (only in the handlers)",
    "HeatTestBands": "the sensors' bands (only in HeatTestSih)",
}

FORBIDDEN = {
    # The File Manager: synchronous; from an interrupt it hangs the machine with no NMI (r18, n4, r95).
    "FSWrite": "File Manager", "FSRead": "File Manager", "FlushVol": "File Manager", "FSpCreate": "File Manager",
    "FSpOpenDF": "File Manager", "FSMakeFSSpec": "File Manager", "SetFPos": "File Manager", "GetEOF": "File Manager",
    "SetEOF": "File Manager", "FSClose": "File Manager", "FindFolder": "Folder Manager (File Manager)",
    # This driver's own log: it fills a buffer and flushes it with the File Manager; and its text.
    "Lg": "the log (File Manager when the buffer fills)", "LogFlush": "the log's File Manager flush",
    "LogFolder": "FindFolder", "LgStamp": "the log", "Drain": "the log", "EvLine": "the log",
    "StateLine": "the log", "LgMeasure": "the log + the add chain", "GpioText": "the log's text (snprintf)",
    "TText": "the log's text (snprintf)", "RingTake": "the rings' consumer (task level by design)",
    "EvStamp": "the log's text (GetDateTime, snprintf)", "PackedTemps": "the log's text (snprintf)",
    "GetDateTime": "the clock (the log's, task level)", "SecondsToDate": "the clock (the log's, task level)",
    # Text formatting: newlib's shared reentrancy state may be in use by the task-level code underneath.
    "snprintf": "newlib formatting (shared state)", "vsnprintf": "newlib formatting (shared state)",
    # The preferences: the File Manager.
    "LoadPrefs": "the preferences (File Manager)", "SavePrefs": "the preferences (File Manager)",
    "PrefsSpec": "the preferences (File Manager)",
    # The clock measurement: a 13 ms spin at half clock; task level by design (the panel, start-up, after a wake).
    "Measure": "the add chain (13 ms; task level by design)", "AddChain": "the add chain (task level by design)",
    # Allocators and the Memory Manager.
    "NewPtrSys": "allocator", "NewPtrSysClear": "allocator", "NewPtr": "allocator", "DisposePtr": "allocator",
    "NewHandle": "allocator", "NewRoutineDescriptor": "Mixed Mode allocator", "NewNMUPP": "Mixed Mode allocator",
    "NewTimerUPP": "Mixed Mode allocator", "NewSleepQUPP": "Mixed Mode allocator", "HoldMemory": "VM",
    "SetZone": "Memory Manager", "SystemZone": "Memory Manager", "GetZone": "Memory Manager",
    "BlockMoveData": "Memory Manager", "MakeParts": "allocators",
    # The Notification Manager: NMInstall is allowed only in PostNM; NMRemove only in the response.
    "NMInstall": "Notification Manager", "NMRemove": "Notification Manager (the response's)",
    # The Time Manager: PrimeTime re-arms from a task (allowed there); installing is task level.
    "PrimeTime": "Time Manager (allowed only where a task arms itself or its partner)", "InsXTime": "Time Manager install",
    "RmvTime": "Time Manager remove",
    # Secondary interrupt handlers (0.1d4). Queueing is legal from any level but is allowed only where the tick queues
    # the heat pass. Calling one synchronously is legal from task and secondary level only, never from hardware
    # level, which a Time Manager task may be: task level here (the brake test).
    "QueueSecondaryInterruptHandler": "a secondary interrupt handler queued (allowed only for the tick's heat pass)",
    "CallSecondaryInterruptHandler2": "a secondary interrupt handler called (task level only: never from hardware "
                                      "interrupt level)",
    # The sleep queue, Gestalt, the Name Registry, the loader, resources: installation only.
    "SleepQInstall": "sleep queue install", "SleepQRemove": "sleep queue remove",
    "NewGestaltValue": "Gestalt", "Gestalt": "Gestalt",
    "TickCount": "nothing below task level should need it (0.1d4: the KeyWest's waits use the timebase, since "
                 "whether TickCount moves during a secondary interrupt handler's poll is not measured)",
    "RegistryEntryIterateCreate": "Name Registry", "RegistryEntryIterate": "Name Registry",
    "RegistryEntryIterateSet": "Name Registry", "RegistryEntryIterateDispose": "Name Registry",
    "RegistryPropertyGet": "Name Registry", "RegistryPropertyGetSize": "Name Registry",
    "RegistryCStrEntryLookup": "Name Registry", "RegistryCStrEntryCreate": "Name Registry",
    "RegistryCStrEntryToPath": "Name Registry", "RegistryEntryIDDispose": "Name Registry",
    "RegistryEntryIDCopy": "Name Registry", "FindNode": "Name Registry", "FindGpio": "Name Registry",
    "FindTimebase": "Name Registry", "PropRead": "Name Registry", "PropStr": "Name Registry", "PropU32": "Name Registry",
    "ParentOf": "Name Registry", "EntryPath": "Name Registry",
    "InstallDriverFromMemory": "Device Manager driver install", "Get1Resource": "Resource Manager",
    "CsInstall": "installation", "InstallMe": "installation", "FindIdle": "installation (the task walk, logged)",
    "NKNextTask": "the task walk (installation only)", "NKTaskNames": "the task names (installation only)",
    # The panel's entry: the 68K panel's process, task level.
    "CsPanelCall": "the panel's call (task level)", "CsNmResp": "the Notification Manager's response (task level)",
    # The heat brake. Since 0.1d4 the pass (HeatScan, HeatRead, KwXfer, HeatTake, HeatDecide, HeatPublish) runs at
    # secondary interrupt level, one handler at a time, as Keyboard Light 0.2d2's and the CPU temperature module
    # 1.9t1's transfers do (its test build, with VM off): those are no longer forbidden here. Its logging stays at
    # task level.
    "KwLog": "the log", "LogF": "the log (a macro: Lg)", "HeatFind": "Name Registry + the KeyWest bus at INIT time",
    "HeatFindChip": "Name Registry + the log (INIT time)", "HeatFindBus": "Name Registry + the log (INIT time)",
    "HeatSensors": "the log (INIT time)", "PropList": "Name Registry", "HeatTableFor": "installation (the model's name)",
    "HeatListPart": "installation (the tree's lists)", "HeatSensorId": "installation (the tree's lists)",
    "HeatTest": "the brake test (the panel's call: task level; its handler is HeatTestSih)",
    "HeatLog": "accRun: the log (task level)", "HeatTemps": "the log's text (snprintf)",
    "HeatLimits": "the log's text (snprintf)", "ChipText": "the log's text (snprintf)", "FormatText": "the log's text",
    "ChipName": "the log's text",
    "OpenInstalledDriver": "Device Manager (installation)", "GetDCtlEntry": "the unit table (installation)",
}

# Calls that ARE reachable below task level on purpose, each with its reason. Never add one to silence a surprise.
ALLOWED = {
    # NMInstall only enqueues; the Notification Manager is documented as callable at interrupt time, and it is how
    # Sleep Assistant, the USB 2.0 driver and Keyboard Light reach task level.
    ("PostNM", "NMInstall"),
    # A Time Manager task re-arming itself, or arming its partner, is the Time Manager's documented pattern: the
    # tick re-primes itself and arms the 2 ms up task; the up task re-arms itself while the 1 ms wait runs.
    ("CsTickTask", "PrimeTime"),
    ("CsUpTask", "PrimeTime"),
    # 0.1d4: the tick queues the heat pass every 5 s. Queueing is legal from hardware interrupt level (the AirPort
    # driver's ApShimSecondaryHandler, usb2-ehci's vhub_sih and the DVD stand-in's DrawSIH all queue from there).
    ("CsTickTask", "QueueSecondaryInterruptHandler"),
}


# Names without a body here that may be called at any level, each for its reason. Anything else that is neither followed
# nor FORBIDDEN is a finding: nobody has thought about it yet. Never add one to silence a surprise.
KNOWN = {
    "if", "for", "while", "switch", "return", "sizeof",       # C's own words, which read like calls
    "__asm__", "__volatile__", "volatile",                    # gcc's: the instructions are in the source
    "CS_SYNC", "CS_PREEMPT",                                  # the logic's two hooks: eieio, and nothing
    "memcpy", "memset",                                       # newlib's: only the memory they are given, no shared state
    "CompareAndSwap", "CurrentExecutionLevel",                # DriverServicesLib's: made for any level
}

# Planted in memory by every run, one at a time, in the function named: each must be found.
PLANTED = [("HeatScan", "Lg"), ("HeatScan", "LogF"), ("HeatScan", "PBWriteSync"), ("HeatScan", "Delay"),
           ("HeatScan", "sprintf"), ("SwVerify", "TickCount"), ("CsTickTask", "HeatRead"), ("CsSleepProc", "SomeNewCall")]

FN_RE = re.compile(r"^[A-Za-z_][A-Za-z0-9_ \t\*]*?\b([A-Za-z_][A-Za-z0-9_]*)\s*\([^;{]*?\)\s*\{", re.M | re.S)
CALL_RE = re.compile(r"\b([A-Za-z_][A-Za-z0-9_]*)\s*\(")


def strip(t):
    out, i, n = [], 0, len(t)
    while i < n:
        c = t[i]
        if c == "/" and i + 1 < n and t[i + 1] == "*":
            j = t.find("*/", i + 2)
            i = (j + 2) if j != -1 else n
            out.append(" ")
        elif c == "/" and i + 1 < n and t[i + 1] == "/":
            j = t.find("\n", i)
            i = j if j != -1 else n
            out.append(" ")
        elif c in "\"'":
            q, i = c, i + 1
            while i < n and t[i] != q:
                i += 2 if t[i] == "\\" else 1
            i += 1
            out.append(" ")
        else:
            out.append(c)
            i += 1
    return "".join(out)


def audit(clean):
    """The sources' text, stripped, to (the functions' bodies, how often each is defined, the functions reached, those at
    secondary interrupt level, the allowed calls, the findings)."""
    funcs, defs = {}, collections.Counter()
    for m in FN_RE.finditer(clean):
        name, start = m.group(1), m.end() - 1
        depth, i, n = 0, start, len(clean)
        while i < n:
            if clean[i] == "{":
                depth += 1
            elif clean[i] == "}":
                depth -= 1
                if depth == 0:
                    break
            i += 1
        funcs[name] = funcs.get(name, "") + clean[start:i] + "\n"   # two definitions (#ifdef): both bodies
        defs[name] += 1
    # Function-like macros the includer defines for the logic (CS_SYNC, CS_PREEMPT) expand to nothing that matters
    # here; the hardware hooks (HwTb, HwGpioRd, HwGpioWr, HwDfs) are real functions and are followed.
    callees = {f: set(CALL_RE.findall(b)) for f, b in funcs.items()}
    findings, allowed_hits = [], []

    def walk(entries, forbidden):
        seen, q = {}, collections.deque()
        for e in entries:
            seen[e] = [e]
            q.append(e)
        while q:
            fn = q.popleft()
            for c in sorted(callees.get(fn, ())):
                if c in forbidden:
                    (allowed_hits if (fn, c) in ALLOWED else findings).append((seen[fn] + [c], forbidden[c]))
                elif c not in funcs and c not in KNOWN:
                    findings.append((seen[fn] + [c], "a name this audit does not know: what does it call, and at what level "
                                                     "may it be called?"))
                if c in funcs and c not in seen:
                    seen[c] = seen[fn] + [c]
                    q.append(c)
        return seen

    hw = walk(ENTRIES, dict(FORBIDDEN, **SIH_ONLY))
    sih = walk(SIH_ENTRIES, FORBIDDEN)
    return funcs, defs, dict(hw, **sih), sih, allowed_hits, findings


def main():
    clean = "\n".join(strip(open(p, encoding="utf-8", errors="replace").read()) for p in SOURCES)
    funcs, defs, seen, sih, allowed_hits, findings = audit(clean)
    missing = [e for e in ENTRIES + SIH_ENTRIES if e not in funcs]
    if missing:
        print("!! entry point(s) not found: %s -- check ENTRIES" % missing)
        sys.exit(2)
    for must in ("SwStep", "SwFullNow", "SwVerify", "RingPut", "NKDfs", "NKTaskCpu", "HwGpioWr", "Target",
                 "HeatScan", "HeatRead", "HeatTake", "HeatDecide", "HeatPublish", "HeatDue", "HeatLookup", "KwXfer",
                 "KwTicks", "AdtRd", "HeatBusBusy", "HeatFormat", "HeatDecode", "HeatYield", "SwEnter", "SwStepIn"):
        if must not in funcs:
            print("!! %s was not parsed as a function: the audit would miss its body" % must)
            sys.exit(2)
    # The two builds' stand-ins: each must have been found twice, or one build's body is not audited.
    for twice in ("AdtRd", "HeatBusBusy", "HeatFindBus"):
        if defs[twice] != 2:
            print("!! %s was parsed %d times, not 2 (the Mac's and CS_QTEST's): check the #ifdef" % (twice, defs[twice]))
            sys.exit(2)
    for fn, call in PLANTED:
        m = next(x for x in FN_RE.finditer(clean) if x.group(1) == fn)
        found = audit(clean[:m.end()] + " %s(); " % call + clean[m.end():])[5]
        if not any(p[-2:] == [fn, call] for p, _w in found):
            print("!! %s planted in %s was not found: this audit proves nothing" % (call, fn))
            sys.exit(2)

    print("audited %s: %d functions, %d reachable below task level: %s"
          % (", ".join(os.path.relpath(p, HERE) for p in SOURCES), len(funcs), len(seen), " ".join(sorted(seen))))
    print("  at secondary interrupt level (KeyWest transfers allowed): %s" % " ".join(sorted(sih)))
    for path, why in allowed_hits:
        print("  (allowed by design) %s\n    %s" % (why, " -> ".join(path)))
    unused = sorted(a for a in ALLOWED if not any(p[-2:] == list(a) for p, _w in allowed_hits))
    for a in unused:
        print("  (an ALLOWED entry no path uses: %s -> %s; remove it if the design changed)" % a)
    if not findings:
        print("  (each of %d calls planted in memory was found: %s)" % (len(PLANTED), ", ".join("%s in %s" % (c, f) for f, c in PLANTED)))
        print("CLEAN -- no task-level-only primitive is reachable below task level.")
        sys.exit(0)
    print("!! %d VIOLATION(S):" % len(findings))
    for path, why in findings:
        print("  %s\n    %s" % (why, " -> ".join(path)))
    sys.exit(1)


main()

/*
 * cpuspeed_init.c -- the CPU Speed control panel, part 1 of 3: the thin 68K INIT. Written 2026-12-19 for run 47,
 * from Keyboard Backlight Extension's (kbdlight_init.c), names changed.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The control panel file carries this 'INIT' resource, so the Start Manager runs it at start-up as it runs any
 * control panel's INITs. It writes this startup's banner to "CPU Speed Log" in the System Folder, then loads the
 * resident PowerPC driver (cpuspeed_resident.pef, the 'PPC ' (128) resource) and calls its InstallMe through
 * Mixed Mode; InstallMe makes the fragment resident (InstallDriverFromMemory) and that copy installs everything,
 * the saved mode included, before the desktop appears. NECQuiet's and Keyboard Light's vehicle, proven on hardware.
 *
 * The log: one file for every part, each writer appending and closing (this INIT, the transient PowerPC copy, the
 * resident one). Past 2 MB at startup the file starts over; the resident part keeps it under 10 MB.
 *
 * Any failure is logged and the INIT returns, so the startup goes on. If this ever hangs a startup, hold Shift at
 * startup (extensions off) and take "CPU Speed" out of the Control Panels folder.
 */
#include <OSUtils.h>
#include <MacMemory.h>
#include <Resources.h>
#include <Gestalt.h>
#include <CodeFragments.h>
#include <MixedMode.h>
#include <Files.h>
#include <Folders.h>
#include <DateTimeUtils.h>
#include <Script.h>
#include "Retro68Runtime.h"
#include "cpuspeed_ver.h"

enum { uppInstallMeProcInfo = kCStackBased };   /* void InstallMe(void) */

#define kLogReset 2000000L

static short   gVRef;
static long    gDir;
static Boolean gHaveDir;

static Boolean OpenLog(short *ref)
{
    FSSpec sp;
    OSErr  e;
    if (!gHaveDir) {
        if (FindFolder(kOnSystemDisk, kSystemFolderType, kDontCreateFolder, &gVRef, &gDir) != noErr) return false;
        gHaveDir = true;
    }
    e = FSMakeFSSpec(gVRef, gDir, "\p" CS_LOG_NAME, &sp);
    if (e == fnfErr) e = FSpCreate(&sp, 'ttxt', 'TEXT', smSystemScript);
    if (e != noErr && e != dupFNErr) return false;
    return FSpOpenDF(&sp, fsRdWrPerm, ref) == noErr;
}

/* Append one line (a CR is added). Open, write, close, flush: nothing stays open. */
static void L(const char *s)
{
    short ref;
    long  eof = 0, n = 0, one = 1;
    if (!OpenLog(&ref)) return;
    while (s[n]) n++;
    if (GetEOF(ref, &eof) == noErr && SetFPos(ref, fsFromStart, eof) == noErr && FSWrite(ref, &n, s) == noErr)
        (void)FSWrite(ref, &one, "\r");
    (void)FSClose(ref);
    (void)FlushVol(NULL, gVRef);
}

static char *Cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static char *Dec(char *p, unsigned long v, int width)          /* zero-padded to width */
{
    char t[12];
    int  i = 0;
    do { t[i++] = (char)('0' + v % 10); v /= 10; } while (v && i < 11);
    while (i < width && i < 11) t[i++] = '0';
    while (i) *p++ = t[--i];
    *p = 0;
    return p;
}
static void LNum(const char *label, long v)                     /* "label N" */
{
    char b[120], *p = Cat(b, label);
    if (v < 0) { *p++ = '-'; v = -v; }
    Dec(p, (unsigned long)v, 1);
    L(b);
}

/* At startup: a file past 2 MB starts over. Returns its old length, or 0. */
static long StartOver(void)
{
    short ref;
    long  eof = 0;
    if (!OpenLog(&ref)) return 0;
    if (GetEOF(ref, &eof) == noErr && eof > kLogReset) (void)SetEOF(ref, 0);
    else eof = 0;
    (void)FSClose(ref);
    return eof;
}

static void Banner(long was)
{
    char b[256], *p;
    unsigned long secs = 0;
    DateTimeRec dt;
    GetDateTime(&secs);
    SecondsToDate(secs, &dt);
    L("");
    p = Cat(b, "=== CPU Speed " CS_VERSION " (" CS_BUILD_TAG ": Full, Half and Automatic, with the heat brake; logs "
               "every switch), starting up ");
    p = Dec(p, (unsigned long)dt.year, 4);   p = Cat(p, "-");
    p = Dec(p, (unsigned long)dt.month, 2);  p = Cat(p, "-");
    p = Dec(p, (unsigned long)dt.day, 2);    p = Cat(p, " ");
    p = Dec(p, (unsigned long)dt.hour, 2);   p = Cat(p, ":");
    p = Dec(p, (unsigned long)dt.minute, 2); p = Cat(p, ":");
    p = Dec(p, (unsigned long)dt.second, 2);
    L(b);
    if (was) LNum("  the log had passed 2 MB, so it started over; its length had been ", was);
    L("  the INIT (68K): built " __DATE__ " " __TIME__);
}

void _start(void)
{
    long cfmAttr = 0;
    Handle h = NULL;
    CFragConnectionID connID = (CFragConnectionID)0;
    Ptr mainAddr, symAddr;
    Str255 errName;
    CFragSymbolClass symClass;
    UniversalProcPtr upp;
    OSErr err;
    Boolean haveConn = false;

    RETRO68_RELOCATE();
    Retro68CallConstructors();

    Banner(StartOver());

    if (Gestalt(gestaltCFMAttr, &cfmAttr) != noErr || !(cfmAttr & (1L << gestaltCFMPresent))) {
        L("!! the Code Fragment Manager is not present: nothing installed");
        goto done;
    }
    h = Get1Resource('PPC ', 128);
    if (h == NULL) { LNum("!! Get1Resource('PPC ', 128) is NULL: nothing installed; ResError ", (long)ResError()); goto done; }
    HLock(h);

    /* A transient copy, only to call InstallMe; the resident copy is made inside it (NewPtrSys-copied there and
     * owned by the Device Manager), so this connection is closed afterwards. */
    err = GetMemFragment(*h, GetHandleSize(h), "\pCPUSpeedLoader", kPrivateCFragCopy, &connID, &mainAddr, errName);
    if (err != noErr) { LNum("!! GetMemFragment failed: nothing installed; error ", (long)err); goto done; }
    haveConn = true;

    err = FindSymbol(connID, "\pInstallMe", &symAddr, &symClass);
    if (err != noErr) { LNum("!! FindSymbol(InstallMe) failed: nothing installed; error ", (long)err); goto done; }

    /* NewRoutineDescriptorTrap, never NewRoutineDescriptor: on 68K that is a macro that passes the address through,
     * and calling it would run PowerPC code as 68K (NECQuiet's r2b1 lesson). */
    upp = NewRoutineDescriptorTrap((ProcPtr)symAddr, uppInstallMeProcInfo, kPowerPCISA);
    if (upp == NULL) { L("!! NewRoutineDescriptorTrap returned NULL: nothing installed"); goto done; }

    L("  the INIT calls InstallMe (PowerPC):");
    (*(void (*)(void))upp)();
    L("  the INIT: InstallMe returned; the startup goes on");
    DisposeRoutineDescriptorTrap(upp);

done:
    if (haveConn) (void)CloseConnection(&connID);
    if (h) HUnlock(h);
    Retro68FreeGlobals();
}

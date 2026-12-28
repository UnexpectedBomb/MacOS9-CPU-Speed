/*
 * cpuspeed_app.c -- the CPU Speed control panel, part 3 of 3: the panel's window, an application control panel
 * (type 'APPC', as Apple's own Mouse, Keyboard, Memory and General Controls are in OS 9). PowerPC. Written
 * 2026-12-19 for run 47; it replaces the first build's classic 'cdev'.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * WHY AN APPLICATION, NOT A CLASSIC 'cdev'. In QEMU (2026-12-19, the load
 * read from the driver's own graph ring), the processor read 99.7% busy for the whole minute that the first
 * build's classic 'cdev' panel was open, and 16.2% once it was closed. Apple's own Numbers, a classic 'cdev',
 * read the same: 99.7% open, 15.1-15.7% closed. OS 9 runs an open classic panel under a host of its own (the
 * Application menu lists Numbers by name while it is open), and while one is open the processor stays busy
 * [measured in QEMU; which code spins, and how, was not traced]. A load graph there could only ever show 100%, and
 * Automatic would hold full speed for as long as anyone looked. Run as its own process, this panel sleeps in
 * WaitNextEvent between updates, a third of a second at a time, so the idle task runs and the graph shows the
 * Mac's own load: 13.5% with this window open, in the same QEMU test. The file is still the one control panel:
 * its 'INIT' 128 and 'PPC ' 128 are as before (cpuspeed.r), and OS 9 runs an application control panel's INIT at
 * start-up as it does a cdev's (Apple's Mouse carries INIT 29, Memory INIT 1, General Controls INIT 0; the QEMU
 * test's log has one banner from the Control Panels folder's copy).
 *
 * WHAT IT SHOWS, from the resident driver's shared block (Gestalt 'AbCs', cpuspeed_shared.h):
 *   - Full speed / Half speed / Automatic, as radio buttons; a click asks the driver (CsPanelCall, through its
 *     routine descriptor), which runs the mode at once, saves it and logs it. While the heat brake holds the
 *     processor at half speed (0.1d5, after run 50), the dot is on Half speed and all three buttons are dimmed, so
 *     a click cannot seem to do nothing; when the brake lets go, the dot goes back to the choice and the buttons work
 *     again, and the line under the graph names the choice that comes back (BrakeHolds, SetRadios, HeatLine);
 *   - the last minute of processor load as a line graph, a point a second, newest on the right, the way Windows'
 *     Task Manager draws it: green on black, a grid every 10% and every 10 seconds, scrolling with the data;
 *   - under it, a bar with the clock that ran during each of those seconds: blue full, orange half;
 *   - a status: the clock now with the driver's latest add-chain measurement, the load, Automatic's average, the
 *     switch count, the heat brake (0.1d2: the three temperatures, and the limits it goes on or off at), and
 *     anything worth telling (held for a sleep, a failed switch, the brake on, a Mac that cannot switch).
 * About CPU Speed (0.1d2) is a movable-modal window drawn the way the About window of my AirPort Extreme panel is
 * (MacOS9-AirPort-Extreme): the panel's own icon on the left, the name in
 * 24-point Charcoal over a 12-point version line, a framed white description well, the copyright line and a
 * default OK button. Since 0.1d3 the well also holds the heat brake's paragraph and, on its own line, a
 * sentence recommending the CPU Temperature Monitor. Development builds add a Test menu for the brake test.
 * The graph is drawn in an offscreen GWorld (temporary memory first) and copied, so it does not flicker; with no
 * GWorld it is drawn straight to the window. The window is a color port because of the empty 'dctb' 128 beside its
 * DLOG; the opening call tells the driver whether it is, and whether the GWorld was got, and the driver logs both.
 * In the background it keeps drawing (the SIZE's canBackground).
 * Like Apple's own panels it quits when its window closes. TASK LEVEL throughout, so the driver's panel calls may
 * use the File Manager.
 */
#include <MacTypes.h>
#include <Quickdraw.h>
#include <QDOffscreen.h>
#include <Dialogs.h>
#include <Controls.h>
#include <TextEdit.h>
#include <Gestalt.h>
#include <MacMemory.h>
#include <Fonts.h>
#include <Events.h>
#include <Windows.h>
#include <Menus.h>
#include <Devices.h>
#include <ToolUtils.h>
#include <AppleEvents.h>
#include <Processes.h>
#include <MixedMode.h>
#include <OSUtils.h>
#include <Sound.h>
#include <Icons.h>
#include <Appearance.h>
#include <ControlDefinitions.h>
#include "cpuspeed_ver.h"
#include "cpuspeed_shared.h"

enum { kItFull = 1, kItHalf = 2, kItAuto = 3, kItAbout = 4, kItGraph = 5, kItStatus = 6 };   /* DITL 128 */
enum { kDlogID = 128, kAboutIconID = 128 };                   /* the About icon: make-icon.py's family */
enum { kAppleMenuID = 128, kFileMenuID = 129, kEditMenuID = 130, kTestMenuID = 131 };
enum { kAppleAbout = 1, kFileClose = 1, kFileQuit = 3, kTestBrake = 1 };
#if CS_VERS_STAGE_BYTE < 0x80
#define CS_TEST_MENU 1                    /* development, alpha and beta builds: the Test menu (the brake test) */
#else
#define CS_TEST_MENU 0
#endif
#define DEG "\xA1"                        /* the degree sign in Mac Roman; written apart, as "\xA1C" would be one escape */
#define kPlotH        100                 /* the graph item: plot 100, gap 3, bar 8 = 111 */
#define kGapH         3
#define kBarH         8
#define kSleepTicks   20                  /* WaitNextEvent's sleep: the status is looked at three times a second */

/* The driver's CsPanelCall: pascal long CsPanelCall(long sel, long arg), as cpuspeed_resident.c describes it. */
enum { kPanelCallInfo = kPascalStackBased | RESULT_SIZE(SIZE_CODE(sizeof(long)))
                        | STACK_ROUTINE_PARAMETER(1, SIZE_CODE(sizeof(long)))
                        | STACK_ROUTINE_PARAMETER(2, SIZE_CODE(sizeof(long))) };

typedef struct Store {
    CsShared   *sh;                       /* NULL: the driver is not running */
    DialogPtr   dp;
    short       mode;                     /* the choice: the driver's mode */
    Boolean     braked;                   /* the radios show the heat brake holding half speed (0.1d5) */
    UInt32      lastHead, lastSwitches, lastClock;
    UInt32      nextStatus, nextMeasure;  /* TickCount deadlines */
    UInt32      statusSum;                /* a checksum of the status drawn last: redraw only on a change */
    Boolean     active;                   /* our window is the front one of the front process */
    Boolean     quit;
    GWorldPtr   gw;
    Rect        aboutR, graphR, statusR;
    char        why[96];                  /* why the driver is not usable, if it is not */
} Store;

static Store gS;

static const char kAbout[] =
    "Automatic works as Mac OS X does: half speed while the Mac is idle, full speed within a third of a second "
    "of work. The Mac will always switch to full speed before sleeping.";

/* ------------------------------------------------------------------------------------------ text ---- */
static char *Cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static char *Dec(char *p, UInt32 v)
{
    char t[12];
    int i = 0;
    do { t[i++] = (char)('0' + v % 10); v /= 10; } while (v && i < 11);
    while (i) *p++ = t[--i];
    *p = 0;
    return p;
}
static char *Tenths(char *p, UInt32 v10) { p = Dec(p, v10 / 10); *p++ = '.'; return Dec(p, v10 % 10); }
static long Len(const char *s) { long n = 0; while (s[n]) n++; return n; }
static void ToP(Str255 d, const char *s)
{
    int n = 0;
    while (s[n] && n < 255) { d[n + 1] = (unsigned char)s[n]; n++; }
    d[0] = (unsigned char)n;
}
static UInt32 Sum(const char *s, UInt32 h) { while (*s) h = h * 31 + (unsigned char)*s++; return h; }

/* ----------------------------------------------------------------------------------------- colour ---- */
static void Fore(unsigned short r, unsigned short g, unsigned short b)
{
    RGBColor c; c.red = r; c.green = g; c.blue = b; RGBForeColor(&c);
}

typedef struct PenSave { RGBColor fore, back; short font, size; Style face; } PenSave;
static void Save(PenSave *p)
{
    GrafPtr port;
    GetPort(&port);
    GetForeColor(&p->fore); GetBackColor(&p->back);
    p->font = port->txFont; p->size = port->txSize; p->face = port->txFace;
}
static void Restore(const PenSave *p)
{
    RGBForeColor(&p->fore); RGBBackColor(&p->back);
    TextFont(p->font); TextSize(p->size); TextFace(p->face);
    PenNormal();
}

/* ----------------------------------------------------------------------------------------- the graph ---- */
/* Into the current port, with lr the graph's rectangle there: (0,0) in the GWorld, the item's place without one. */
static void DrawPlot(Store *s, const Rect *lr)
{
    CsShared *sh = s->sh;
    short w = (short)(lr->right - lr->left), x0 = lr->left, y0 = lr->top, i, x, y, prevX = 0;
    short step = (short)(w / kCsGraphN);                      /* 6 px a second */
    short right = (short)(x0 + w - 1), bottom = (short)(y0 + kPlotH - 1);
    UInt32 head = sh ? sh->head : 0;
    Boolean havePrev = false;
    Rect r;
    PolyHandle poly = NULL;

    /* the panel: black, a dark green grid every 10% and every 10 s (moving with the data), 50% a little brighter */
    SetRect(&r, x0, y0, (short)(x0 + w), (short)(y0 + kPlotH + kGapH + kBarH));
    Fore(0, 0, 0);
    PaintRect(&r);
    PenNormal();
    for (i = 1; i < 10; i++) {
        y = (short)(bottom - (i * (kPlotH - 1)) / 10);
        if (i == 5) Fore(0x0000, 0x7000, 0x0000); else Fore(0x0000, 0x4000, 0x0000);
        MoveTo(x0, y); LineTo(right, y);
    }
    Fore(0x0000, 0x4000, 0x0000);
    for (i = 0; i < kCsGraphN; i++) {
        long sec = (long)head - kCsGraphN + i;                /* that point's second since start-up */
        if (sec >= 0 && sec % 10 == 0) {
            x = (short)(right - (kCsGraphN - 1 - i) * step);
            MoveTo(x, y0); LineTo(x, bottom);
        }
    }
    Fore(0x0000, 0x6000, 0x0000);
    MoveTo(x0, y0); LineTo(right, y0);
    MoveTo(x0, bottom); LineTo(right, bottom);
    TextFont(kFontIDGeneva); TextSize(9); TextFace(0);
    Fore(0x0000, 0x9000, 0x0000);
    MoveTo((short)(x0 + 3), (short)(y0 + 10)); DrawString("\p100%");
    MoveTo((short)(x0 + 3), (short)(y0 + kPlotH / 2 - 2)); DrawString("\p50%");
    if (!sh) return;

    /* the load: a dark green fill under a bright green line; a second with no figure breaks both */
    for (i = 0; i < kCsGraphN; i++) {
        long sec = (long)head - kCsGraphN + i;
        UInt16 l = (sec >= 0) ? sh->load[sec % kCsGraphN] : kCsLoadNone;
        x = (short)(right - (kCsGraphN - 1 - i) * step);
        if (l == kCsLoadNone || l > 1000) {
            if (poly) {
                LineTo(prevX, bottom); ClosePoly();
                Fore(0x0000, 0x3800, 0x0000); PaintPoly(poly); KillPoly(poly); poly = NULL;
            }
            continue;
        }
        y = (short)(bottom - ((long)l * (kPlotH - 1)) / 1000);
        if (!poly) { poly = OpenPoly(); MoveTo(x, bottom); }
        LineTo(x, y);
        prevX = x;
    }
    if (poly) {
        LineTo(prevX, bottom); ClosePoly();
        Fore(0x0000, 0x3800, 0x0000); PaintPoly(poly); KillPoly(poly);
    }
    Fore(0x2000, 0xFFFF, 0x2000);
    PenSize(1, 2);                                            /* two pixels tall: the pen hangs below the point */
    for (i = 0; i < kCsGraphN; i++) {
        long sec = (long)head - kCsGraphN + i;
        UInt16 l = (sec >= 0) ? sh->load[sec % kCsGraphN] : kCsLoadNone;
        x = (short)(right - (kCsGraphN - 1 - i) * step);
        if (l == kCsLoadNone || l > 1000) { havePrev = false; continue; }
        y = (short)(bottom - 1 - ((long)l * (kPlotH - 2)) / 1000);
        if (havePrev) LineTo(x, y); else { MoveTo(x, y); LineTo(x, y); }
        havePrev = true;
    }
    PenNormal();

    /* the bar: the clock in each second */
    for (i = 0; i < kCsGraphN; i++) {
        long sec = (long)head - kCsGraphN + i;
        UInt8 b = (sec >= 0) ? sh->speed[sec % kCsGraphN] : 0;
        short xr = (short)(right - (kCsGraphN - 1 - i) * step + 1), xl = (short)(xr - step);
        short yt = (short)(y0 + kPlotH + kGapH), yb = (short)(yt + kBarH);
        if (xl < x0) xl = x0;
        if (b == (kCsPtFull | kCsPtHalf)) {                   /* both in one second: half and half */
            SetRect(&r, xl, yt, xr, (short)(yt + kBarH / 2)); Fore(0x3000, 0x8800, 0xFFFF); PaintRect(&r);
            SetRect(&r, xl, (short)(yt + kBarH / 2), xr, yb); Fore(0xFFFF, 0x9800, 0x0000); PaintRect(&r);
            continue;
        }
        SetRect(&r, xl, yt, xr, yb);
        if (b == kCsPtFull) Fore(0x3000, 0x8800, 0xFFFF);
        else if (b == kCsPtHalf) Fore(0xFFFF, 0x9800, 0x0000);
        else Fore(0x2800, 0x2800, 0x2800);
        PaintRect(&r);
    }
}

static void DrawGraph(Store *s)
{
    CGrafPtr savePort;
    GDHandle saveDev;
    PenSave ps;
    Rect lr;
    Save(&ps);
    if (s->gw) {
        PixMapHandle pm = GetGWorldPixMap(s->gw);
        GetGWorld(&savePort, &saveDev);
        if (LockPixels(pm)) {
            RGBColor black = { 0, 0, 0 }, white = { 0xFFFF, 0xFFFF, 0xFFFF };
            SetGWorld(s->gw, NULL);
            SetRect(&lr, 0, 0, (short)(s->graphR.right - s->graphR.left), (short)(s->graphR.bottom - s->graphR.top));
            DrawPlot(s, &lr);
            SetGWorld(savePort, saveDev);
            RGBForeColor(&black); RGBBackColor(&white);       /* CopyBits colours by these: plain copy */
            CopyBits(&((GrafPtr)s->gw)->portBits, &((GrafPtr)s->dp)->portBits, &lr, &s->graphR, srcCopy, NULL);
            UnlockPixels(pm);
            Restore(&ps);
            return;
        }
        SetGWorld(savePort, saveDev);
    }
    DrawPlot(s, &s->graphR);                                  /* no GWorld: straight to the window */
    Restore(&ps);
}

/* ---------------------------------------------------------------------------------------- the status ---- */
/* "51 / 53 / 57": the sensors the driver reads, in sensor-id order, from a[] ("-" for no reading). */
static char *Temps(char *p, const CsShared *sh, const volatile SInt8 *a)
{
    int i, n = 0;
    for (i = 0; i < kCsHeatN; i++) {
        if (!sh->limitOn[i]) continue;                        /* a sensor the driver does not read */
        if (n++) p = Cat(p, " / ");
        if (a[i] == kCsTempNone) p = Cat(p, "-");
        else if (a[i] < 0) { p = Cat(p, "-"); p = Dec(p, (UInt32)(-a[i])); }
        else p = Dec(p, (UInt32)a[i]);
    }
    return p;
}
static char *Limits(char *p, const CsShared *sh, const volatile UInt8 *a)
{
    int i, n = 0;
    for (i = 0; i < kCsHeatN; i++) {
        if (!sh->limitOn[i]) continue;
        if (n++) p = Cat(p, " / ");
        p = Dec(p, a[i]);
    }
    return p;
}

/* Whether the heat brake is holding the processor at half speed (0.1d5): it is on, and this Mac's speed can be
 * switched. Where it cannot be (no speed call in the ROM, no 7447A, no core voltage select: kCsCapSwitch is all
 * three), the brake is a reading only, the status says the speed is not switched, and the radio buttons stay as they
 * are. CS_QTEST: QEMU's Mac cannot switch, so QEMU's build leaves that half out, for the test of the buttons and the
 * note (scripts/qemu-cpuspeed-panel-test.py, case "brake"); its first status line still says "not switched". */
static Boolean BrakeHolds(const CsShared *sh)
{
    if (sh == NULL || !(sh->flags & kCsFlagHeat)) return false;
#ifdef CS_QTEST
    return true;
#else
    return (sh->caps & kCsCapSwitch) != 0;
#endif
}

/* The heat brake's line, and what the note line should say about it ("" for nothing). */
static void HeatLine(const CsShared *sh, char *l, char *note)
{
    UInt32 h = sh->heat;
    Boolean on = (sh->flags & kCsFlagHeat) != 0, test = (h & kCsHeatTest) != 0;
    char *p = l;
    note[0] = 0;
    if (!(h & kCsHeatTable)) { Cat(l, "Heat brake: none for this Mac model."); return; }
    if (!(h & kCsHeatFound)) { Cat(l, "Heat brake: no temperature sensor answered at start-up."); return; }
    p = Cat(p, on ? "Heat brake ON: " : "Heat brake off: ");
    p = Temps(p, sh, sh->temp);
    p = Cat(p, " " DEG "C (");
    p = Cat(p, on ? "off at " : "on at ");
    p = Limits(p, sh, on ? sh->limitOff : sh->limitOn);
    Cat(p, test ? ", test)" : ")");
    if (h & kCsHeatBusDown)
        Cat(note, "The temperature sensors stopped answering, so the brake holds its last state and asks again "
                  "once a minute.");
    else if (on) {              /* 0.1d5: the dot is on Half speed and the buttons are dimmed (SetRadios) */
        p = Cat(note, "The Mac is running hot, so the heat brake holds half speed. ");
        Cat(p, sh->mode == kCsModeAuto ? "Automatic comes back once every sensor cools."
             : sh->mode == kCsModeHalf ? "The buttons work again once every sensor cools."
             : "Full speed comes back once every sensor cools.");
    }
    else if (test)
        Cat(note, "Heat brake test: the limits are 5 " DEG "C above the readings when it began, until a restart.");
}

static void StatusLines(Store *s, char *l1, char *l2, char *l3, char *l4)
{
    CsShared *sh = s->sh;
    char *p;
    UInt32 caps, flags, clock, now, avg;
    char note[160];
    l1[0] = l2[0] = l3[0] = l4[0] = 0;
    if (!sh) {
        Cat(l1, "The CPU Speed driver is not running.");
        Cat(l2, s->why);
        Cat(l4, "It starts with the Mac: restart with CPU Speed in the Control Panels folder; the CPU Speed Log in "
                "the System Folder says what happened.");
        return;
    }
    caps = sh->caps; flags = sh->flags; clock = sh->clock; now = sh->nowLoad; avg = sh->avgLoad;
    p = Cat(l1, "Now: ");
    if (!(caps & kCsCapSwitch)) p = Cat(p, "not switched on this Mac");   /* QEMU: the longer form was clipped */
    else if (clock == kCsClkFull) p = Cat(p, "full speed");
    else if (clock == kCsClkHalf) p = Cat(p, "half speed");
    else p = Cat(p, "speed unknown");
    if (sh->mhz10) { p = Cat(p, ", "); p = Tenths(p, sh->mhz10); p = Cat(p, " MHz measured"); }
    p = Cat(l2, "Load ");
    if (now == kCsLoadNone || now > 1000) p = Cat(p, "-");
    else { p = Tenths(p, now); p = Cat(p, "%"); }
    if (caps & kCsCapLoad) { p = Cat(p, ", Automatic's average "); p = Tenths(p, avg > 1000 ? 1000 : avg); p = Cat(p, "%"); }
    if (caps & kCsCapSwitch) { p = Cat(p, "; "); p = Dec(p, sh->switches); p = Cat(p, sh->switches == 1 ? " switch" : " switches"); }
    HeatLine(sh, l3, note);
    if (flags & kCsFlagSleeping) Cat(l4, "Held at full speed for a sleep.");
    else if (flags & kCsFlagHold) Cat(l4, "A switch failed, so none is tried for 10 seconds. The CPU Speed Log says why.");
    else if (BrakeHolds(sh) && note[0]) Cat(l4, note);   /* on a Mac this means it can switch, so the three lines below
                                                           * would not apply anyway; QEMU's build shows it over them */
    else if (!(caps & kCsCapCall)) Cat(l4, "This Mac OS ROM file has no speed call (ROM r3s4fdgk has it), so "
                                         "only the graph runs.");
    else if (!(caps & kCsCap7447A)) Cat(l4, "This processor is not a 7447A, so only the graph runs.");
    else if (!(caps & kCsCapGpio)) Cat(l4, "No core voltage select was found, so only the graph runs.");
    else if (note[0]) Cat(l4, note);
    else if (!(caps & kCsCapLoad)) Cat(l4, "No load figures: Automatic runs at full speed.");
}

static void DrawStatus(Store *s, Boolean force)
{
    char l1[96], l2[160], l3[160], l4[200];
    Str255 str;
    PenSave ps;
    short x = s->statusR.left, y = s->statusR.top;
    Rect r;
    UInt32 h;
    StatusLines(s, l1, l2, l3, l4);
    h = Sum(l4, Sum(l3, Sum(l2, Sum(l1, 7))));
    if (!force && h == s->statusSum) return;
    s->statusSum = h;
    Save(&ps);
    EraseRect(&s->statusR);
    /* the bar's legend */
    TextFont(kFontIDGeneva); TextSize(9); TextFace(0);
    SetRect(&r, x, (short)(y + 2), (short)(x + 10), (short)(y + 10)); Fore(0x3000, 0x8800, 0xFFFF); PaintRect(&r);
    Fore(0, 0, 0); MoveTo((short)(x + 14), (short)(y + 10)); DrawString("\pfull speed");
    SetRect(&r, (short)(x + 80), (short)(y + 2), (short)(x + 90), (short)(y + 10)); Fore(0xFFFF, 0x9800, 0x0000); PaintRect(&r);
    Fore(0, 0, 0); MoveTo((short)(x + 94), (short)(y + 10)); DrawString("\phalf speed");
    MoveTo((short)(s->statusR.right - StringWidth("\pthe last 60 seconds, newest on the right")), (short)(y + 10));
    DrawString("\pthe last 60 seconds, newest on the right");
    /* the status */
    TextFont(kFontIDGeneva); TextSize(10); TextFace(bold);
    ToP(str, l1); MoveTo(x, (short)(y + 27)); DrawString(str);
    TextFace(0);
    ToP(str, l2); MoveTo(x, (short)(y + 41)); DrawString(str);
    ToP(str, l3); MoveTo(x, (short)(y + 55)); DrawString(str);
    SetRect(&r, x, (short)(y + 58), s->statusR.right, s->statusR.bottom);
    TETextBox(l4, Len(l4), &r, teFlushLeft);
    Restore(&ps);
}

static void DrawAbout(Store *s)
{
    PenSave ps;
    Save(&ps);
    TextFont(kFontIDGeneva); TextSize(10); TextFace(0);
    Fore(0, 0, 0);
    TETextBox(kAbout, Len(kAbout), &s->aboutR, teFlushLeft);
    Restore(&ps);
}

/* ----------------------------------------------------------------------------------------- the driver ---- */
static long Call(Store *s, long sel, long arg)
{
    if (!s->sh || !s->sh->panelCall) return -1;
    return CallUniversalProc((UniversalProcPtr)s->sh->panelCall, kPanelCallInfo, sel, arg);
}

static CsShared *FindDriver(char *why)
{
    SInt32 v = 0;
    CsShared *sh;
    OSErr e = Gestalt(kCsSelector, &v);
    char *p;
    if (e != noErr || v == 0) {
        p = Cat(why, "Gestalt 'AbCs' is not set (");
        if (e < 0) { *p++ = '-'; p = Dec(p, (UInt32)(-e)); } else p = Dec(p, (UInt32)e);
        Cat(p, "): it was not installed at start-up, or it stood down.");
        return NULL;
    }
    sh = (CsShared *)v;
    if (sh->magic != kCsSelector || sh->layout != kCsLayout || sh->size != sizeof(CsShared)) {
        Cat(why, "The driver running is not this panel's version: restart.");
        return NULL;
    }
    return sh;
}

/* ----------------------------------------------------------------------------------------- the window ---- */
static void ItemRect(DialogPtr dp, short item, Rect *r)
{
    DialogItemType t; Handle h;
    GetDialogItem(dp, item, &t, &h, r);
}

/* The dot on the choice and the buttons live; or, while the heat brake holds half speed (0.1d5), the dot on Half
 * speed and all three dimmed, so a click cannot seem to do nothing (a dimmed button takes no click). Run 50 showed
 * the dot on Full speed while the brake held the Mac at half. A click that came in just before the brake did is
 * still a choice made: the driver keeps it, and it comes back when the brake lets go (Hit, then here). */
static void SetRadios(Store *s)
{
    short k, dot;
    s->braked = BrakeHolds(s->sh);
    dot = s->braked ? (short)kCsModeHalf : s->mode;
    for (k = 0; k < kCsModeCount; k++) {
        DialogItemType t; Handle h; Rect r;
        GetDialogItem(s->dp, (short)(kItFull + k), &t, &h, &r);
        if (h) {
            SetControlValue((ControlHandle)h, (short)(k == dot));
            HiliteControl((ControlHandle)h, (short)(s->sh && s->active && !s->braked ? 0 : 255));
        }
    }
}

static void DrawAll(Store *s)
{
    SetPort((GrafPtr)s->dp);
    DrawDialog(s->dp);                                        /* the radio buttons */
    DrawAbout(s);
    DrawGraph(s);
    DrawStatus(s, true);
}

static Boolean OpenWindow(Store *s)
{
    Rect gr;
    OSErr e;
    long open;
    s->dp = GetNewDialog(kDlogID, NULL, (WindowPtr)-1L);
    if (!s->dp) return false;
    SetPort((GrafPtr)s->dp);
    s->active = true;
    s->sh = FindDriver(s->why);
    s->mode = (short)(s->sh && s->sh->mode < kCsModeCount ? (short)s->sh->mode : kCsModeFull);
    ItemRect(s->dp, kItAbout, &s->aboutR);
    ItemRect(s->dp, kItGraph, &s->graphR);
    ItemRect(s->dp, kItStatus, &s->statusR);
    SetRect(&gr, 0, 0, (short)(s->graphR.right - s->graphR.left), (short)(s->graphR.bottom - s->graphR.top));
    e = NewGWorld(&s->gw, 16, &gr, NULL, NULL, useTempMem);
    if (e != noErr || !s->gw) { s->gw = NULL; e = NewGWorld(&s->gw, 16, &gr, NULL, NULL, 0); }
    if (e != noErr) s->gw = NULL;
    SetRadios(s);
    s->lastHead = 0xFFFFFFFFUL;
    s->nextStatus = 0;
    s->nextMeasure = TickCount() + 30;
    open = kCsOpenApp;
    if ((((CGrafPtr)s->dp)->portVersion & 0xC000) == 0xC000) open |= kCsOpenColour;   /* the 'dctb' did its job */
    if (s->gw) open |= kCsOpenOffscreen;
    (void)Call(s, kCsCallOpen, open);                         /* logs the opening and what the window got */
    return true;
}

static void CloseWindowAndQuit(Store *s)
{
    if (s->dp) {
        (void)Call(s, kCsCallClose, 0);                       /* flushes the driver's log; nothing to check */
        if (s->gw) { DisposeGWorld(s->gw); s->gw = NULL; }
        DisposeDialog(s->dp);
        s->dp = NULL;
    }
    s->quit = true;
}

static void Idle(Store *s)
{
    UInt32 now = TickCount();
    CsShared *sh = s->sh;
    if (!s->dp) return;
    SetPort((GrafPtr)s->dp);
    if (sh) {
        if (sh->switches != s->lastSwitches || sh->clock != s->lastClock) {   /* measure again once it settles */
            s->lastSwitches = sh->switches; s->lastClock = sh->clock;
            s->nextMeasure = now + 30;
        }
        if ((SInt32)(now - s->nextMeasure) >= 0) {
            (void)Call(s, kCsCallMeasure, 0);                 /* the driver stores it in mhz10 and does not log it; 0 = disturbed */
            s->nextMeasure = now + 600;
        }
        if (sh->head != s->lastHead) { s->lastHead = sh->head; DrawGraph(s); }
        if (sh->mode != (UInt32)s->mode && sh->mode < kCsModeCount) { s->mode = (short)sh->mode; SetRadios(s); }
        else if (BrakeHolds(sh) != s->braked) SetRadios(s);   /* the brake came on or let go (0.1d5) */
    }
    if ((SInt32)(now - s->nextStatus) >= 0) { s->nextStatus = now + 20; DrawStatus(s, false); }
}

static void Hit(Store *s, short item)
{
    short k = (short)(item - kItFull);
    if (k < 0 || k >= kCsModeCount || !s->sh) return;
    if (Call(s, kCsCallSetMode, k) == 0) s->mode = k;
    SetRadios(s);
    s->nextMeasure = TickCount() + 30;
    DrawStatus(s, true);
}

static void SetActive(Store *s, Boolean on)
{
    s->active = on;
    if (s->dp) { SetPort((GrafPtr)s->dp); SetRadios(s); }
}

/* ------------------------------------------------------------------------------------------- menus ---- */
static void SetUpMenus(void)
{
    MenuHandle apple = NewMenu(kAppleMenuID, "\p\x14");
    MenuHandle file  = NewMenu(kFileMenuID, "\pFile");
    MenuHandle edit  = NewMenu(kEditMenuID, "\pEdit");
    if (apple) {
        AppendMenu(apple, "\pAbout CPU Speed;-");
        SetMenuItemText(apple, kAppleAbout, "\pAbout CPU Speed\xC9");   /* the ellipsis, through no metacharacter */
        AppendResMenu(apple, 'DRVR');
        InsertMenu(apple, 0);
    }
    if (file) { AppendMenu(file, "\pClose/W;-;Quit/Q"); InsertMenu(file, 0); }
    if (edit) {                                               /* for desk accessories: this panel edits nothing */
        AppendMenu(edit, "\pUndo/Z;-;Cut/X;Copy/C;Paste/V;Clear");
        InsertMenu(edit, 0);
    }
#if CS_TEST_MENU
    {   /* development builds: the heat brake test (the driver's kCsCallHeatTest) */
        MenuHandle test = NewMenu(kTestMenuID, "\pTest");
        if (test) { AppendMenu(test, "\pHeat Brake Test"); InsertMenu(test, 0); }
    }
#endif
    DrawMenuBar();
}

/* Before a menu is pulled down or a command key looked up: the Test menu's item follows the driver. */
static void AdjustMenus(Store *s)
{
#if CS_TEST_MENU
    MenuHandle m = GetMenuHandle(kTestMenuID);
    if (m) {
        if (s->sh && (s->sh->heat & kCsHeatFound)) EnableItem(m, kTestBrake); else DisableItem(m, kTestBrake);
        CheckItem(m, kTestBrake, (Boolean)(s->sh && (s->sh->heat & kCsHeatTest)));
    }
#else
    (void)s;
#endif
}

/* --------------------------------------------------------------------------------------- About ---- */
/* About CPU Speed: the About window of my AirPort Extreme panel (MacOS9-AirPort-Extreme),
 * with this panel's own icon (make-icon.py's family at 128, cpuspeed_about_icon.r) and its own words. A
 * movable-modal window with an event loop of its own, built in code (no DLOG); behind it the panel's graph keeps
 * moving. The well holds what the panel does, then (since 0.1d3) a brief paragraph on
 * the heat brake, then on a line of its own a sentence recommending the CPU Temperature Monitor
 * (no full stop). What Automatic does is in the panel's window, so not here. The well is taller than
 * the AirPort's (bottom 214) to hold them; the copyright line, OK and the window's foot keep their distances from
 * its bottom, kAboutBoxB. */
#define kAboutW     476
#define kAboutBoxB  263                   /* the well's bottom; 214 in 0.1d2, as the AirPort's. Measured in QEMU (0.1d3's
                                           * first build, 250, cut the last line off): Geneva 10 lines are 13 px apart
                                           * from the text's top at 84, and the text is 13 lines (5, an empty one, 5, an
                                           * empty one, 1), so it ends at 84 + 169 = 253; 10 px of inset below it */
#define kAboutH     (kAboutBoxB + 72)     /* the copyright 18 below the well, OK 24 to 44 below, the foot 28 under OK */
#define kAboutTextL 66                    /* the name and the well share this left edge; the icon is left of it */
#define kAboutBoxR  456                   /* 20 px from the window's right edge */

/* Geneva 10 in a 370-pixel column: each CR ends a line, so "\r\r" leaves one empty line between the parts. A longer
 * text needs kAboutBoxB moved: 13 px a line.
 *
 * 1.1: the words follow the Mac the driver found (the block's machine). The PowerBook5,4's are 1.0's exactly, the
 * 13 lines measured in QEMU. The iBook's say it has no heat brake yet. Any other Mac (QEMU's, so its screenshot
 * shows these) gets both Macs named. Why the iBook's fit without a screenshot of their own: their first part is the
 * other Macs' with words taken out ("the 15-inch PowerBook G4 (PowerBook5,4) and"), and word wrap that fills each
 * line in turn can only lose lines when words go, so it is at most as long; their second part is about 140
 * characters, 3 lines at the most at the 60 to 65 characters a line that the PowerBook's text measured; with the
 * last line, at most 12 of the well's 13. */
#define kAboutPart1 \
    " on Mac OS 9. Choose full speed, half speed or Automatic in this control panel, and watch the processor's " \
    "load on its live graph. Your choice is applied at every start-up, and is stored in \322CPU Speed " \
    "Preferences\323 in the Preferences folder.\r\r"
#define kAboutLast "Recommended to be used in combination with the CPU Temperature Monitor"
static const char kAboutPB54[] =
    "Processor speed control for the 15-inch PowerBook G4 (PowerBook5,4)" kAboutPart1
    "Like Mac OS X on this PowerBook, CPU Speed has a heat brake: once a temperature sensor under the processor or "
    "the power supply reaches its limit, the processor runs at half speed, whatever the setting, until each sensor "
    "that did so has cooled 2 " DEG "C below its limit. The line under the graph shows the readings and the "
    "limits.\r\r" kAboutLast;
static const char kAboutPB67[] =
    "Processor speed control for the iBook G4, Mid 2005 (PowerBook6,7)" kAboutPart1
    "CPU Speed has no heat brake on this iBook yet: it keeps the speed you choose, however warm the iBook gets. "
    "Half speed and Automatic run it cooler.\r\r" kAboutLast;
static const char kAboutOther[] =
    "Processor speed control for the 15-inch PowerBook G4 (PowerBook5,4) and the iBook G4, Mid 2005 "
    "(PowerBook6,7)" kAboutPart1
    "On the PowerBook, as Mac OS X does there, CPU Speed has a heat brake: the processor runs at half speed while "
    "a temperature sensor is over its limit.\r\r" kAboutLast;

/* the words for the Mac the driver found; with no driver, the other Macs' */
static const char *AboutText(const Store *s)
{
    UInt32 m = s->sh ? s->sh->machine : kCsMacOther;
    return m == kCsMacPB54 ? kAboutPB54 : m == kCsMacPB67 ? kAboutPB67 : kAboutOther;
}

static short ScreenDepth(void)
{
    GDHandle gd = GetMainDevice();
    return (gd != NULL && (*gd)->gdPMap != NULL) ? (*(*gd)->gdPMap)->pixelSize : 8;
}

/* The AirPort panel's (and the Bluetooth panel's) lesson: ask the theme for the color, but erase with plain
 * QuickDraw, because SetThemeBackground once returned noErr and painted nothing. */
static void ErasePlatinum(const Rect *r)
{
    RGBColor c;
    if (GetThemeBrushAsColor(kThemeBrushDialogBackgroundActive, ScreenDepth(), true, &c) != noErr)
        c.red = c.green = c.blue = 0xDDDD;                    /* no theme: Platinum's grey */
    RGBBackColor(&c);
    EraseRect(r);
}

static void DrawAboutContent(WindowPtr w, ControlHandle ok, const char *desc)
{
    Rect box, ir, tr;
    RGBColor saveBk;
    Str255 t;
    SetPort(w);
    ErasePlatinum(&w->portRect);

    SetRect(&ir, 18, 16, 50, 48);                             /* the panel's own icon, left of the column */
    if (PlotIconID(&ir, kAlignNone, kTransformNone, kAboutIconID) != noErr) FrameRect(&ir);

    TextFont(systemFont); TextSize(24); TextFace(0);          /* the name: Charcoal 24, plain */
    MoveTo(kAboutTextL, 42); DrawString("\pCPU Speed");
    TextSize(12);                                             /* the version: Charcoal 12 */
    ToP(t, "Version " CS_VERSION);
    MoveTo(kAboutTextL, 62); DrawString(t);

    /* the framed white well: the background stays white until the text is drawn, or TETextBox stamps the grey
     * back in behind each run of text (the Bluetooth About's note) */
    SetRect(&box, kAboutTextL, 74, kAboutBoxR, kAboutBoxB);
    GetBackColor(&saveBk);
    BackColor(whiteColor);
    EraseRect(&box);
    FrameRect(&box);
    TextFont(applFont); TextSize(10); TextFace(0);
    tr = box; InsetRect(&tr, 10, 10);
    TETextBox(desc, Len(desc), &tr, teFlushDefault);
    RGBBackColor(&saveBk);

    TextFont(applFont); TextSize(10); TextFace(0);            /* the copyright line, in the body's face */
    MoveTo(kAboutTextL, kAboutBoxB + 18); DrawString("\pCopyright \251 2026 UnexpectedBomb");

    if (ok) Draw1Control(ok);                                 /* last, so its default ring is not painted over */
}

static void DoAbout(Store *s)
{
    Rect r, okr;
    WindowPtr w;
    EventRecord e;
    ControlHandle ok = NULL;
    Boolean go = true;

    SetRect(&r, 0, 0, kAboutW, kAboutH);
    OffsetRect(&r, (short)((qd.screenBits.bounds.right - kAboutW) / 2), (short)((qd.screenBits.bounds.bottom - kAboutH) / 3));
    w = NewCWindow(NULL, &r, "\pAbout CPU Speed", true, movableDBoxProc, (WindowPtr)-1L, false, 0);
    if (!w) { SysBeep(10); return; }
    SetPort(w);
    (void)SetThemeWindowBackground(w, kThemeBrushDialogBackgroundActive, false);   /* ErasePlatinum paints anyway */
    SetRect(&okr, 386, kAboutBoxB + 24, 456, kAboutBoxB + 44);
    ok = NewControl(w, &okr, "\pOK", true, 0, 0, 1, kControlPushButtonProc, 0);
    if (ok) {
        Boolean isDef = true;
        (void)SetControlData(ok, kControlEntireControl, kControlPushButtonDefaultTag, sizeof isDef, (Ptr)&isDef);
    }
    DrawAboutContent(w, ok, AboutText(s));

    while (go && !s->quit) {
        if (WaitNextEvent(mDownMask | keyDownMask | autoKeyMask | updateMask | activMask | highLevelEventMask, &e,
                          kSleepTicks, NULL)) {
            switch (e.what) {
            case updateEvt:
                if ((WindowPtr)e.message == w) { BeginUpdate(w); DrawAboutContent(w, ok, AboutText(s)); EndUpdate(w); }
                else if (s->dp && (WindowPtr)e.message == (WindowPtr)s->dp) {
                    BeginUpdate((WindowPtr)s->dp); DrawAll(s); EndUpdate((WindowPtr)s->dp);
                }
                break;
            case activateEvt:
                if ((WindowPtr)e.message == w) {
                    SetPort(w);
                    if (ok) HiliteControl(ok, (short)((e.modifiers & activeFlag) ? 0 : 255));
                } else if (s->dp && (WindowPtr)e.message == (WindowPtr)s->dp)
                    SetActive(s, (Boolean)((e.modifiers & activeFlag) != 0));
                break;
            case keyDown:
            case autoKey: {
                unsigned char c = (unsigned char)(e.message & charCodeMask);
                if (c == '\r' || c == 3 || c == 0x1B || ((e.modifiers & cmdKey) && c == '.')) go = false;
                break; }
            case mouseDown: {
                WindowPtr hw;
                short part = FindWindow(e.where, &hw);
                if (part == inDrag && hw == w) DragWindow(w, e.where, &qd.screenBits.bounds);
                else if (part == inContent && hw == w) {
                    ControlHandle cc;
                    Point p = e.where;
                    SetPort(w);
                    GlobalToLocal(&p);
                    if (FindControl(p, w, &cc) && cc == ok && TrackControl(cc, p, NULL) != 0) go = false;
                } else SysBeep(1);                            /* a movable modal: the rest waits */
                break; }
            case kHighLevelEvent:
                (void)AEProcessAppleEvent(&e);                /* the Finder's quit: AeQuit closes the panel */
                break;
            }
        }
        if (!s->quit) Idle(s);                                /* the graph keeps moving behind */
    }
    DisposeWindow(w);                                         /* and its OK button */
    if (s->dp) { SetPort((GrafPtr)s->dp); InvalRect(&((GrafPtr)s->dp)->portRect); }
}

static void DoMenu(Store *s, long choice)
{
    short menu = (short)(choice >> 16), item = (short)(choice & 0xFFFF);
    if (menu == kAppleMenuID) {
        if (item == kAppleAbout) DoAbout(s);
        else {
            Str255 name;
            GetMenuItemText(GetMenuHandle(kAppleMenuID), item, name);
            (void)OpenDeskAcc(name);                          /* a desk accessory's number: nothing to check */
        }
    } else if (menu == kFileMenuID) {
        if (item == kFileClose || item == kFileQuit) CloseWindowAndQuit(s);
    } else if (menu == kEditMenuID) {
        (void)SystemEdit((short)(item - 1));                  /* a desk accessory's edit, or nothing */
    }
#if CS_TEST_MENU
    else if (menu == kTestMenuID && item == kTestBrake && s->sh) {
        long on = (s->sh->heat & kCsHeatTest) ? 0 : 1;
        if (Call(s, kCsCallHeatTest, on) != noErr) SysBeep(10);   /* -1: no readings to set limits from */
        if (s->dp) { SetPort((GrafPtr)s->dp); DrawStatus(s, true); }
    }
#endif
    HiliteMenu(0);
}

/* ------------------------------------------------------------------------------------- Apple events ---- */
static pascal OSErr AeOpenApp(const AppleEvent *e, AppleEvent *r, long ref) { (void)e; (void)r; (void)ref; return noErr; }
static pascal OSErr AeOpenDocs(const AppleEvent *e, AppleEvent *r, long ref) { (void)e; (void)r; (void)ref; return noErr; }
static pascal OSErr AePrintDocs(const AppleEvent *e, AppleEvent *r, long ref)
{
    (void)e; (void)r; (void)ref;
    return errAEEventNotHandled;
}
static pascal OSErr AeQuit(const AppleEvent *e, AppleEvent *r, long ref)
{
    (void)e; (void)r; (void)ref;
    CloseWindowAndQuit(&gS);
    return noErr;
}

static void InstallAppleEvents(void)
{
    /* Each install's error is ignored on purpose: without one, the Finder's Quit (shut down, restart) falls back
     * to File > Quit, which this panel also has. */
    (void)AEInstallEventHandler(kCoreEventClass, kAEOpenApplication, NewAEEventHandlerUPP(AeOpenApp), 0, false);
    (void)AEInstallEventHandler(kCoreEventClass, kAEOpenDocuments, NewAEEventHandlerUPP(AeOpenDocs), 0, false);
    (void)AEInstallEventHandler(kCoreEventClass, kAEPrintDocuments, NewAEEventHandlerUPP(AePrintDocs), 0, false);
    (void)AEInstallEventHandler(kCoreEventClass, kAEQuitApplication, NewAEEventHandlerUPP(AeQuit), 0, false);
}

/* -------------------------------------------------------------------------------------------- main ---- */
static void DoMouseDown(Store *s, EventRecord *ev)
{
    WindowPtr w;
    short part = FindWindow(ev->where, &w);
    switch (part) {
    case inMenuBar:
        AdjustMenus(s);
        DoMenu(s, MenuSelect(ev->where));
        break;
    case inSysWindow:
        SystemClick(ev, w);
        break;
    case inDrag:
        if (w == (WindowPtr)s->dp) DragWindow(w, ev->where, &qd.screenBits.bounds);
        break;
    case inGoAway:
        if (w == (WindowPtr)s->dp && TrackGoAway(w, ev->where)) CloseWindowAndQuit(s);
        break;
    case inContent:
        if (w == (WindowPtr)s->dp) {
            if (w != FrontWindow()) SelectWindow(w);
            else {
                DialogPtr hitDp;
                short item;
                if (DialogSelect(ev, &hitDp, &item) && hitDp == s->dp) Hit(s, item);
            }
        }
        break;
    default:
        break;
    }
}

int main(void)
{
    Store *s = &gS;
    EventRecord ev;
    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(NULL);
    InitCursor();
    FlushEvents(everyEvent, 0);
    InstallAppleEvents();
    SetUpMenus();
    if (!OpenWindow(s)) { SysBeep(10); return 0; }

    while (!s->quit) {
        if (WaitNextEvent(everyEvent, &ev, kSleepTicks, NULL)) {
            switch (ev.what) {
            case mouseDown:
                DoMouseDown(s, &ev);
                break;
            case keyDown:
            case autoKey:
                if (ev.modifiers & cmdKey) { AdjustMenus(s); DoMenu(s, MenuKey((char)(ev.message & charCodeMask))); }
                break;
            case updateEvt:
                if ((WindowPtr)ev.message == (WindowPtr)s->dp) {
                    BeginUpdate((WindowPtr)s->dp);
                    DrawAll(s);
                    EndUpdate((WindowPtr)s->dp);
                }
                break;
            case activateEvt:
                if ((WindowPtr)ev.message == (WindowPtr)s->dp) SetActive(s, (Boolean)((ev.modifiers & activeFlag) != 0));
                break;
            case osEvt:
                if (((ev.message >> 24) & 0xFF) == suspendResumeMessage)
                    SetActive(s, (Boolean)((ev.message & resumeFlag) != 0));
                break;
            case kHighLevelEvent:
                (void)AEProcessAppleEvent(&ev);               /* the handlers above report their own results */
                break;
            default:
                break;
            }
        }
        if (!s->quit) Idle(s);
    }
    return 0;
}

/* cpuspeed.r -- the CPU Speed control panel (type 'APPC', creator 'AbCs'), one file in the Control Panels folder.
 * Written 2026-12-19 for run 47.
 *
 * An application control panel, as Apple's own Mouse, Keyboard, Memory and General Controls are in OS 9: the panel
 * is a PowerPC application in the data fork ('cfrg' 0), so it runs as its own process and sleeps between updates.
 * The first build was a classic 'cdev', which in QEMU kept the processor 100% busy while it was open, as Apple's
 * Numbers does (cpuspeed_app.c's header has the measurement).
 *
 *   'INIT' (128)  cpuspeed_init.flt, the 68K INIT the Start Manager runs at start-up (it runs the INITs of control
 *                 panels, application ones included: Apple's Mouse carries INIT 29, Memory INIT 1); it loads
 *                 'PPC ' (128) and calls its InstallMe
 *   'PPC ' (128)  cpuspeed_resident.pef, the resident PowerPC driver: the switch, Automatic, the graph's samples,
 *                 the sleep proc, the log and the preferences
 *   data fork     cpuspeed_app.pef, the panel's window (build-cpuspeed.sh: Rez --data)
 *
 * The 'vers' numbers and strings come from cpuspeed_ver.h, the C sources' own, so Get Info and the log agree. The
 * Finder icon is a hand-drawn family at -16455 (cpuspeed_icon.r, since 0.1d2; build-cpuspeed.sh sets
 * hasCustomIcon); the About window's icon is make-icon.py's family at 128 (cpuspeed_about_icon.r), which was the
 * Finder icon in 0.1d1.
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include "Retro68.r"
#include "Types.r"
#include "Balloons.r"
#include "Finder.r"
#include "Processes.r"
#include "CodeFragments.r"
#include "cpuspeed_ver.h"
#include "cpuspeed_icon.r"
#include "cpuspeed_about_icon.r"

type 'INIT' {
	RETRO68_CODE_TYPE
};

resource 'INIT' (128, locked) {
	dontBreakAtEntry, $$read("cpuspeed_init.flt");
};

data 'PPC ' (128) {
	$$read("cpuspeed_resident.pef")
};

/* The panel's code: all of the data fork (Retro68's RetroPPCAPPL.r, with this panel's name). */
resource 'cfrg' (0) {
	{
		kPowerPCCFragArch, kIsCompleteCFrag, kNoVersionNum, kNoVersionNum,
		kDefaultStackSize, kNoAppSubFolder,
		kApplicationCFrag, kDataForkCFragLocator, kZeroOffset, kCFragGoesToEOF,
		"CPU Speed"
	}
};

/* RetroPPCAPPL.r's SIZE, but: suspend and resume events, null events in the background (the graph keeps moving
 * behind other windows), and Apple events (the Finder's quit at shut-down). */
resource 'SIZE' (-1) {
	reserved,
	acceptSuspendResumeEvents,
	reserved,
	canBackground,
	needsActivateOnFGSwitch,
	backgroundAndForeground,
	dontGetFrontClicks,
	ignoreChildDiedEvents,
	is32BitCompatible,
	isHighLevelEventAware,
	onlyLocalHLEvents,
	notStationeryAware,
	dontUseTextEditServices,
	reserved,
	reserved,
	reserved,
	384 * 1024,
	256 * 1024
};

/* The window: the first build's control panel layout, moved left by the 88 pixels the Control Panel shell kept;
 * 14 pixels taller in 0.1d2 for the heat brake's status line. */
resource 'DLOG' (128) {
	{60, 60, 348, 446},
	noGrowDocProc,
	visible,
	goAway,
	0x0,
	128,
	"CPU Speed",
	noAutoCenter
};

/* An empty 'dctb' makes GetNewDialog build a colour port (CGrafPort), which the green graph and the blue and orange
 * bar need: without one the window could be a basic GrafPort, drawn in the eight old QuickDraw colours. The same
 * idiom as client/app.r. The 'dlgx' asks for the theme's own background, as Apple's control panels have. */
resource 'dctb' (128) {
	{}
};

resource 'dlgx' (128) {
	versionZero {
		0x00000001              /* kDialogFlagsUseThemeBackground */
	}
};

resource 'DITL' (128) {
	{
		{12, 12, 30, 144},    RadioButton { enabled, "Full speed" },
		{32, 12, 50, 144},    RadioButton { enabled, "Half speed" },
		{52, 12, 70, 144},    RadioButton { enabled, "Automatic" },
		{12, 152, 70, 374},   UserItem { disabled },     /* what Automatic does, drawn in Geneva 10 */
		{78, 12, 189, 372},   UserItem { disabled },     /* the graph: 60 points x 6 px, plot 100 + gap 3 + bar 8 */
		{194, 12, 280, 374},  UserItem { disabled }      /* the legend, the status and the heat brake */
	}
};

/* About CPU Speed is a window built in code (cpuspeed_app.c DoAbout), as the AirPort Extreme panel's is: no ALRT. */

resource 'vers' (1, "CPU Speed") {
	CS_VERS_MAJOR,
	CS_VERS_MINOR,
	CS_VERS_STAGE,
	CS_VERS_REV,
	verUS,
	CS_VERSION,
	CS_VERS_LONG
};

/* The description, since 2026-12-26: what Extensions Manager shows under "Show Item Information" and Balloon Help over
 * the file. 'hfdr' -5696 (kHMHelpID), one string, laid out as ATI's own extensions have it: at most 255 characters (this
 * is 254), the file's name first, no version, and \r for a new line (Rez makes \n a line feed). build-cpuspeed.sh checks
 * it with check-desc.py. */
resource 'hfdr' (-5696, purgeable) {
	HelpMgrVersion, hmDefaultOptions, 0, 0,
	{
		HMStringItem {
			"CPU Speed\r\rRuns the processor at full or half speed, or switches automatically as the work needs, and graphs "
			"its load. For the 15-inch PowerBook G4 (PowerBook5,4), where it also slows a processor that is too hot, and "
			"the iBook G4 Mid 2005 (PowerBook6,7)."
		}
	}
};

/* cpuspeed_ver.h -- the CPU Speed control panel's version and names, read by the C sources (68K and PowerPC) and by
 * cpuspeed.r (Rez), so the log's banner and Get Info cannot disagree. 1.0 (2026-12-20, after run 51) is the first
 * release. Its stage is final, so the panel has no Test menu (CS_TEST_MENU, cpuspeed_app.c); the development builds
 * before it (0.1d1 to 0.1d5, runs 47 to 51) had one, for the heat brake test. Every build logs every speed change;
 * the log starts over once it passes 2 MB (cpuspeed_init.c). The About window shows "Version " CS_VERSION only.
 *
 * 1.1 (2026-12-23) adds the iBook G4 Mid 2005 (PowerBook6,7): its About names the Mac it runs on
 * (the block's machine, cpuspeed_shared.h), and on a Mac with no heat table the log lists the temperature chip's
 * sensors from the device tree. The speed switching is 1.0's, unchanged. From 1.1 Get Info's long string is the
 * number alone, in every build, QEMU's included (checked by
 * scripts/check-vers.py in build-cpuspeed.sh). What a build is goes in its log's first line (CS_BUILD_TAG).
 * CS_QTEST is QEMU's build (build-cpuspeed.sh qtest: stand-in sensors), never a Mac's; its banner says so.
 *
 * 1.2 (2026-12-28) has the heat brake on every laptop whose speed it can switch (PowerBook5,4 to 5,7, 6,4, 6,5, 6,7 and
 * 6,8), each with Mac OS X's limits for that model; pairs the limits with the chip's registers as Mac OS X does (1.0
 * and 1.1 had the PowerBook5,4's first two the other way round: 76 and 75 C); and reads the ADT7467 as well as the
 * ADT7460 (cpuspeed_heat.h). The speed switching, the graph and the brake's rule are 1.0's, unchanged. */
#define CS_VERSION     "1.2"
#define CS_VERS_MAJOR  0x01
#define CS_VERS_MINOR  0x20                 /* BCD: the minor digit high, the bug-fix digit low (1.2 = 1.2.0) */
#define CS_VERS_STAGE  release              /* 0x80; Retro68's multiversal 'vers' type has no "final" */
#define CS_VERS_STAGE_BYTE 0x80
#define CS_VERS_REV    0
#define CS_VERS_LONG   CS_VERSION
#define CS_FILE_NAME   "CPU Speed"
#define CS_LOG_NAME    "CPU Speed Log"
#define CS_PREFS_NAME  "CPU Speed Preferences"
#ifdef CS_QTEST
#define CS_BUILD_TAG   "QTEST: QEMU ONLY, NEVER FOR A MAC"
#else
#define CS_BUILD_TAG   "release"
#endif

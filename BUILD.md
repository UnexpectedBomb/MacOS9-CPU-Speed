# Building CPU Speed

## What you need

- A Mac running macOS, with [Retro68](https://github.com/autc04/Retro68) built for **both** targets, PowerPC and 68K. The scripts
  expect the source in `~/Retro68` and the build in `~/Retro68-build`, the PowerPC compiler in `toolchain/` and the 68K one in
  `toolchain-m68k/`. Retro68 puts both into `toolchain/`, so give that folder its second name once:
  `ln -s toolchain ~/Retro68-build/toolchain-m68k`. The release was built with GCC 12.2.0 from Retro68's commit 83b9c8d2c5.
  Retro68 of December 2026 has GCC 16.1, which I have not tried.
- With Homebrew's Boost 1.90 that commit stops at once, because Boost has no separate `system` library any more. Take the word
  `system` out of the line `find_package(Boost COMPONENTS ...)` in the `CMakeLists.txt` of Retro68's `ConvertObj`, `PEFTools`,
  `ResourceFiles` and `Rez`.
- Apple's Universal Interfaces 3.4, put into Retro68 before it is built (Retro68's README says how). The interfaces that come
  with Retro68 lack some of the headers used here, such as `NameRegistry.h` and `DriverServices.h`.
- CMake 3.13 or later, and Python 3.

## Build

```bash
src/cpu-speed/build-cpuspeed.sh
```

The result is `src/cpu-speed/build/normal/CPU Speed.bin`, a MacBinary file to copy to the Mac and expand with StuffIt Expander. The
script stops at a compiler warning, at the first failure, and when the finished file's name, type, version, description or icon is not
what it should be.

`build-cpuspeed.sh qtest NN` makes a variant for the emulator QEMU, with made-up temperatures and the limits of the PowerBook N,N (54 is the
PowerBook5,4). Never install that one on a Mac.

## Checks

Mac OS 9 hangs when a program calls the File Manager or asks for memory from an interrupt. `irq-audit.py` follows every call from the
routines that run at interrupt level, and names each one that must not be made there. The build runs it, and stops if it finds one.

The rules (when to switch, in which order, when to brake) are in `cpuspeed_logic.h` and `cpuspeed_heat.h`, which need no Mac. I test
them against Apple's own functions, written again line by line. Those are under Apple's license, so the tests are not here, and the
script says "(not in this copy)" where it would run them.

## Reproducing the release

| release file | bytes | md5 |
|---|---|---|
| `CPUSpeed_1.2.bin` | 201,472 | `88dbc5158c03b1af7d8a89d028fa117e` |

Your build has another md5. It differs in these things only:

- the date and time of the build, in the program and in the MacBinary header;
- the paths of two source files of Retro68's C library, `dtoa.c` and `mprec.c`, which the compiler leaves in the program. In the release,
  the name of the account they were built under is replaced by a neutral word of the same length.

## Source

| file | what it is |
|---|---|
| `src/cpu-speed/cpuspeed_init.c` | the 68K INIT that Mac OS 9 runs at startup: it opens the log and starts the driver |
| `src/cpu-speed/cpuspeed_resident.c` | the driver that stays: the load, the switch, the heat brake, the log and the preferences |
| `src/cpu-speed/cpuspeed_logic.h`, `cpuspeed_heat.h` | the rules for the switch and for the heat brake, without hardware or Mac OS |
| `src/cpu-speed/cpuspeed_nk.h` | the calls to the NanoKernel, among them the one that the ROM file adds |
| `src/cpu-speed/cpuspeed_app.c` | the control panel's window |
| `src/cpu-speed/cpuspeed_shared.h` | what the driver and the window share |
| `src/cpu-speed/cpuspeed.r`, `cpuspeed_ver.h` | the resources, and the version |
| `src/cpu-speed/cpuspeed_icon.r` | the Finder icon |
| `src/cpu-speed/cpuspeed_about_icon.r`, `make-icon.py` | the About window's icon, and the script that draws it |
| `src/cpu-speed/build-cpuspeed.sh`, `CMakeLists.txt` | the build |
| `src/cpu-speed/cpuspeed_resident.exp` | the three names that the driver exports |
| `src/cpu-speed/irq-audit.py` | the check of what runs at interrupt level |
| `src/keywest/keywest_i2c.h` | reads and writes on the KeyWest I2C bus, ported from Linux |
| `scripts/` | the build's helpers and checks |

The call that my ROM files add to the NanoKernel is described in `cpuspeed_nk.h`. Its code is in the ROM builder in
[MacOS9-G4-Laptop-ROMs](https://github.com/UnexpectedBomb/MacOS9-G4-Laptop-ROMs).

## Reading the comments

- **Numbered runs,** such as "run 48", are tests on my hardware. "The AlBook" is the PowerBook5,4, and "the iBook" the PowerBook6,7.
- **"r3s4fdgk"** is the ROM file for AlBooks, `MacOSROM_AlBook_1.0.bin`.
- **Tests** that the comments name (`test/` and `scripts/qemu-cpuspeed-panel-test.py`) are not in this copy.
- **Keyboard Light, Sleep Trace, Sleep Assistant, AlBook Probe, SensorProbe, R3xx CPU Probe, NECQuiet and CPU Temp** are other programs of
  mine, and `client/app.r` is a file of another one. Keyboard Light is the first name of Keyboard Backlight Extension, and CPU Temp is
  CPUTempCSM. Some are in [my other repositories](https://github.com/UnexpectedBomb?tab=repositories), and some were only for tests.
- **[measured]** means seen in a log, and **[read]** seen in code.

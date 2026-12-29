# Notices

CPU Speed is under the GNU General Public License, version 2 or, at your option, any later version; see [LICENSE](LICENSE).

Copyright (c) 2026 UnexpectedBomb, except for the part below.

## Linux: the I2C bus

`src/keywest/keywest_i2c.h` reads and writes on Apple's KeyWest I2C controllers. Its two central functions are ported from Linux v6.12,
[arch/powerpc/platforms/powermac/low_i2c.c](https://github.com/torvalds/linux/blob/v6.12/arch/powerpc/platforms/powermac/low_i2c.c):

```text
SPDX-License-Identifier: GPL-2.0-or-later

Copyright (C) 2003-2005 Ben. Herrenschmidt (benh@kernel.crashing.org)
```

The file says what was changed, and when.

## References

These were read to learn how the hardware and Mac OS work. None of their code is here:

- **The order of the switch:** Linux's `drivers/cpufreq/pmac32-cpufreq.c`, and the words `set-dfs-high` and `set-dfs-low` of the Mac's own firmware.
- **Automatic's rule:** Apple's
  [DynamicPowerStep](https://github.com/apple-oss-distributions/DynamicPowerStep) 1.4.0.
- **The heat brake's rule and its limits:** Apple's
  [AppleMacRISC2PE](https://github.com/apple-oss-distributions/AppleMacRISC2PE) 180.0.12 and 187.0.5,
  [AppleMacRISC4PE](https://github.com/apple-oss-distributions/AppleMacRISC4PE) 186.3.1, and
  [AppleHWSensor](https://github.com/apple-oss-distributions/AppleHWSensor) 155.0.2.
- **The chips with the temperature sensors:** Apple's [AppleFan](https://github.com/apple-oss-distributions/AppleFan) 109.2.3 and 110.3.1, and
  the [data sheet of the ADT7467](https://www.onsemi.com/pdf/datasheet/adt7467-d.pdf).
- **The NanoKernel's calls:** Elliot Nunn's [NanoKernel](https://github.com/elliotnunn/NanoKernel) source.
- **How Mac OS gives a driver its time:** `DeskMgr.a` in the System 7.1-era sources in Elliot Nunn's
  [boot3](https://github.com/elliotnunn/boot3), and Elliot Nunn's [classicvirtio](https://github.com/elliotnunn/classicvirtio).

## The icon

The Finder icon shows this control panel's own graph, in a window with a slider under it like the ones in the icons of Mac OS 9's own control
panels.

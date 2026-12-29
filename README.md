# MacOS9-CPU-Speed

**A Mac OS 9 control panel that runs the processor of a PowerBook G4 or iBook G4 at full or half speed, or switches automatically, and shows
its load.** The PowerPC 7447A in these laptops can run at half its speed, at a lower voltage. Mac OS X uses that whenever the Mac has
little to do, helping the laptop stay cooler. Mac OS 9 does not know this processor and never switches it. CPU Speed does.

> **CPU Speed needs a Mac OS ROM file that is made for it.** With any other ROM file it shows the processor's load, but cannot switch
> the speed. Mine for the PowerBook5,4 and the PowerBook6,7 are in
> [MacOS9-G4-Laptop-ROMs](https://github.com/UnexpectedBomb/MacOS9-G4-Laptop-ROMs).

> **Status: 1.1, the first public release.** It works on real hardware, on two laptops running Mac OS 9.2.2. The iBook runs this
> version. The PowerBook ran the last test version before it, whose speed switch and heat brake are the same. It is a hobby project,
> offered as-is.

## Compatible Macs

Every G4 laptop that Apple made for Mac OS X only, from 2003 on, has two processor speeds. As far as I could find out, all but the
PowerBook5,1 start at the slower one, and Mac OS 9 leaves them there. With my ROM file, CPU Speed switches those marked Tested, and should
switch those marked Expected. Their slower speed is exactly half.

| Laptop | Model identifier | Full speed | Slow speed | Compatiblity |
|---|---|---|---|---|
| PowerBook G4 15-inch, 2004 | PowerBook5,4 | 1.5 GHz | 750 MHz | **Tested,** works |
| iBook G4 14-inch, mid 2005 | PowerBook6,7 | 1.42 GHz | 710 MHz | **Tested,** works |
| PowerBook G4 15-inch, 2004 | PowerBook5,4 | 1.33 GHz | 667 MHz | **Expected** |
| PowerBook G4 17-inch, 2004 | PowerBook5,5 | 1.5 GHz | 750 MHz | **Expected** |
| PowerBook G4 15-inch, early 2005 | PowerBook5,6 | 1.5 or 1.67 GHz | 750 or 833 MHz | **Expected** |
| PowerBook G4 17-inch, early 2005 | PowerBook5,7 | 1.67 GHz | 833 MHz | **Expected** |
| PowerBook G4 12-inch, 2004 | PowerBook6,4 | 1.33 GHz | 667 MHz | **Expected** |
| PowerBook G4 12-inch, 2005 | PowerBook6,8 | 1.5 GHz | 750 MHz | **Expected** |
| iBook G4 12- and 14-inch, 2004 | PowerBook6,5 | 1.07 (sold as 1 GHz), 1.2 or 1.33 GHz | 533, 600 or 667 MHz | **Expected** |
| iBook G4 12-inch, mid 2005 | PowerBook6,7 | 1.33 GHz | 667 MHz | **Expected** with my ROM file, but see below |
| PowerBook G4 15- and 17-inch, late 2005 | PowerBook5,8 and 5,9 | 1.67 GHz | 833 MHz | No. I know of nobody who got Mac OS 9 to start on them |
| PowerBook G4 15-inch, late 2003 | PowerBook5,2 | 1.0 or 1.25 GHz | about 610 or 770 MHz | No, older processor |
| PowerBook G4 17-inch, late 2003 | PowerBook5,3 | 1.33 GHz | about 815 MHz | No, older processor |
| PowerBook G4 12-inch, late 2003 | PowerBook6,2 | 1.0 GHz | about 765 MHz | No, older processor. [NV34 CPU](https://github.com/matrasoriginal/macos9-nv34-driver) brings it to about 905 MHz |
| iBook G4 12- and 14-inch, late 2003 | PowerBook6,3 | 800 MHz, 933 MHz or 1.0 GHz | about 610, 715 or 765 MHz | No, older processor |
| PowerBook G4 12-inch, early 2003 | PowerBook6,1 | 867 MHz | 533 MHz | No, older processor |
| PowerBook G4 17-inch, early 2003 | PowerBook5,1 | 1.0 GHz | 667 MHz | No, and not needed: it starts at full speed |

**Tested** means that I ran it on that laptop. **Expected** means that I don't have any reported confirmation of it working, but the laptop has the same
processor and switches it in the same way.

**To find the model identifier,** choose About This Mac from the Apple menu in Mac OS X, and click More Info. It is in the hardware
overview, in the line Model Identifier or Machine Model. An iBook G4 calls itself PowerBook6,3, 6,5 or 6,7.

- **The ROM file:** on a PowerBook, CPU Speed needs my ROM file for the PowerBook5,4, and on an iBook the one for the iBook.
  [This table](https://github.com/UnexpectedBomb/MacOS9-G4-Laptop-ROMs#which-laptop-do-you-have) shows the page for your laptop. On the PowerBook5,4
  and the PowerBook6,7 the ROM file alone gives full speed from the start. On the others it takes CPU Speed.
- **iBook G4 12-inch of mid 2005:** [Bruno Castelló's set](https://github.com/brunocastello/MacOS9-Sleep) is the one to use on it. It keeps the
  community's ROM file, so with it CPU Speed only shows the load, and the processor probably stays at half speed.
  [One typed line](https://github.com/UnexpectedBomb/MacOS9-G4-Laptop-ROMs/blob/main/Other-PowerBooks.md#full-speed-without-any-rom-file) should change that.
- **PowerBook5,5:** one thing is open. CPU Speed needs the pin that sets the processor's voltage. All others marked Expected have it where CPU Speed
  looks for it, but for this one I have found no listing that shows it. If it is somewhere else, CPU Speed switches nothing.
- **Older processors** (PowerPC 7447 and 7455) change their speed in another way. On these laptops, and on every other Mac, CPU Speed only
  shows the load.
- **Heat:** only a PowerBook5,4 has the [heat brake](#the-heat-brake). On the other laptops marked Tested or Expected, CPU Speed runs the processor at
  full speed from its first start on, and nothing slows it down if it gets too hot. **If yours gets hot, choose Automatic or Half speed.** The owner
  of a PowerBook5,3 [reports](https://forums.macos9lives.com/index.php?topic=4841.0) that its fans never run under Mac OS 9, and shows a startup script
  there that turns them on.
- **The speeds** are from Apple's hardware notes, startup logs and owners' measurements. Those of the PowerBook5,2 with 1.0 GHz, of the
  PowerBook5,5 and of the PowerBook6,3 I have calculated.

## What you need

- **One of the laptops marked Tested or Expected, with Mac OS 9.2.2 and my ROM file,** see above.
- **If you use my temperature module for the Control Strip,**
  [MacOS9-G4-CPU-Temp](https://github.com/UnexpectedBomb/MacOS9-G4-CPU-Temp), version 2.0 or later of it, and virtual memory off in the
  Memory control panel. On the PowerBook both programs read the same sensors over the same internal bus, and only then do they take
  turns on it.

## Install

1. Install the ROM file first, as its page says.
2. Download `CPUSpeed_1.1.bin` from [Releases](../../releases), and expand it with StuffIt Expander.
3. Drop **CPU Speed** into the **Control Panels** folder in the System Folder, and restart.

To remove it, drag it out of the Control Panels folder and restart.

## Using it

Choose CPU Speed from Control Panels in the Apple menu. It has three settings:

- **Full speed.** This is the setting until you choose another.
- **Half speed.**
- **Automatic,** as in Mac OS X: half speed while the Mac has little to do, and full speed within a third of a second when there is work.

The choice counts at once and after every restart. The graph shows the processor's load over the last 60 seconds as a green line, and
under it a bar with the speed at that time: blue for full, orange for half.

### The heat brake

On the PowerBook5,4 CPU Speed also does what Mac OS X does there when it gets too hot. It reads the three temperature sensors every five
seconds, also during a game. When one of them reaches its limit (76, 75 or 82 °C), the processor runs at half speed, whatever you have
chosen, until it has cooled to 2 °C below the limit. Meanwhile the buttons are dimmed, and the line under the graph says why. My PowerBook
has not come near these limits so far, the most I have seen is 65 °C. So I tested the brake with lower ones.

**The iBook has no heat brake.** CPU Speed keeps the speed you choose there, however warm the iBook gets. Mac OS X would switch to half speed
when the sensor near the power supply and the memory reads 63 °C, and at full speed mine has read 68 °C there. Choose Automatic or Half
speed if yours gets that warm.

## Good to know

- **Before every sleep it switches to full speed,** as Mac OS X and Linux do. In my tests without that, the PowerBook never woke up from a
  sleep at half speed.
- Your choice is kept in `CPU Speed Preferences` in the Preferences folder.
- It writes `CPU Speed Log` in the System Folder, with every change of speed. The log starts over when it has passed 2 MB.

## If something goes wrong

- **The laptop does not finish starting up:** hold Shift during startup, which turns all extensions off, and take CPU Speed out of the
  Control Panels folder.
- **The speed does not change:** the lines under the graph say why, and so does the `CPU Speed Log`. (The ROM r3s4fdgk that they may name is
  the PowerBook's. The iBook's is r6.) Open an [issue](../../issues) with the log and your Mac's model.

## How it works

- **The switch** is one bit in a register of the processor, and only the innermost part of Mac OS 9, the NanoKernel, may write it. My ROM
  files add a call for that to the NanoKernel. The processor's voltage goes with it, over a pin that the Mac's firmware describes: up
  before the speed goes up, and down after the speed went down. Each step is read back, and if one fails, CPU Speed leaves the
  processor where it is safe.
- **Automatic** follows the rule that Apple published with Mac OS X. The load is measured ten times a second, as the time that the
  NanoKernel's idle task did not get.
- **The heat brake** follows Mac OS X's limits for this PowerBook.
- **No model is checked for the switch,** only what it needs: the processor, the ROM's call, and the voltage pin where these two laptops have it.
  Where one of them is missing, CPU Speed switches nothing.

## Building

See [BUILD.md](BUILD.md). The release file is built from this source.

## Credits and license

Developed by UnexpectedBomb, with engineering assistance from Claude (Anthropic).

Released under the **GNU General Public License, version 2 or later**; see [LICENSE](LICENSE). The code that talks to the temperature
sensors is ported from a file of the Linux kernel that is under this license. [NOTICES.md](NOTICES.md) says what comes from where:

- **Benjamin Herrenschmidt** wrote Linux's driver for this I2C bus and, with **John Steele Scott**, its code for the speed switch, which
  showed the order of the steps.
- **Apple** published the rules of Mac OS X that Automatic and the heat brake follow.
- **[Elliot Nunn's](https://github.com/elliotnunn)** NanoKernel source showed how the kernel counts the idle time.
- **[Retro68](https://github.com/autc04/Retro68)** is the compiler and toolchain.

Mac OS, iBook and PowerBook are trademarks of Apple Inc. This is an independent, unofficial project, not affiliated with or endorsed by
Apple.

## Related

- [MacOS9-G4-Laptop-ROMs](https://github.com/UnexpectedBomb/MacOS9-G4-Laptop-ROMs): the ROM files, with one page for each laptop
- [MacOS9-G4-CPU-Temp](https://github.com/UnexpectedBomb/MacOS9-G4-CPU-Temp): the processor's temperature in the Control Strip
- [MacOS9-Keyboard-Backlight](https://github.com/UnexpectedBomb/MacOS9-Keyboard-Backlight): the keys for the PowerBook's keyboard light
- [MacOS9-Sleep-Assistant](https://github.com/UnexpectedBomb/MacOS9-Sleep-Assistant): sleep and wake for G4 Macs with an NEC USB chip

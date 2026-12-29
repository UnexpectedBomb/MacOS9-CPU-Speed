# MacOS9-CPU-Speed

**A Mac OS 9 control panel that runs the processor of a PowerBook G4 or iBook G4 at full or half speed, or switches automatically, and shows
its load.** The PowerPC 7447A in these laptops can run at half its speed, at a lower voltage. Mac OS X uses that whenever the Mac has
little to do, helping the laptop stay cooler. Mac OS 9 does not know this processor and never switches it. CPU Speed does.

> **CPU Speed needs a Mac OS ROM file that is made for it.** With any other ROM file it shows the processor's load, but cannot switch
> the speed. Mine are in [MacOS9-G4-Laptop-ROMs](https://github.com/UnexpectedBomb/MacOS9-G4-Laptop-ROMs): one for the aluminum
> PowerBook G4, the AlBook, and one for the iBook G4 of mid 2005.

> **Status: 1.2, the first public release.** It works on real hardware, on two laptops running Mac OS 9.2.2, a PowerBook5,4 and a
> PowerBook6,7. It is a hobby project, offered as-is.

## Compatible Macs

Every G4 laptop that Apple made for Mac OS X only, from 2003 on, has two processor speeds. As far as I could find out, all but the
PowerBook5,1 start at the slower one, and Mac OS 9 leaves them there. With my ROM file, CPU Speed switches those marked Tested, and should
switch those marked Expected. Their slower speed is exactly half.

| Laptop | Model identifier | Full speed | Slow speed | Compatibility |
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
| PowerBook G4 15- and 17-inch, late 2005 | PowerBook5,8 and 5,9 | 1.67 GHz | 833 MHz | No. I haven't found any reports of Mac OS 9 starting on them |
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

- **The ROM file:** on a PowerBook, CPU Speed needs my ROM file for AlBooks, and on an iBook the one for the iBook of mid 2005.
  [This table](https://github.com/UnexpectedBomb/MacOS9-G4-Laptop-ROMs#which-laptop-do-you-have) shows what each does on your laptop. On the PowerBook5,4
  and the PowerBook6,7 the ROM file alone gives full speed from the start. On the others it takes CPU Speed.
- **iBook G4 12-inch of mid 2005:** there is also [Bruno Castelló's set](https://github.com/brunocastello/MacOS9-Sleep), made for it and tested on it. It
  keeps the community's ROM file, so with it CPU Speed only shows the load, and the processor probably stays at half speed.
  [One typed line](https://github.com/UnexpectedBomb/MacOS9-G4-Laptop-ROMs/blob/main/Other-PowerBooks.md#full-speed-without-any-rom-file) should change that.
- **PowerBook5,5:** one thing is open. CPU Speed needs the pin that sets the processor's voltage. All others marked Expected have it where CPU Speed
  looks for it, but for this one I have found no listing that shows it. If it is somewhere else, CPU Speed switches nothing.
- **Older processors** (PowerPC 7447 and 7455) change their speed in another way. On these laptops, and on every other Mac, CPU Speed only
  shows the load.
- **Heat:** CPU Speed runs the processor at full speed from its first start on. For every laptop marked Tested or Expected it has a
  [heat brake](#the-heat-brake), which slows a processor that gets too hot, at the limits that Mac OS X has for that model. I have only seen it
  act on the PowerBook5,4. **On a model marked Expected, look at the line under the graph:** it should show three temperatures and their limits. If
  it says that no sensor was found, or that the sensors do not answer, choose Half speed, and please [tell me](../../issues).
- **If yours gets warmer than you like, choose Automatic or Half speed.** On my two laptops the fan comes on by itself, on the PowerBook5,4 at
  about 60 °C. But the owner of a PowerBook5,3 [reports](https://forums.macos9lives.com/index.php?topic=4841.0) that its fans never run under Mac OS 9, and shows a startup script
  there that turns them on.
- **The speeds** are from Apple's hardware notes, startup logs and owners' measurements. Those of the PowerBook5,2 with 1.0 GHz, of the
  PowerBook5,5 and of the PowerBook6,3 I have calculated.

## What you need

- **One of the laptops marked Tested or Expected, with Mac OS 9.2.2 and my ROM file,** see above.
- **If you use my temperature module for the Control Strip** (CPUTempCSM, which the About window calls CPU Temperature Monitor): version 2.0 or
  later of it, from [MacOS9-G4-CPU-Temp](https://github.com/UnexpectedBomb/MacOS9-G4-CPU-Temp), and virtual memory off in the Memory control
  panel. Both programs read the same sensors over the same internal bus, and only then do they take turns on it. With virtual memory on, the
  module may now and then miss a reading or show a wrong one.

## Install

1. Install the ROM file first, as its page says.
2. Download `CPUSpeed_1.2.bin` from [Releases](../../releases), and expand it with StuffIt Expander.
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

CPU Speed also does what Mac OS X does on these laptops when they get too hot. It reads the three temperature sensors every five
seconds, also during a game. When one of them reaches its limit, the processor runs at half speed, whatever you have chosen, until each
sensor that did so has cooled to a little below it. Meanwhile the buttons are dimmed, and the line under the graph says why. (Mac OS X also
watches the battery's temperature, which CPU Speed does not read.)

The limits are Mac OS X's own for each model, in °C. The panel shows the temperatures in this order:

| Laptop | At the sensor chip | Under the processor | The third sensor |
|---|---|---|---|
| PowerBook5,4 and 5,6 | 76 | 75 | 82 |
| PowerBook5,5 | 68 | 68 | 68 |
| PowerBook5,7 | 67 | 67 | 67 |
| PowerBook6,4 and 6,8 | 54 | 79 | 103 |
| iBook G4, PowerBook6,5 and 6,7 | 63 | 83 | 92 |

As far as I have seen, my two laptops have not needed it: the most under the processor was 63 °C on the PowerBook5,4 and 68 °C on the
PowerBook6,7. So I tested the brake on the PowerBook with lower limits, in the version before this one. During a game of Unreal Tournament a
sensor reached its limit: the processor went to half speed, and stayed there for the rest of the game, until I put the normal limits back. In
earlier test versions the brake also let go by itself, once the sensors had cooled.

## Good to know

- **Before every sleep it switches to full speed,** as Mac OS X and Linux do. In my tests without that, the PowerBook never woke up from a
  sleep at half speed.
- Your choice is kept in `CPU Speed Preferences` in the Preferences folder.
- It writes `CPU Speed Log` in the System Folder, with every change of speed. The log starts over when it has passed 2 MB.

## If something goes wrong

- **The laptop does not finish starting up:** hold Shift during startup, which turns all extensions off, and take CPU Speed out of the
  Control Panels folder.
- **The speed does not change:** the lines under the graph say why, and so does the `CPU Speed Log`. Open an
  [issue](../../issues) with the log and your Mac's model.

## How it works

- **The switch** is one bit in a register of the processor, and only the innermost part of Mac OS 9, the NanoKernel, may write it. My ROM
  files add a call for that to the NanoKernel. The processor's voltage goes with it, over a pin that the Mac's firmware describes: up
  before the speed goes up, and down after the speed went down. Each step is read back, and if one fails, CPU Speed leaves the
  processor where it is safe.
- **Automatic** follows the rule that Apple published with Mac OS X. The load is measured ten times a second, as the time that the
  NanoKernel's idle task did not get.
- **The heat brake** follows Mac OS X's rule and its limits for each model.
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

- [MacOS9-G4-Laptop-ROMs](https://github.com/UnexpectedBomb/MacOS9-G4-Laptop-ROMs): the two ROM files, and what else these laptops need
- [MacOS9-G4-CPU-Temp](https://github.com/UnexpectedBomb/MacOS9-G4-CPU-Temp): the processor's temperature in the Control Strip
- [MacOS9-Keyboard-Backlight](https://github.com/UnexpectedBomb/MacOS9-Keyboard-Backlight): the keys for the PowerBook's keyboard light
- [MacOS9-Sleep-Assistant](https://github.com/UnexpectedBomb/MacOS9-Sleep-Assistant): sleep and wake for G4 Macs with an NEC USB chip

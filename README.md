# bmw-e60-hud-sli

Speed limit information (SLI) for the factory head-up display of an
E60-generation BMW with the CIC head unit: the limit of the road you are on, as
a round sign. No camera and no extra hardware: the limit comes from the map of
BMW's own navigation.

| Limit on this road | The map has no limit here | No speed limit |
|---|---|---|
| ![Red ring with 50 in it, above the speed](docs/limit-50.png) | ![Red ring with three dashes](docs/no-data.png) | ![Orange ring with five stripes](docs/no-limit.png) |

The pictures come from an
[emulator](https://github.com/mr-perfekt/bmw-e60-hud-emulator) that runs the
display's own firmware. The sign follows the one that the E70's display draws
by itself.

The CIC's navigation knows the limit all the time, for the car's driver
assistance, but the E60's display has no limit sign. This is a plugin for
HmiMain, the CIC's user interface, that reads the limit and draws the sign with
the display's own drawing commands.

Use it at your own risk, and only if you can bring a CIC back on your own: keep
the flash backup the stick makes, and have a way to write it back. The sign
shows what the map says. The signs on the road are what counts.

## What the car needs

- An E60, E61, E63 or E64 with the factory head-up display.
- A CIC with navigation and the HmiMain build `B1107-501-1121A`. On any other
  build the plugin does nothing.
- A map with speed limits for the roads you drive on.
- The coding below. The head-up display itself needs none for this.

## Coding the CIC

| Parameter | Value | What for |
|---|---|---|
| `REMOTE_HMI` | `aktiv` | **Required.** Without it the CIC loads no plugins at all and this one stays invisible. |
| `SPEEDLIMIT_INFO` | `aktiv` | Recommended. Adds BMW's own box "Speed limit information" to the display's menu, and the sign follows it. Without it the sign is always on and cannot be switched off. |

With NCS Expert: read the CIC's coding, set both values, code the CIC. Keep them
in your manual changes (FSW/PSW): coding the CIC again later puts them back to
their defaults otherwise. Without a laptop,
[EWESB Coder](https://github.com/Wozzify/EWESB-Coder-Cic), a USB stick by
others, codes `REMOTE_HMI` and four more parameters from inside the CIC; not
tried by the author of this plugin.

The install stick only reads both values and writes them to `LIMLOG.TXT`; it
does not change them.

## Use

Settings > Head-up display > Info displayed:

- **Navigation has to be ticked.** The sign is drawn in the navigation's part
  of the display, which stays dark without it.
- **M View has to be off.** It takes the place of the navigation and the sign.
- **Speed limit information** switches the sign, where the car is coded for it.

The sign appears about a minute after the CIC has started.

## Limits

- **BMW's route guidance goes first.** Its arrows use the same part of the
  display, so while a route is on there is no sign. It comes back when the
  guidance ends.
- A plugin that draws into the same place, such as one for CarPlay's turn
  arrows, would share it with the sign; not tried. If it wants HmiMain's own
  functions in place, it has to be loaded before the sign, see
  [below](#beside-other-plugins).
- The limit is as good and as old as the map. Roadworks, variable signs and
  limits by time or weather are not in it.
- Limits are in km/h. The map keeps them in steps of 5; mph was not looked at.
- It does not warn when you drive faster.

## Beside other plugins

Since 1.1 the sign gets along with other plugins that use the display, such as
[bmw-e60-hud-info](https://github.com/mr-perfekt/bmw-e60-hud-info), which shows
the titles of the music there.

For authors of other plugins: all that goes to the display and all answers it
gives pass two entries of HmiMain's method tables, slot 18 of the table at
`09228D8C` and slot 11 of the one at `09226F04` (B1107-501-1121A). This plugin
puts its own functions there, keeps what it found, and calls that for
everything that is not its own; the message that slot 11 gets in `r11` stays
there. A plugin that does the same can be loaded before or after it. One that
insists on finding HmiMain's own functions there has to be loaded first.

## Status

In use in the author's car, an E63, since 2026-12-29.

- The sign was right on a drive there on 2026-12-26 with a version that also had
  other functions (0.12). 1.0 is that sign alone, 1.1 makes room for other
  plugins. 1.1 works there side by side with
  [bmw-e60-hud-info](https://github.com/mr-perfekt/bmw-e60-hud-info) 1.0, so far
  tried with the car standing.
- Before it touches HmiMain, the plugin compares the code it uses with
  known checksums; if one differs, it does nothing. The navigation's memory is
  only read.
- If HmiMain ends within 20 seconds of the first drawing twice in a row, the
  plugin stays off until the stick installs another version.
- It neither reads nor records where the car is. Its log,
  `/mnt/hbdebug/limit/plugin.log`, has the limits it showed, without positions.

## Install and remove

1. Code the CIC, see above.
2. Take a FAT32 stick (the CIC does not read exFAT) with at least 200 MB free.
   Unpack `bmw-e60-hud-sli-1.1-install.zip` from the releases into its
   root: `copie_scr.sh` and the folder `LIM` lie at the top.
3. Start the car's electronics and wait until the CIC is fully up, then put the
   stick in. The first time it copies the flash before anything else, which
   takes minutes. The CIC restarts by itself when it is done; take the stick
   out after that.
4. Nothing to see? Check the boxes under [Use](#use), then `LIMLOG.TXT` on the
   stick: `fREMOTE_HMI vAKTIV` says that the coding is right.

To remove the plugin, do the same with
`bmw-e60-hud-sli-1.1-remove.zip`. Its `NOLIMIT.TXT` always wins: delete
that file from the stick before you install again.

`LIMBACKUP/fs0.img` on the stick is a copy of the whole flash, `/dev/fs0`
(128 MB): with a programmer it restores the unit. It holds the car's data, the
VIN among it, and BMW's software: keep it private.

## Build

Needs the QNX Momentics 6.3.2 SDK (gcc 3.3.5 for SH4), installed for a Linux
host, and Docker (on a Mac, Colima will do): the SDK's tools are 32-bit x86
Linux programs and run in a `linux/386` container.

```sh
QNX=~/Documents/QNX/qnx632 ./build.sh
stick/make-stick.sh /Volumes/STICK           # installs build/LIM
stick/make-stick.sh /Volumes/STICK remove    # removes it
```

The plugin folder's name must not have more than three letters: HmiMain passes
over longer ones.

| Path | What |
|---|---|
| `src/navigation.cpp` | finds the limit and the display's areas in the navigation's memory |
| `src/display.cpp` | the drawing commands, sent through HmiMain's own channel |
| `src/sign.cpp`, `src/digits.inc` | the sign and its digits, our own drawing (`tools/digits.py`) |
| `src/settings.cpp` | the box in the CIC's menu |
| `src/plugin.cpp` | the plugin itself |
| `stick/` | the USB stick script |
| `tools/fakenav.c` | a stand-in for the navigation, for an emulator only |

## Credits

The way to the display, its commands and the HmiMain functions for it were
found by m-zeb and Pedro98XX
([bmw-cic-hud-carplay](https://github.com/Pedro98XX/bmw-cic-hud-carplay),
GPL-3.0), JayJay3071 and josemalm32. The sending code follows Pedro98XX's.

GPL-3.0, see `LICENSE`. Not affiliated with BMW.

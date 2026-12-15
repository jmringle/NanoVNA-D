NanoVNA - Very tiny handheld Vector Network Analyzer
==========================================================
[release]: https://github.com/DiSlord/NanoVNA-D/releases

<div align="center">
<img src="/doc/nanovna.jpg" width="480px">
</div>

# This fork: Matchet

This is a fork of [DiSlord's NanoVNA-D](https://github.com/DiSlord/NanoVNA-D), modified by jmringle (2026). Its branch
`matchet-1.2.46`, on NanoVNA-D v1.2.46, adds **Matchet**: screens for the 2.8" NanoVNA-H that explain what it measured in
plain words (best SWR and which way to trim, every band at once, transformer and cable tests, any-range SWR and Smith
charts with the 2:1 bandwidth, a calibration wizard, settings), kept in the [`matchet/`](matchet) folder. It's the handheld half of the
[Matchet app](https://github.com/jmringle/Radio/tree/main/matchet), which also installs it.

What differs from NanoVNA-D v1.2.46 outside `matchet/`:

- **`Makefile`:** `MATCHET_UI=1` builds Matchet's screens in place of NanoVNA-D's (`ui.c`, `plot.c` and their fonts).
  Without it, the build is NanoVNA-D's own, with the fix below.
- **`nanovna.h` and `Makefile`:** Matchet's build leaves out the SD card (FatFs, screenshots and firmware copies to
  the card, `config.ini` at power-on, the `sd_*` USB commands) to free program space. `MATCHET_SD=1` puts it back,
  but since the calibration wizard (2026-12-15) that build no longer fits the 96 KB program area: the linker stops
  and CI reports it as a warning.
- **`NANOVNA_STM32_F072/adc_v1.c`:** a fix for a startup hang with newer compilers (GCC 13): the STM32F0's ADC can
  miss its first enable (the chip's ADEN erratum), so it's set again until the ADC says it's ready.

Building and testing Matchet:

```
make TARGET=F072 MATCHET_UI=1 BUILDDIR=build-matchet   # build-matchet/H.bin, for the 2.8" NanoVNA-H only
make TARGET=F072 MATCHET_UI=1 MATCHET_SD=1 BUILDDIR=build-matchet-sd   # with the SD card: doesn't fit at present
make -C matchet test                                    # the screens' logic and drawing, on the PC
make -C matchet sim                                     # every screen as a screenshot; fails on overlapping text
```

GitHub Actions builds both firmwares with the pinned Arm GNU Toolchain 8-2018-q4, checks Matchet's fits the 96 KB
program area (so it never overwrites saved calibrations) and runs the PC tests. Matchet's firmware isn't published
as a download yet. Install a build with the Matchet app's Firmware tab, which backs up the NanoVNA first, or with
`dfu-util` as below. To go back, install a NanoVNA-D release.

**License.** NanoVNA-D is free software under the GNU General Public License, version 3 or (at your option) any
later version, as each of its source files says; `COPYING` is the license's text (GPLv3, added here: upstream has
no license file). Matchet's own files in `matchet/` are Copyright (c) 2026 jmringle and under the same license,
GPL v3 or later, except:

- **The Atkinson Hyperlegible font** (`matchet/fonts/*.ttf`, and the bitmaps generated from it,
  `matchet/ui/font_body.c` and `font_big.c`): Copyright 2020 Braille Institute of America, Inc., under the SIL Open
  Font License 1.1 (`matchet/fonts/OFL.txt`).
- **Parts that keep their own licenses**, as their files say: ChibiOS (`ChibiOS/`) and FatFs (`FatFs/`).

Matchet's input code (`matchet/firmware/input.c`) and the shim (`matchet/firmware/shim.c`) keep DiSlord's NanoVNA-D
code from `ui.c` and `plot.c`, as their headers say. The Matchet app (MIT license) is a separate program: it talks to
this firmware over USB and installs it, and doesn't contain it.

# About

**NanoVNA-H** and **NanoVNA-H4** are very tiny handheld Vector Network Analyzers (VNA).
They are standalone portable devices withLCD and battery.
This project aims to provide improved firmware for this useful instrument for enthusiast.

This repository contains the source code of the improved NanoVNA-H and NanoVNA-H4 firmware.

The documentation describes the build and flash process on a MacOS or a Linux (Debian or Ubuntu) system, other Linux (or even BSD) systems may behave similar.

## Prepare ARM Cross Tools

**UPDATE**: Recent gcc version works to build NanoVNA, no need to use old version.

### MacOSX

Install cross tools and firmware updating tool.

    brew tap px4/px4
    brew install gcc-arm-none-eabi-80
    brew install dfu-util

### Linux (ubuntu)

Download arm cross tools from [here](https://developer.arm.com/tools-and-software/open-source-software/developer-tools/gnu-toolchain/gnu-rm/downloads).

    wget https://developer.arm.com/-/media/Files/downloads/gnu-rm/8-2018q4/gcc-arm-none-eabi-8-2018-q4-major-linux.tar.bz2
    sudo tar xfj gcc-arm-none-eabi-8-2018-q4-major-linux.tar.bz2 -C /usr/local
    PATH=/usr/local/gcc-arm-none-eabi-8-2018-q4-major/bin:$PATH
    sudo apt install -y dfu-util

### Debian

    sudo apt install gcc-arm-none-eabi
    sudo apt install -y dfu-util

## Fetch Source Code

Fetch the firmware source and the submodule, do this once to initialize your local clone from GitHub:

    git clone https://github.com/DiSlord/NanoVNA-D.git
    cd NanoVNA-D
    git submodule update --init --recursive

## Update Source Code

To get updates from the GitHub repository, go to your `NanoVNA-D` directory and type:

    git pull

## Build the NanoVNA-H Firmware

Go to your `NanoVNA-D` directory and type:

    export TARGET=F072
    make clean
    make

## Build the NanoVNA-H4 Firmware

Go to your `NanoVNA-D` directory and type:

    export TARGET=F303
    make clean
    make

## Flash Firmware

When the build of your firmware is finished, you can flash it onto your NanoVNA device.
First, let the device enter DFU mode by one of following methods.

* Open the device and jumper `BOOT0` pin to `Vdd` pin when powering the device.
* Select menu Config->DFU (needs recent firmware).
* Press the jog switch on your -H4 when powering the device.

Then, flash the firmware using `dfu-util` via USB.

#### For NanoVNA-H:

Go to your `NanoVNA-D` directory and type:

    dfu-util -d 0483:df11 -a 0 -s 0x08000000:leave -D build/H.bin

#### For NanoVNA-H4:

Go to your `NanoVNA-D` directory and type:

    dfu-util -d 0483:df11 -a 0 -s 0x08000000:leave -D build/H4.bin

#### Or simply type directly after building the firmware (for both variants).

Go to your `NanoVNA-D` directory and type:

    make flash

#### Ignore the apparent error message during flashing

The low-level tool `dfu-util` displays a lot of information that is very useful especially for developers, but can confuse the user.
In particular, please ignore the message about corrupt firmware, this is the normal behaviour of the unit before clearing the status.
It is important to note that after clearing the status, there is no longer an error condition present.

```
...
Determining device status...
DFU state(10) = dfuERROR, status(10) = Device's firmware is corrupt. It cannot return to run-time (non-DFU) operations
Clearing status
Determining device status...
DFU state(2) = dfuIDLE, status(0) = No error condition is present
...
```

## Companion Tools

There are several numbers of great companion PC tools from third-party.

* [NanoVNA-App software](https://github.com/OneOfEleven/NanoVNA-H/blob/master/Release/NanoVNA-App.rar) by OneOfEleven
* [NanoVNASharp Windows software](https://drive.google.com/drive/folders/1IZEtx2YdqchaTO8Aa9QbhQ8g_Pr5iNhr) by hugen79
* [NanoVNA WebSerial/WebUSB](https://github.com/cho45/NanoVNA-WebUSB-Client) by cho45
* [Android NanoVNA app](https://play.google.com/store/apps/details?id=net.lowreal.nanovnawebapp) by cho45
* [NanoVNASaver](https://github.com/NanoVNA-Saver/nanovna-saver) by mihtjel and the members of NanoVNA-Saver
* [TAPR VNAR4](https://groups.io/g/nanovna-users/files/NanoVNA%20PC%20Software/TAPR%20VNA) supports NanoVNA by erikkaashoek
* [The NanoVNA toolbox](https://github.com/Ho-Ro/nanovna-tools) by Ho-Ro
* see [python](/python/README.md) directory to use NanoVNA with Python and Jupyter Notebook.

## Documentation

* [NanoVNA User Guide(ja)](https://cho45.github.io/NanoVNA-manual/) by cho45. [(en:google translate)](https://translate.google.com/translate?sl=ja&tl=en&u=https%3A%2F%2Fcho45.github.io%2FNanoVNA-manual%2F)
* [NanoVNA user group](https://groups.io/g/nanovna-users/topics) on groups.io.

## Reference

* [Schematics](/doc/nanovna-sch.pdf)
* [PCB Photo](/doc/nanovna-pcb-photo.jpg)
* [Block Diagram](/doc/nanovna-blockdiagram.png)
* Kit available from https://ttrf.tk/kit/nanovna

## Note

Hardware design material is disclosed to prevent bad quality clone. Please let me know if you would have your own unit.

## Credit
* [@DiSlord](https://github.com/DiSlord/)

## Based on code from:
* [@edy555](https://github.com/edy555)

### Contributors
* [@OneOfEleven](https://github.com/OneOfEleven)
* [@hugen79](https://github.com/hugen79)
* [@cho45](https://github.com/cho45)


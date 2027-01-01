# Chopper

A small native Windows app that shows what is in a computer and how it is doing, in one window. It only
reads: it never changes a setting and never goes online. *Chopper* (チョッパー) is written in C-style C++
and drawn with [Mado](https://github.com/RoyalPizza/mado).

![The window, showing a made-up computer](docs/screenshots/main.png)

## Features

- Free space, processor load, memory in use, battery charge and network link speed, updated every 2
  seconds.
- Processor, graphics, mainboard, BIOS and Windows version.
- A line at the top that says if a drive or the memory is almost full.
- Every value has its source: point at it in the window, or see the report.
- The whole list as text, from a button or the command line. No serial numbers, computer name or
  addresses.
- One exe of about 370 KB. Nothing to install, and no admin rights.

## Status

Version 0.1.0, an early one. Drive health and wear, battery wear, graphics load and temperature, and
memory sticks are not read yet, and the app says so. See [the plan](docs/sensors.md).

## Download

`chopper.exe` from the [latest release](https://github.com/RoyalPizza/chopper/releases/latest). It is not signed,
so Windows may warn about an unknown publisher.

## Requirements

Windows 10 or 11, 64-bit, and Visual Studio with the C++ workload. Built on Windows 11 with Visual
Studio 2026.

## Building

```
git clone --recurse-submodules https://github.com/RoyalPizza/chopper.git
cd chopper
build.bat release
```

Without `release` it makes a debug build. Both go to `bin\`.

## Usage

```
bin\chopper.exe                      opens the window
bin\chopper.exe --report             prints everything as text
bin\chopper.exe --screenshot a.png   saves a picture of the window without showing it
                                     (add --sample for a made-up computer)
```

## Docs

- [Design](docs/design.md): what is read, and from where.
- [Plan](docs/sensors.md): how the missing readings can be done.

## Third-party

[Mado](https://github.com/RoyalPizza/mado), as a git submodule, is the only code from outside this repo.

The name and the icon are a nod to Tony Tony Chopper, the doctor in *One Piece* by Eiichiro Oda. This is an
unofficial fan project, not affiliated with or endorsed by the owners of One Piece.

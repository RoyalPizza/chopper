# Chopper design

## What it reads now

Only ordinary user-mode calls, without admin.

| Shown | Source |
| --- | --- |
| Free space | `GetDiskFreeSpaceEx`, for fixed drives |
| Processor | Registry, `GetLogicalProcessorInformationEx`, `GetSystemTimes` |
| Graphics | Windows' device list and the driver's registry key |
| Memory | `GlobalMemoryStatusEx` |
| Battery | `GetSystemPowerStatus` |
| Network | `GetIfTable2` |
| Mainboard, BIOS, Windows | Registry |
| Uptime | `GetTickCount64` |

## Not read yet

Drive health, battery wear, graphics load and temperature, memory sticks. [The plan](sensors.md) says how
each one can be read, and in which order to add them.

A test PC stopped with bugcheck 0x139 (1D) during experiments with these, most
likely because of a bug in Intel's storage driver. For now the app opens no physical drive, loads no
graphics driver library and asks no driver for its state.

## Rules

- A value that can't be read says so, and why. Never show a guess as a fact.
- The line at the top only speaks for what was checked. It may say "All good" once drive health and
  battery wear are read.
- No processor temperature without a kernel driver, unless an honest source is found.

## Files

```
src/main.cpp      the window and the command line, based on Mado's demo
src/app.cpp       what the window shows
src/pc_info.cpp   reads the values
src/pc_sample.cpp a made-up computer, for pictures
src/report.cpp    the values as text
src/log.cpp       all printed output
tools/make_icon.py  draws assets/chopper.ico
```

# Plan for the missing readings

How each reading that Chopper doesn't have yet can be done, what it needs, and in which order to add
them. This is a plan: none of it is in the app.

## The crash, and the rule that comes from it

During early experiments a test PC stopped with bugcheck 0x139, parameter 1D. The likely cause is a bug in
Intel's RST/VMD storage driver, `iaStorVD.sys`, set off by one of our requests:

- The PC's drives run on that driver. Many laptops with an Intel processor are set up this way.
- A [published analysis](https://github.com/sapdragon/iastorvd-overflow) says that asking such a drive to
  identify itself, with `StorageDeviceProtocolSpecificProperty` and `NVMeDataTypeIdentify`, makes the driver
  write past the end of its memory. No admin is needed. The result is this same bugcheck.
- The last experiment had just added exactly that request. The run before it, without it, was fine.
- [FanControl users](https://github.com/Rem0o/FanControl.Releases/issues/4281) report the same bugcheck and
  parameter with the same driver.

It isn't proven until the crash dump is read. The analysis was done on a newer driver (20.4.0.1006) than
some of the reports, so a driver update can't be counted on to fix it.

**The rules:**

1. **Never send `NVMeDataTypeIdentify`.** The app doesn't need it: model and size come from elsewhere.
2. **Before any request to a drive, look up its storage driver** in Windows' device list, which doesn't
   contact the drive. If the name starts with `iaStor` or `iaVROC`, don't use
   `StorageDeviceProtocolSpecificProperty` at all. Show "Not available: this PC's Intel storage driver can
   crash when asked".
3. Other programs that read drive health may send the same request. Don't run one on such a PC, not even to
   compare numbers, before checking how it asks.

## Nothing to download for the code

| Need | Where it is |
| --- | --- |
| Drive health structures | `nvme.h`, `winioctl.h`, `ntddscsi.h` in the Windows SDK |
| Battery structures | `poclass.h` or `batclass.h` in the Windows SDK |
| NVIDIA | `nvml.dll`, installed with the driver. We declare the few functions we call ourselves |
| AMD | `atiadlxx.dll` or ADLX, installed with the driver. The SDK's license must be read first |

Two tools help with checking, and are not part of the app: **WinDbg**, to read the crash dump, and
**CrystalDiskInfo**, to compare drive numbers with.

## Order

| Step | Reading | Admin | How often |
| --- | --- | --- | --- |
| 1 | Read the crash dump, to confirm the cause | Yes | Once |
| 2 | Battery health | No | At startup |
| 3 | Memory sticks and speed | No | At startup |
| 4 | NVIDIA load, temperature, memory | No | Every 2 seconds, only while the card is awake |
| 5 | NVMe health on Microsoft's driver, `stornvme` | No | At startup, then once a minute |
| 6 | NVMe health on Intel's driver | See below | Only if a safe way is found |
| 7 | SATA drive health | Yes | At startup, then once a minute |
| 8 | AMD graphics | Unknown | Needs a PC with an AMD card to test |
| - | CPU temperature | - | Not planned, see below |

Steps 2 to 4 don't touch the storage driver. "Admin: no" is what an experiment on one laptop showed. Other
drivers may differ, so the app must handle a refusal and say "needs admin".

## Battery health

1. List the battery devices: `SetupDiGetClassDevs` with `GUID_DEVCLASS_BATTERY`.
2. Open one, then `IOCTL_BATTERY_QUERY_TAG`.
3. `IOCTL_BATTERY_QUERY_INFORMATION` with level `BatteryInformation`.

| Field | Use |
| --- | --- |
| `DesignedCapacity` | Capacity when new, in mWh |
| `FullChargedCapacity` | Capacity now. Health is this divided by the designed one |
| `CycleCount` | 0 means the battery doesn't count: show "not available", not 0 |
| `Capabilities` | With `BATTERY_CAPACITY_RELATIVE` the unit is unknown: show only the percentage |

Docs: [listing batteries](https://learn.microsoft.com/en-us/windows/win32/power/enumerating-battery-devices),
[the request](https://learn.microsoft.com/en-us/windows/win32/power/ioctl-battery-query-information),
[the fields](https://learn.microsoft.com/en-us/windows/win32/power/battery-information-str).

## Memory sticks

`GetSystemFirmwareTable` with `'RSMB'` returns the table the BIOS wrote. Each type 17 entry is one slot:
size, type, rated speed and configured speed. Show the configured speed, which is what it runs at. The
table also holds serial numbers: never read those fields.

Docs: [GetSystemFirmwareTable](https://learn.microsoft.com/en-us/windows/win32/api/sysinfoapi/nf-sysinfoapi-getsystemfirmwaretable),
[the SMBIOS standard](https://www.dmtf.org/standards/smbios).

## NVMe drive health

Open `\\.\PhysicalDriveN` with no access rights, then `IOCTL_STORAGE_QUERY_PROPERTY` with
`StorageDeviceProtocolSpecificProperty`, `ProtocolTypeNvme`, `NVMeDataTypeLogPage` and page 02h. The
answer is an `NVME_HEALTH_INFO_LOG`, 512 bytes.

| Field | Meaning |
| --- | --- |
| `PercentageUsed` | Wear. Can go past 100 |
| `AvailableSpare`, `AvailableSpareThreshold` | Warn when the first falls below the second |
| `CriticalWarning` | Any bit set is a problem |
| `DataUnitWritten` | Times 512,000 bytes |
| `PowerOnHours` | As the drive counts them; some leave out time spent asleep |
| `MediaErrors` | Above 0 is a problem |
| `Temperature` | In kelvin: subtract 273 |

- Only on a drive whose driver passes the check in "the rules" above.
- Not `Get-StorageReliabilityCounter`: it reported 0% wear on years-old drives.
- Compare every number with CrystalDiskInfo before calling it right, on a PC without the Intel driver.

### On Intel's driver

Not decided. The choices, safest first:

1. Say "not available" and why. This is the plan for now.
2. Ask for log page 02h anyway. The analysis says the driver handles this page correctly, and it worked once
   on the test PC. But others blame the whole property for their crashes, so it stays off until the dump is
   read and the owner agrees to one test.
3. Use Intel's own pass-through, `IntelNvm` on `\\.\ScsiN:`, as a
   [proposed smartmontools change](https://github.com/smartmontools/smartmontools/pull/662) does. It needs
   admin and is undocumented.

Docs: [working with NVMe drives](https://learn.microsoft.com/en-us/windows/win32/fileio/working-with-nvme-devices).

## SATA drive health

`IOCTL_ATA_PASS_THROUGH` with the SMART READ DATA command. Windows only accepts it on a drive opened for
reading and writing, which in practice means admin. Send only the read command.

The meaning of SMART attributes differs between makers, wear above all. Show wear only for attributes
known for that maker; otherwise "not available". It also needs a PC with a SATA drive to test.

Docs: [IOCTL_ATA_PASS_THROUGH](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/ntddscsi/ni-ntddscsi-ioctl_ata_pass_through).

## NVIDIA graphics

Load `nvml.dll` from System32 at run time, then `nvmlInit_v2`, `nvmlDeviceGetHandleByIndex_v2`,
`nvmlDeviceGetTemperature`, `nvmlDeviceGetUtilizationRates`, `nvmlDeviceGetMemoryInfo`. If the file
isn't there, say so.

**Laptops:** in the experiment a sleeping card was awake after NVML was used. So ask Windows for the
card's power state first (`SPDRP_DEVICE_POWER_DATA`), and while it sleeps show "asleep" and leave it
alone. Still to find out: whether keeping NVML loaded stops the card from falling asleep. If it does,
unload it between readings or read only when the user asks.

`D3DKMTQueryAdapterInfo` also gives a temperature for any maker's card. It gave 0 for the built-in
graphics, which must be shown as "not available". For a sleeping card its value may be an old one.

A search found no reports of bluescreens from either way of asking. It did find
[reports](https://www.hwinfo.com/forum/threads/nvidia-laptop-gpu-optimus-will-not-sleep.10805/) of monitoring
tools keeping laptop cards awake.

Docs: [NVML reference](https://docs.nvidia.com/deploy/nvml-api/),
[D3DKMT performance data](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/d3dkmthk/ns-d3dkmthk-_d3dkmt_adapter_perfdata).

## AMD graphics

[ADLX](https://gpuopen.com/adlx/) is AMD's current library and [ADL](https://gpuopen.com/adl/) the older
one. Both come with the driver. Choose when there is an AMD card to test on.

## CPU temperature: not planned

- The sensor is inside the processor and is read through registers that only kernel code can reach.
  Programs that show it usually install a driver, which Chopper must not do.
- Windows offers `MSAcpi_ThermalZoneTemperature`, without a driver. It is the temperature of a zone the
  PC maker defined, often not the processor, and many PCs don't have it.

The app keeps saying "Not available" and why. If the zone is ever shown, it is called "Thermal zone",
never "CPU".

## How to test each step

The experiment before the crash ran many reads in one go, so the cause couldn't be told apart.

1. The owner agrees to this one reading, and saves all open work.
2. A small separate program makes one kind of request, once.
3. It writes the name of each call to a file, and flushes it to the disk, before making the call. After a
   crash the file names the last one.
4. If that goes well, repeat it at the planned rate for a few minutes.
5. Only then add it to the app.

To confirm the crash's cause, run WinDbg as admin, open the file in `C:\Windows\Minidump` and enter
`!analyze -v`. `iaStorVD` or `storport!RaUnitStorageQueryDeviceProtocolSpecificPropertyIoctl` in the stack
would confirm it. Another driver's name may only be where the damage was noticed. Keep the dump and its output
out of this repo.

Docs: [bugcheck 0x139](https://learn.microsoft.com/en-us/windows-hardware/drivers/debugger/bug-check-0x139--kernel-security-check-failure).

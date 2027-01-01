#include "pc_info.hpp"

#include <winsock2.h>
#include <windows.h>
#include <ws2ipdef.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <setupapi.h>
#include <initguid.h>
#include <devguid.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>

constexpr double BYTES_PER_GB = 1024.0 * 1024.0 * 1024.0; // as Explorer counts
constexpr double LOW_SPACE = 0.10;                        // share of a drive left free
constexpr DWORD HIGH_MEMORY_PERCENT = 90;
constexpr int FIRST_WINDOWS_11_BUILD = 22000;
constexpr BYTE NO_BATTERY = 128; // SYSTEM_POWER_STATUS flags
constexpr BYTE UNKNOWN_STATUS = 255;
constexpr DWORD TEXT_LEN = 256;

constexpr const wchar_t* CPU_KEY = L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0";
constexpr const wchar_t* BIOS_KEY = L"HARDWARE\\DESCRIPTION\\System\\BIOS";
constexpr const wchar_t* WINDOWS_KEY = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
constexpr const wchar_t* CLASS_KEY = L"SYSTEM\\CurrentControlSet\\Control\\Class\\";

constexpr const char* NOT_YET = "Not read yet";
constexpr const char* NOT_AVAILABLE = "Not available";
constexpr const char* NOT_IN_VERSION = "This version of Chopper doesn't read it";

static constexpr const char* TITLES[PC_SECTION_COUNT] = {
    "Drives", "Processor", "Graphics", "Memory", "Battery", "Network", "Mainboard", "Windows",
};

struct BoardValue
{
    const char* label;
    const wchar_t* name;
};

static constexpr BoardValue BOARD_VALUES[] = {
    { "PC maker", L"SystemManufacturer" },       { "PC model", L"SystemProductName" },
    { "Board maker", L"BaseBoardManufacturer" }, { "Board", L"BaseBoardProduct" },
    { "BIOS version", L"BIOSVersion" },          { "BIOS date", L"BIOSReleaseDate" },
};

static PcSection& start_section(PcInfo& info, PcSectionId id);
static void add(PcSection& section, const char* label, const std::string& value,
                const char* source);
static void add_gauge(PcSection& section, const char* label, const std::string& value,
                      const char* source, double gauge);
static void add_missing(PcSection& section, const char* label, const char* value,
                        const char* reason);
static void read_drives(PcInfo& info);
static void read_cpu(PcInfo& info);
static void read_graphics(PcInfo& info);
static void read_memory(PcInfo& info);
static void read_battery(PcInfo& info);
static void read_network(PcInfo& info);
static void read_board(PcInfo& info);
static void read_windows(PcInfo& info);
static std::string describe_cores();
static std::string link_speed(uint64_t bits_per_second);
static std::string gigabytes(uint64_t bytes);
static bool registry_text(const wchar_t* key, const wchar_t* name, std::string& text);
static bool registry_number(const wchar_t* key, const wchar_t* name, uint64_t& number);
static std::string to_utf8(const wchar_t* wide);
static uint64_t to_number(FILETIME time);

const char* pc_section_title(PcSectionId id)
{
    return TITLES[(int)id];
}

void pc_info_init(PcInfo& info)
{
    info = PcInfo();
    read_graphics(info);
    read_board(info);
    pc_info_refresh(info);
}

void pc_info_refresh(PcInfo& info)
{
    info.problems.clear();
    read_drives(info);
    read_cpu(info);
    read_memory(info);
    read_battery(info);
    read_network(info);
    read_windows(info);
}

static PcSection& start_section(PcInfo& info, PcSectionId id)
{
    PcSection& section = info.sections[(size_t)id];
    section.title = pc_section_title(id);
    section.items.clear();
    return section;
}

static void add(PcSection& section, const char* label, const std::string& value,
                const char* source)
{
    section.items.push_back({ .label = label, .value = value, .source = source });
}

static void add_gauge(PcSection& section, const char* label, const std::string& value,
                      const char* source, double gauge)
{
    section.items.push_back({ .label = label,
                              .value = value,
                              .source = source,
                              .gauge = (float)std::clamp(gauge, 0.0, 1.0) });
}

static void add_missing(PcSection& section, const char* label, const char* value,
                        const char* reason)
{
    section.items.push_back(
        { .label = label, .value = value, .source = reason, .available = false });
}

// Volumes only: free space comes from the file system, not from the drive.
static void read_drives(PcInfo& info)
{
    PcSection& section = start_section(info, PcSectionId::DRIVES);
    DWORD letters = GetLogicalDrives();
    for (int i = 0; i < 26; i++)
    {
        wchar_t root[] = { (wchar_t)(L'A' + i), L':', L'\\', 0 };
        if ((letters & (1u << i)) == 0 || GetDriveTypeW(root) != DRIVE_FIXED)
        {
            continue;
        }

        const char label[] = { (char)('A' + i), ':', 0 };
        ULARGE_INTEGER total = {};
        ULARGE_INTEGER free = {};
        if (!GetDiskFreeSpaceExW(root, nullptr, &total, &free) || total.QuadPart == 0)
        {
            add_missing(section, label, NOT_AVAILABLE, "Windows can't read it; it may be locked");
            continue;
        }

        double free_share = (double)free.QuadPart / (double)total.QuadPart;
        add_gauge(section, label,
                  gigabytes(free.QuadPart) + " free of " + gigabytes(total.QuadPart),
                  "GetDiskFreeSpaceEx. 1 GB is 1024 x 1024 x 1024 bytes, as in Explorer",
                  1.0 - free_share);
        if (free_share < LOW_SPACE)
        {
            info.problems.push_back(std::string("Drive ") + label +
                                    " is almost full: " + gigabytes(free.QuadPart) + " left.");
        }
    }
    add_missing(section, "Health, wear", NOT_YET, NOT_IN_VERSION);
}

static void read_cpu(PcInfo& info)
{
    PcSection& section = start_section(info, PcSectionId::CPU);
    std::string name;
    if (registry_text(CPU_KEY, L"ProcessorNameString", name))
    {
        add(section, "Model", name, "Registry, written by Windows at startup");
    }
    else
    {
        add_missing(section, "Model", NOT_AVAILABLE, "Not in the registry");
    }

    std::string cores = describe_cores();
    if (!cores.empty())
    {
        add(section, "Cores", cores, "GetLogicalProcessorInformationEx");
    }
    uint64_t mhz = 0;
    if (registry_number(CPU_KEY, L"~MHz", mhz))
    {
        char text[32] = {};
        snprintf(text, sizeof(text), "%.1f GHz", (double)mhz / 1000.0);
        add(section, "Base clock", text, "Registry, measured by Windows at startup; not live");
    }

    FILETIME idle_time = {};
    FILETIME kernel_time = {}; // includes idle
    FILETIME user_time = {};
    if (!GetSystemTimes(&idle_time, &kernel_time, &user_time))
    {
        add_missing(section, "Load", NOT_AVAILABLE, "GetSystemTimes failed");
    }
    else
    {
        uint64_t idle = to_number(idle_time);
        uint64_t total = to_number(kernel_time) + to_number(user_time);
        uint64_t passed = total - info.cpu_total;
        if (info.cpu_total == 0 || passed == 0)
        {
            add_missing(section, "Load", "Measuring", "Needs two readings");
        }
        else
        {
            double load = 1.0 - (double)(idle - info.cpu_idle) / (double)passed;
            load = std::clamp(load, 0.0, 1.0);
            char text[16] = {};
            snprintf(text, sizeof(text), "%.0f%%", load * 100.0);
            add_gauge(section, "Load", text,
                      "GetSystemTimes: share of time busy. Task Manager also weighs clock speed",
                      load);
        }
        info.cpu_idle = idle;
        info.cpu_total = total;
    }
    add_missing(section, "Temperature", NOT_AVAILABLE,
                "Usually needs a kernel driver, and Chopper doesn't use one");
}

// From the list of devices and what the driver's installer wrote in the registry. The driver
// itself isn't asked, which also lets a sleeping graphics card sleep.
static void read_graphics(PcInfo& info)
{
    PcSection& section = start_section(info, PcSectionId::GRAPHICS);
    HDEVINFO devices =
        SetupDiGetClassDevsW(&GUID_DEVCLASS_DISPLAY, nullptr, nullptr, DIGCF_PRESENT);
    if (devices == INVALID_HANDLE_VALUE)
    {
        add_missing(section, "Model", NOT_AVAILABLE, "Windows didn't list the devices");
        return;
    }

    SP_DEVINFO_DATA device = { .cbSize = sizeof(device) };
    for (DWORD i = 0; SetupDiEnumDeviceInfo(devices, i, &device); i++)
    {
        wchar_t name[TEXT_LEN] = {};
        wchar_t driver[TEXT_LEN] = {};
        DWORD size = sizeof(name) - sizeof(wchar_t);
        if (SetupDiGetDeviceRegistryPropertyW(devices, &device, SPDRP_DEVICEDESC, nullptr,
                                              (BYTE*)name, size, nullptr))
        {
            add(section, "Model", to_utf8(name), "Windows' list of devices");
        }
        if (!SetupDiGetDeviceRegistryPropertyW(devices, &device, SPDRP_DRIVER, nullptr,
                                               (BYTE*)driver, size, nullptr))
        {
            continue;
        }

        std::wstring key = std::wstring(CLASS_KEY) + driver;
        std::string version;
        uint64_t memory = 0;
        if (registry_number(key.c_str(), L"HardwareInformation.qwMemorySize", memory))
        {
            add(section, "Memory", gigabytes(memory),
                "Registry, written by the graphics driver. Built-in graphics share main memory");
        }
        if (registry_text(key.c_str(), L"DriverVersion", version))
        {
            add(section, "Driver", version, "Registry, written when the driver was installed");
        }
    }
    SetupDiDestroyDeviceInfoList(devices);
    add_missing(section, "Load, heat", NOT_YET, NOT_IN_VERSION);
}

static void read_memory(PcInfo& info)
{
    PcSection& section = start_section(info, PcSectionId::MEMORY);
    MEMORYSTATUSEX memory = { .dwLength = sizeof(memory) };
    if (!GlobalMemoryStatusEx(&memory))
    {
        add_missing(section, "In use", NOT_AVAILABLE, "GlobalMemoryStatusEx failed");
        return;
    }

    uint64_t used = memory.ullTotalPhys - memory.ullAvailPhys;
    add(section, "Usable", gigabytes(memory.ullTotalPhys),
        "GlobalMemoryStatusEx: a little less than what is installed");
    add_gauge(section, "In use", gigabytes(used), "GlobalMemoryStatusEx",
              (double)used / (double)memory.ullTotalPhys);
    add_missing(section, "Sticks, speed", NOT_YET, NOT_IN_VERSION);
    if (memory.dwMemoryLoad >= HIGH_MEMORY_PERCENT)
    {
        info.problems.push_back("Memory is almost full: " + gigabytes(memory.ullAvailPhys) +
                                " left. Closing programs will help.");
    }
}

static void read_battery(PcInfo& info)
{
    PcSection& section = start_section(info, PcSectionId::BATTERY);
    SYSTEM_POWER_STATUS power = {};
    if (!GetSystemPowerStatus(&power) || power.BatteryFlag == UNKNOWN_STATUS)
    {
        add_missing(section, "Charge", NOT_AVAILABLE, "Windows doesn't know the battery's state");
        return;
    }
    if ((power.BatteryFlag & NO_BATTERY) != 0)
    {
        add(section, "Battery", "None", "GetSystemPowerStatus");
        return;
    }

    if (power.BatteryLifePercent <= 100)
    {
        add_gauge(section, "Charge", std::to_string(power.BatteryLifePercent) + "%",
                  "GetSystemPowerStatus", power.BatteryLifePercent / 100.0);
    }
    if (power.ACLineStatus != UNKNOWN_STATUS)
    {
        add(section, "Power", power.ACLineStatus == 1 ? "Plugged in" : "On battery",
            "GetSystemPowerStatus");
    }
    add_missing(section, "Wear, cycles", NOT_YET, NOT_IN_VERSION);
}

static void read_network(PcInfo& info)
{
    PcSection& section = start_section(info, PcSectionId::NETWORK);
    MIB_IF_TABLE2* table = nullptr;
    if (GetIfTable2(&table) != NO_ERROR)
    {
        add_missing(section, "Adapters", NOT_AVAILABLE, "GetIfTable2 failed");
        return;
    }

    for (ULONG i = 0; i < table->NumEntries; i++)
    {
        const MIB_IF_ROW2& row = table->Table[i];
        bool wifi = row.Type == IF_TYPE_IEEE80211;
        if (!row.InterfaceAndOperStatusFlags.HardwareInterface ||
            (!wifi && row.Type != IF_TYPE_ETHERNET_CSMACD))
        {
            continue;
        }
        add(section, wifi ? "Wi-Fi" : "Ethernet", to_utf8(row.Description), "GetIfTable2");
        bool up = row.OperStatus == IfOperStatusUp;
        add(section, "Link", up ? link_speed(row.ReceiveLinkSpeed) : "Not connected",
            "GetIfTable2: speed of the link, not of the internet connection");
    }
    FreeMibTable(table);
    if (section.items.empty())
    {
        add(section, "Adapters", "None found", "GetIfTable2");
    }
}

static void read_board(PcInfo& info)
{
    PcSection& section = start_section(info, PcSectionId::BOARD);
    for (const BoardValue& value : BOARD_VALUES)
    {
        std::string text;
        if (registry_text(BIOS_KEY, value.name, text))
        {
            add(section, value.label, text, "Registry, copied from the BIOS at startup");
        }
        else
        {
            add_missing(section, value.label, NOT_AVAILABLE, "The BIOS doesn't say");
        }
    }
}

static void read_windows(PcInfo& info)
{
    PcSection& section = start_section(info, PcSectionId::WINDOWS);
    std::string name;
    std::string release;
    std::string build;
    uint64_t revision = 0;
    registry_text(WINDOWS_KEY, L"ProductName", name);
    registry_text(WINDOWS_KEY, L"DisplayVersion", release);
    registry_text(WINDOWS_KEY, L"CurrentBuildNumber", build);
    registry_number(WINDOWS_KEY, L"UBR", revision);

    // Windows 11 still calls itself Windows 10 here; only the build number tells them apart.
    size_t ten = name.find("Windows 10");
    if (ten != std::string::npos && atoi(build.c_str()) >= FIRST_WINDOWS_11_BUILD)
    {
        name.replace(ten, strlen("Windows 10"), "Windows 11");
    }
    if (name.empty() || build.empty())
    {
        add_missing(section, "Version", NOT_AVAILABLE, "Not in the registry");
    }
    else
    {
        add(section, "Version", name + " " + release, "Registry; 10 or 11 by build number");
        add(section, "Build", build + "." + std::to_string(revision), "Registry");
    }

    uint64_t minutes = GetTickCount64() / 60000;
    char uptime[64] = {};
    snprintf(uptime, sizeof(uptime), "%llu d %llu h %llu min", minutes / 1440, minutes / 60 % 24,
             minutes % 60);
    add(section, "Uptime", uptime,
        "GetTickCount64. With fast startup, shutting down doesn't reset it; restarting does");
}

// Such as "14 (6 performance, 8 efficient), 20 threads". Empty on failure.
static std::string describe_cores()
{
    DWORD len = 0;
    GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &len);
    std::vector<BYTE> buffer(len);
    if (len == 0 ||
        !GetLogicalProcessorInformationEx(
            RelationProcessorCore, (SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*)buffer.data(), &len))
    {
        return "";
    }

    std::vector<int> classes;
    for (DWORD offset = 0; offset < len;)
    {
        const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX* core =
            (const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*)&buffer[offset];
        classes.push_back(core->Processor.EfficiencyClass);
        offset += core->Size;
    }

    int fastest = *std::max_element(classes.begin(), classes.end());
    int count = (int)classes.size();
    int fast = (int)std::count(classes.begin(), classes.end(), fastest);
    std::string text = std::to_string(count);
    if (fast != count)
    {
        text += " (" + std::to_string(fast) + " performance, " + std::to_string(count - fast) +
                " efficient)";
    }
    return text + ", " + std::to_string(GetActiveProcessorCount(ALL_PROCESSOR_GROUPS)) +
           " threads";
}

static std::string link_speed(uint64_t bits_per_second)
{
    char text[48] = {};
    double megabits = (double)bits_per_second / 1e6;
    if (megabits >= 1000.0)
    {
        snprintf(text, sizeof(text), "Connected, %.1f Gbit/s", megabits / 1000.0);
    }
    else
    {
        snprintf(text, sizeof(text), "Connected, %.0f Mbit/s", megabits);
    }
    return text;
}

static std::string gigabytes(uint64_t bytes)
{
    char text[32] = {};
    double amount = (double)bytes / BYTES_PER_GB;
    snprintf(text, sizeof(text), amount >= 100.0 ? "%.0f GB" : "%.1f GB", amount);
    return text;
}

// A text value under HKEY_LOCAL_MACHINE, without spaces around it. False if missing or empty.
static bool registry_text(const wchar_t* key, const wchar_t* name, std::string& text)
{
    wchar_t wide[TEXT_LEN] = {};
    DWORD size = sizeof(wide);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, key, name, RRF_RT_REG_SZ, nullptr, wide, &size) !=
        ERROR_SUCCESS)
    {
        return false;
    }
    text = to_utf8(wide);
    text.erase(0, text.find_first_not_of(' '));
    text.erase(text.find_last_not_of(' ') + 1);
    return !text.empty();
}

// A 32 or 64-bit number under HKEY_LOCAL_MACHINE. Some drivers store theirs as plain bytes.
static bool registry_number(const wchar_t* key, const wchar_t* name, uint64_t& number)
{
    number = 0;
    DWORD size = sizeof(number);
    DWORD types = RRF_RT_REG_DWORD | RRF_RT_REG_QWORD | RRF_RT_REG_BINARY;
    return RegGetValueW(HKEY_LOCAL_MACHINE, key, name, types, nullptr, &number, &size) ==
           ERROR_SUCCESS;
}

static std::string to_utf8(const wchar_t* wide)
{
    int len = WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
    if (len <= 1)
    {
        return "";
    }
    std::string text((size_t)len, 0);
    WideCharToMultiByte(CP_UTF8, 0, wide, -1, text.data(), len, nullptr, nullptr);
    text.resize((size_t)len - 1); // without the ending zero
    return text;
}

static uint64_t to_number(FILETIME time)
{
    return ((uint64_t)time.dwHighDateTime << 32) | time.dwLowDateTime;
}

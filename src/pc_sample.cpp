#include "pc_sample.hpp"

struct SampleItem
{
    PcSectionId section;
    const char* label;
    const char* value;
    float gauge = PC_NO_GAUGE;
    bool available = true;
};

static constexpr SampleItem ITEMS[] = {
    { PcSectionId::DRIVES, "C:", "212 GB free of 476 GB", 0.55f },
    { PcSectionId::DRIVES, "D:", "1540 GB free of 1863 GB", 0.17f },
    { PcSectionId::DRIVES, "Health, wear", "Not read yet", PC_NO_GAUGE, false },
    { PcSectionId::CPU, "Model", "Example Processor 8000" },
    { PcSectionId::CPU, "Cores", "8, 16 threads" },
    { PcSectionId::CPU, "Base clock", "3.6 GHz" },
    { PcSectionId::CPU, "Load", "23%", 0.23f },
    { PcSectionId::CPU, "Temperature", "Not available", PC_NO_GAUGE, false },
    { PcSectionId::GRAPHICS, "Model", "Example Graphics 700" },
    { PcSectionId::GRAPHICS, "Memory", "12.0 GB" },
    { PcSectionId::GRAPHICS, "Driver", "1.2.3.4" },
    { PcSectionId::GRAPHICS, "Load, heat", "Not read yet", PC_NO_GAUGE, false },
    { PcSectionId::MEMORY, "Usable", "31.9 GB" },
    { PcSectionId::MEMORY, "In use", "12.4 GB", 0.39f },
    { PcSectionId::MEMORY, "Sticks, speed", "Not read yet", PC_NO_GAUGE, false },
    { PcSectionId::BATTERY, "Charge", "84%", 0.84f },
    { PcSectionId::BATTERY, "Power", "On battery" },
    { PcSectionId::BATTERY, "Wear, cycles", "Not read yet", PC_NO_GAUGE, false },
    { PcSectionId::NETWORK, "Ethernet", "Example Ethernet Adapter" },
    { PcSectionId::NETWORK, "Link", "Connected, 2.5 Gbit/s" },
    { PcSectionId::NETWORK, "Wi-Fi", "Example Wi-Fi Adapter" },
    { PcSectionId::NETWORK, "Link", "Not connected" },
    { PcSectionId::BOARD, "PC maker", "Example Computers" },
    { PcSectionId::BOARD, "PC model", "Example PC" },
    { PcSectionId::BOARD, "BIOS version", "1.0" },
    { PcSectionId::WINDOWS, "Version", "Windows 11 Pro" },
    { PcSectionId::WINDOWS, "Uptime", "1 d 3 h 20 min" },
};

void pc_sample_init(PcInfo& info)
{
    info = PcInfo();
    for (int i = 0; i < PC_SECTION_COUNT; i++)
    {
        info.sections[(size_t)i].title = pc_section_title((PcSectionId)i);
    }
    for (const SampleItem& item : ITEMS)
    {
        info.sections[(size_t)item.section].items.push_back({ .label = item.label,
                                                              .value = item.value,
                                                              .source = "Made up",
                                                              .available = item.available,
                                                              .gauge = item.gauge });
    }
}

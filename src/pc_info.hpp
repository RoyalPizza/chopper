#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

// Reads what Windows already knows about this computer. Only ordinary user-mode calls: no physical
// drive is opened and no graphics driver library is loaded. See docs/design.md.

enum class PcSectionId
{
    DRIVES,
    CPU,
    GRAPHICS,
    MEMORY,
    BATTERY,
    NETWORK,
    BOARD,
    WINDOWS,
    COUNT,
};

constexpr int PC_SECTION_COUNT = (int)PcSectionId::COUNT;
constexpr float PC_NO_GAUGE = -1.0f;

struct PcItem
{
    std::string label;
    std::string value;
    std::string source;        // where the value came from, or why there is none
    bool available = true;     // false: value says why not
    float gauge = PC_NO_GAUGE; // 0 to 1 for a bar
};

struct PcSection
{
    std::string title;
    std::vector<PcItem> items;
};

struct PcInfo
{
    std::array<PcSection, PC_SECTION_COUNT> sections;
    std::vector<std::string> problems; // in plain words; empty if none were found

    // Processor times at the last refresh: the load is what changed since.
    uint64_t cpu_idle = 0;
    uint64_t cpu_total = 0;
};

const char* pc_section_title(PcSectionId id);

// Reads everything once. The processor load needs a pc_info_refresh some time later.
void pc_info_init(PcInfo& info);

// Reads again what can change while the program runs.
void pc_info_refresh(PcInfo& info);

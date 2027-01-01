#include "report.hpp"

#include "version.hpp"

#include <algorithm>

constexpr size_t LABEL_COLUMN = 16;

std::string report_text(const PcInfo& info)
{
    std::string text = "Chopper " APP_VERSION "\n\n" + report_health(info) + "\n";
    for (const PcSection& section : info.sections)
    {
        text += "\n" + section.title + "\n";
        for (const PcItem& item : section.items)
        {
            std::string label = item.label;
            label.resize(std::max(LABEL_COLUMN, label.size() + 1), ' ');
            text += "  " + label + item.value + "  [" + item.source + "]\n";
        }
    }
    return text;
}

std::string report_health(const PcInfo& info)
{
    if (info.problems.empty())
    {
        return "Space and memory are fine. Drive and battery wear aren't checked yet.";
    }
    std::string text;
    for (const std::string& problem : info.problems)
    {
        text += (text.empty() ? "" : " ") + problem;
    }
    return text;
}

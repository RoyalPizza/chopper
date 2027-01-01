#pragma once

#include "pc_info.hpp"

#include <string>

// Everything in info as plain text to paste, with the source of each value.
std::string report_text(const PcInfo& info);

// One line that sums up the problems found, and what wasn't checked.
std::string report_health(const PcInfo& info);

#pragma once

#include "pc_info.hpp"

#include "mado.hpp"

#include <string>

// What the window shows. It knows nothing about Win32; main.cpp acts on what it asks for.
struct App
{
    PcInfo info;
    MadoScroll scroll;
    std::string status = "Updates every 2 seconds";

    // From the last frame, for the window.
    MadoTitleBar title;
    MadoRect drag_area;       // the part of the title bar that moves the window
    bool copy_report = false; // the button was clicked
};

// Builds one frame. Call it between mado_begin_frame and mado_end_frame.
void app_frame(App& app, int width, int height, bool maximized);

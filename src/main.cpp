#include "app.hpp"
#include "log.hpp"
#include "pc_sample.hpp"
#include "report.hpp"

#include "mado.hpp"

#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>

#include <algorithm>
#include <cstdio>
#include <string>

// The window, in plain Win32, and the command line.

constexpr const wchar_t* WINDOW_CLASS = L"Chopper";
constexpr const wchar_t* WINDOW_TITLE = L"Chopper";
constexpr int ICON_ID = 1;        // in app.rc
constexpr int WINDOW_WIDTH = 980; // at 100% scale
constexpr int WINDOW_HEIGHT = 820;
constexpr int MIN_WINDOW_WIDTH = 520;
constexpr int MIN_WINDOW_HEIGHT = 400;
constexpr float BASE_DPI = 96.0f;
constexpr float RESIZE_BORDER = 6.0f; // inside the window's edge, at 100% scale
// Stops Windows from painting its own frame when the window gains or loses focus.
constexpr LPARAM NO_FRAME_REPAINT = -1;
constexpr double REFRESH_SECONDS = 2.0;
constexpr DWORD LOAD_SAMPLE_MS = 500; // between the two readings a processor load needs

struct KeyMap
{
    WPARAM virtual_key;
    MadoKey key;
};

static constexpr KeyMap KEY_MAP[] = {
    { VK_RETURN, MadoKey::ENTER },   { VK_ESCAPE, MadoKey::ESCAPE },
    { VK_BACK, MadoKey::BACKSPACE }, { VK_DELETE, MadoKey::DELETE_KEY },
    { VK_TAB, MadoKey::TAB },        { VK_SPACE, MadoKey::SPACE },
    { VK_LEFT, MadoKey::LEFT },      { VK_RIGHT, MadoKey::RIGHT },
    { VK_UP, MadoKey::UP },          { VK_DOWN, MadoKey::DOWN },
    { VK_HOME, MadoKey::HOME },      { VK_END, MadoKey::END },
    { VK_PRIOR, MadoKey::PAGE_UP },  { VK_NEXT, MadoKey::PAGE_DOWN },
    { VK_MENU, MadoKey::ALT },
};

static HWND window = nullptr;
static bool running = true;
static int buttons_down = 0;
static bool tracking_mouse = false;
static bool tracking_frame = false;
static double next_refresh = 0.0;
static App app;

static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);
static int print_report();
static int save_screenshot(const wchar_t* path, bool sample);
static void refresh_when_due();
static int wait_ms();
static bool create_window(HINSTANCE instance);
static void draw_frame();
static float window_scale();
static LRESULT hit_test(LPARAM lparam);
static void on_calc_size(WPARAM wparam, LPARAM lparam);
static void on_maximize_button(UINT msg, LPARAM lparam);
static void on_mouse_move(LPARAM lparam);
static void on_mouse_down(MadoMouse button, LPARAM lparam, int clicks);
static void on_mouse_up(MadoMouse button);
static void on_dpi_changed(const RECT* suggested);
static MadoKey find_key(WPARAM virtual_key);
static int modifiers_held();
static bool write_clipboard(const std::string& text);
static double seconds_now();

// chopper                      opens the window
// chopper --report             prints everything as text
// chopper --screenshot <file>  saves a picture of the window as a PNG, without showing it;
//                             with --sample after it, of a made-up computer
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show)
{
    if (__argc == 2 && wcscmp(__wargv[1], L"--report") == 0)
    {
        return print_report();
    }
    if (!create_window(instance))
    {
        return 1;
    }
    if (!mado_init(window))
    {
        log_error("starting Mado: %s", mado_error());
        return 1;
    }
    if (__argc >= 3 && wcscmp(__wargv[1], L"--screenshot") == 0)
    {
        bool sample = __argc == 4 && wcscmp(__wargv[3], L"--sample") == 0;
        return save_screenshot(__wargv[2], sample);
    }

    pc_info_init(app.info);
    next_refresh = seconds_now() + REFRESH_SECONDS;
    ShowWindow(window, show);
    while (running)
    {
        MSG msg = {};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!running)
        {
            break;
        }

        refresh_when_due();
        int wait = wait_ms();
        if (wait == 0)
        {
            draw_frame();
            DwmFlush(); // at most one frame per screen refresh
            continue;
        }
        MsgWaitForMultipleObjectsEx(0, nullptr, wait < 0 ? INFINITE : (DWORD)wait, QS_ALLINPUT,
                                    MWMO_INPUTAVAILABLE);
    }
    return 0;
}

static int print_report()
{
    // A window program has no output of its own: use the console it was started from, unless
    // the output already goes to a file or another program.
    if (GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) == FILE_TYPE_UNKNOWN &&
        AttachConsole(ATTACH_PARENT_PROCESS))
    {
        FILE* stream = nullptr;
        if (freopen_s(&stream, "CONOUT$", "w", stdout) != 0)
        {
            return 1;
        }
    }
    pc_info_init(app.info);
    Sleep(LOAD_SAMPLE_MS);
    pc_info_refresh(app.info);
    log_output("%s", report_text(app.info).c_str());
    return 0;
}

static int save_screenshot(const wchar_t* path, bool sample)
{
    if (sample)
    {
        pc_sample_init(app.info);
    }
    else
    {
        pc_info_init(app.info);
        Sleep(LOAD_SAMPLE_MS);
        pc_info_refresh(app.info);
    }
    draw_frame();

    char utf8[MAX_PATH * 3] = {};
    WideCharToMultiByte(CP_UTF8, 0, path, -1, utf8, sizeof(utf8) - 1, nullptr, nullptr);
    bool saved = mado_save_png(utf8);
    if (!saved)
    {
        log_error("saving the picture: %s", mado_error());
    }
    mado_shutdown();
    return saved ? 0 : 1;
}

// Nothing is read while the window is minimized.
static void refresh_when_due()
{
    if (IsIconic(window) || seconds_now() < next_refresh)
    {
        return;
    }
    pc_info_refresh(app.info);
    next_refresh = seconds_now() + REFRESH_SECONDS;
    mado_request_frame();
}

// How long to sleep: until Mado or the next refresh needs it, or -1 for until the next message.
static int wait_ms()
{
    if (IsIconic(window))
    {
        return -1;
    }
    double now = seconds_now();
    int refresh = std::max(1, (int)((next_refresh - now) * 1000.0) + 1);
    int mado = mado_wait_ms(now);
    return mado < 0 ? refresh : std::min(mado, refresh);
}

static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    switch (msg)
    {
        // Drawn from here and not only from the main loop, because Windows runs its own loop
        // while the window is being moved or resized.
        case WM_PAINT:
            ValidateRect(hwnd, nullptr);
            mado_invalidate();
            draw_frame();
            return 0;

        case WM_ERASEBKGND:
            return 1;

        case WM_NCCALCSIZE:
            on_calc_size(wparam, lparam);
            return 0;

        case WM_NCHITTEST:
            return hit_test(lparam);

        case WM_NCACTIVATE:
            return DefWindowProcW(hwnd, msg, wparam, NO_FRAME_REPAINT);

        // Windows only shows the snap layouts over a maximize button of its own, so ours claims
        // to be one and its mouse messages come here.
        case WM_NCMOUSEMOVE:
        case WM_NCLBUTTONDOWN:
        case WM_NCLBUTTONDBLCLK:
        case WM_NCLBUTTONUP:
            if (wparam == HTMAXBUTTON)
            {
                on_maximize_button(msg, lparam);
                return 0;
            }
            break;
        case WM_NCMOUSELEAVE:
            tracking_frame = false;
            mado_mouse_leave();
            return 0;

        case WM_GETMINMAXINFO:
        {
            MINMAXINFO* info = (MINMAXINFO*)lparam;
            info->ptMinTrackSize.x = (LONG)((float)MIN_WINDOW_WIDTH * window_scale());
            info->ptMinTrackSize.y = (LONG)((float)MIN_WINDOW_HEIGHT * window_scale());
            return 0;
        }

        case WM_SIZE:
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case WM_DPICHANGED:
            on_dpi_changed((const RECT*)lparam);
            return 0;

        case WM_SETCURSOR:
            if (LOWORD(lparam) == HTCLIENT)
            {
                return TRUE; // set after each frame, in draw_frame
            }
            break;

        case WM_MOUSEMOVE:
            on_mouse_move(lparam);
            return 0;
        case WM_MOUSELEAVE:
            tracking_mouse = false;
            mado_mouse_leave();
            return 0;

        case WM_LBUTTONDOWN:
            on_mouse_down(MadoMouse::LEFT, lparam, 1);
            return 0;
        case WM_LBUTTONDBLCLK:
            on_mouse_down(MadoMouse::LEFT, lparam, 2);
            return 0;
        case WM_RBUTTONDOWN:
        case WM_RBUTTONDBLCLK:
            on_mouse_down(MadoMouse::RIGHT, lparam, 1);
            return 0;
        case WM_MBUTTONDOWN:
        case WM_MBUTTONDBLCLK:
            on_mouse_down(MadoMouse::MIDDLE, lparam, 1);
            return 0;
        case WM_LBUTTONUP:
            on_mouse_up(MadoMouse::LEFT);
            return 0;
        case WM_RBUTTONUP:
            on_mouse_up(MadoMouse::RIGHT);
            return 0;
        case WM_MBUTTONUP:
            on_mouse_up(MadoMouse::MIDDLE);
            return 0;

        case WM_MOUSEWHEEL:
            mado_mouse_wheel(0.0f, (float)GET_WHEEL_DELTA_WPARAM(wparam) / (float)WHEEL_DELTA);
            return 0;
        case WM_MOUSEHWHEEL:
            mado_mouse_wheel((float)GET_WHEEL_DELTA_WPARAM(wparam) / (float)WHEEL_DELTA, 0.0f);
            return 0;

        case WM_CAPTURECHANGED:
            if (buttons_down != 0 && (HWND)lparam != hwnd)
            {
                buttons_down = 0;
                mado_focus_lost();
            }
            return 0;

        case WM_KILLFOCUS:
            buttons_down = 0;
            mado_focus_lost();
            return 0;

        case WM_KEYDOWN:
            mado_key_down(find_key(wparam), modifiers_held());
            return 0;

        // Alt+F4 and Alt+Space keep their Windows meaning.
        case WM_SYSKEYDOWN:
            if ((wparam == VK_F4 || wparam == VK_SPACE) && GetKeyState(VK_MENU) < 0)
            {
                break;
            }
            mado_key_down(find_key(wparam), modifiers_held());
            return 0;
        case WM_SYSCHAR:
            if (wparam == VK_SPACE)
            {
                break;
            }
            return 0; // no beep for Alt with a letter

        case WM_KEYUP:
        case WM_SYSKEYUP:
            mado_key_up(find_key(wparam), modifiers_held());
            return 0;

        case WM_DESTROY:
            mado_shutdown();
            running = false;
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

static bool create_window(HINSTANCE instance)
{
    WNDCLASSEXW window_class = {};
    window_class.cbSize = sizeof(window_class);
    window_class.style = CS_DBLCLKS;
    window_class.lpfnWndProc = window_proc;
    window_class.hInstance = instance;
    window_class.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(ICON_ID));
    window_class.lpszClassName = WINDOW_CLASS;
    if (RegisterClassExW(&window_class) == 0)
    {
        log_error("RegisterClassExW failed: %lu", GetLastError());
        return false;
    }
    window = CreateWindowExW(0, WINDOW_CLASS, WINDOW_TITLE, WS_OVERLAPPEDWINDOW, CW_USEDEFAULT,
                             CW_USEDEFAULT, WINDOW_WIDTH, WINDOW_HEIGHT, nullptr, nullptr,
                             instance, nullptr);
    if (window == nullptr)
    {
        log_error("CreateWindowExW failed: %lu", GetLastError());
        return false;
    }
    SetWindowPos(window, nullptr, 0, 0, (int)((float)WINDOW_WIDTH * window_scale()),
                 (int)((float)WINDOW_HEIGHT * window_scale()),
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_ROUND;
    DwmSetWindowAttribute(window, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners));
    return true;
}

static void draw_frame()
{
    RECT client = {};
    GetClientRect(window, &client);
    if (client.right == 0 || client.bottom == 0)
    {
        return;
    }
    mado_begin_frame(client.right, client.bottom, window_scale(), seconds_now());
    app_frame(app, client.right, client.bottom, IsZoomed(window) != FALSE);
    if (!mado_end_frame())
    {
        log_error("drawing: %s", mado_error());
    }

    const LPCWSTR CURSORS[] = { IDC_ARROW, IDC_IBEAM, IDC_HAND, IDC_SIZEWE, IDC_SIZENS };
    SetCursor(LoadCursorW(nullptr, CURSORS[(int)mado_cursor()]));
    if (app.copy_report)
    {
        bool copied = write_clipboard(report_text(app.info));
        app.status = copied ? "Report copied" : "Couldn't copy: another program has the clipboard";
        mado_request_frame();
    }

    // After the frame, because these send messages that may draw another.
    if (app.title.minimize)
    {
        ShowWindow(window, SW_MINIMIZE);
    }
    else if (app.title.maximize)
    {
        ShowWindow(window, IsZoomed(window) ? SW_RESTORE : SW_MAXIMIZE);
    }
    else if (app.title.close)
    {
        PostMessageW(window, WM_CLOSE, 0, 0);
    }
}

static float window_scale()
{
    return (float)GetDpiForWindow(window) / BASE_DPI;
}

static LRESULT hit_test(LPARAM lparam)
{
    POINT point = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
    ScreenToClient(window, &point);
    RECT client = {};
    GetClientRect(window, &client);

    if (!IsZoomed(window))
    {
        // Which third of the frame, as a row and column into this table.
        static constexpr LRESULT EDGES[3][3] = {
            { HTTOPLEFT, HTTOP, HTTOPRIGHT },
            { HTLEFT, HTCLIENT, HTRIGHT },
            { HTBOTTOMLEFT, HTBOTTOM, HTBOTTOMRIGHT },
        };
        LONG border = (LONG)(RESIZE_BORDER * window_scale());
        int column = point.x < border ? 0 : (point.x >= client.right - border ? 2 : 1);
        int row = point.y < border ? 0 : (point.y >= client.bottom - border ? 2 : 1);
        if (EDGES[row][column] != HTCLIENT)
        {
            return EDGES[row][column];
        }
    }

    // With a menu or dialog open, a click on the title bar closes the menu or does nothing.
    if (mado_popup_open())
    {
        return HTCLIENT;
    }
    if (mado_contains(app.title.maximize_button, (float)point.x, (float)point.y))
    {
        return HTMAXBUTTON;
    }
    return mado_contains(app.drag_area, (float)point.x, (float)point.y) ? HTCAPTION : HTCLIENT;
}

// The whole window is ours to draw: no title bar or border from Windows.
static void on_calc_size(WPARAM wparam, LPARAM lparam)
{
    if (wparam == TRUE && IsZoomed(window))
    {
        // A maximized window hangs over the screen's edges by its frame: pull it back in.
        RECT* rect = &((NCCALCSIZE_PARAMS*)lparam)->rgrc[0];
        UINT dpi = GetDpiForWindow(window);
        int frame = GetSystemMetricsForDpi(SM_CXFRAME, dpi) +
                    GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
        InflateRect(rect, -frame, -frame);
    }
}

static void on_maximize_button(UINT msg, LPARAM lparam)
{
    if (!tracking_frame)
    {
        TRACKMOUSEEVENT track = { sizeof(track), TME_LEAVE | TME_NONCLIENT, window, 0 };
        tracking_frame = TrackMouseEvent(&track) != FALSE;
    }
    POINT point = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
    ScreenToClient(window, &point);
    mado_mouse_move((float)point.x, (float)point.y);
    if (msg == WM_NCLBUTTONDOWN || msg == WM_NCLBUTTONDBLCLK)
    {
        mado_mouse_down(MadoMouse::LEFT, 1);
    }
    else if (msg == WM_NCLBUTTONUP)
    {
        mado_mouse_up(MadoMouse::LEFT);
    }
}

static void on_mouse_move(LPARAM lparam)
{
    if (!tracking_mouse)
    {
        TRACKMOUSEEVENT track = { sizeof(track), TME_LEAVE, window, 0 };
        tracking_mouse = TrackMouseEvent(&track) != FALSE;
    }
    mado_mouse_move((float)GET_X_LPARAM(lparam), (float)GET_Y_LPARAM(lparam));
}

static void on_mouse_down(MadoMouse button, LPARAM lparam, int clicks)
{
    // Captured, so a drag that leaves the window still ends here.
    if (buttons_down == 0)
    {
        SetCapture(window);
    }
    buttons_down |= 1 << (int)button;
    mado_mouse_move((float)GET_X_LPARAM(lparam), (float)GET_Y_LPARAM(lparam));
    mado_mouse_down(button, clicks);
}

static void on_mouse_up(MadoMouse button)
{
    buttons_down &= ~(1 << (int)button);
    mado_mouse_up(button);
    if (buttons_down == 0)
    {
        ReleaseCapture();
    }
}

static void on_dpi_changed(const RECT* suggested)
{
    SetWindowPos(window, nullptr, suggested->left, suggested->top,
                 suggested->right - suggested->left, suggested->bottom - suggested->top,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    InvalidateRect(window, nullptr, FALSE);
}

static MadoKey find_key(WPARAM virtual_key)
{
    if (virtual_key >= 'A' && virtual_key <= 'Z')
    {
        return (MadoKey)((int)MadoKey::A + (int)(virtual_key - 'A'));
    }
    if (virtual_key >= '0' && virtual_key <= '9')
    {
        return (MadoKey)((int)MadoKey::DIGIT_0 + (int)(virtual_key - '0'));
    }
    if (virtual_key >= VK_F1 && virtual_key <= VK_F12)
    {
        return (MadoKey)((int)MadoKey::F1 + (int)(virtual_key - VK_F1));
    }
    for (const KeyMap& map : KEY_MAP)
    {
        if (map.virtual_key == virtual_key)
        {
            return map.key;
        }
    }
    return MadoKey::NONE;
}

static int modifiers_held()
{
    int modifiers = 0;
    modifiers |= GetKeyState(VK_CONTROL) < 0 ? MADO_CTRL : 0;
    modifiers |= GetKeyState(VK_SHIFT) < 0 ? MADO_SHIFT : 0;
    modifiers |= GetKeyState(VK_MENU) < 0 ? MADO_ALT : 0;
    return modifiers;
}

static bool write_clipboard(const std::string& text)
{
    int len = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
    HGLOBAL data = GlobalAlloc(GMEM_MOVEABLE, (size_t)len * sizeof(wchar_t));
    wchar_t* wide = data != nullptr ? (wchar_t*)GlobalLock(data) : nullptr;
    if (wide == nullptr)
    {
        return false;
    }
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, wide, len);
    GlobalUnlock(data);

    bool taken = false;
    if (OpenClipboard(window))
    {
        EmptyClipboard();
        taken = SetClipboardData(CF_UNICODETEXT, data) != nullptr; // the clipboard owns it now
        CloseClipboard();
    }
    if (!taken)
    {
        GlobalFree(data);
    }
    return taken;
}

static double seconds_now()
{
    LARGE_INTEGER frequency = {};
    LARGE_INTEGER now = {};
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&now);
    return (double)now.QuadPart / (double)frequency.QuadPart;
}

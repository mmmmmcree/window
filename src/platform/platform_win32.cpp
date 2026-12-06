#include "platform/platform.h"

#include <window/core/error.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <windowsx.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <memory>
#include <new>
#include <ranges>
#include <string_view>

namespace lcf::win::platform {

namespace {

namespace stdr = std::ranges;
using clock_t = std::chrono::steady_clock;

constexpr UINT k_wm_app_wake = WM_APP + 0x0401u;
constexpr UINT k_wm_dpi_changed = 0x02E0u;
constexpr UINT k_wm_mouse_hwheel = 0x020Eu;
constexpr DWORD k_create_waitable_timer_high_resolution = 0x00000002u;
constexpr USHORT k_hid_usage_page_generic = 0x01u;
constexpr USHORT k_hid_usage_generic_mouse = 0x02u;

using SetProcessDpiAwarenessContextFn = BOOL(WINAPI *)(HANDLE);
using SetProcessDpiAwarenessFn = HRESULT(WINAPI *)(int);
using GetDpiForWindowFn = UINT(WINAPI *)(HWND);
using GetDpiForMonitorFn = HRESULT(WINAPI *)(HMONITOR, int, UINT *, UINT *);
using AdjustWindowRectExForDpiFn = BOOL(WINAPI *)(LPRECT, DWORD, BOOL, DWORD, UINT);
using CreateWaitableTimerExWFn = HANDLE(WINAPI *)(LPSECURITY_ATTRIBUTES, LPCWSTR, DWORD, DWORD);

struct Win32DisplayData;

struct Win32WindowData
{
    Win32DisplayData * m_display_p = nullptr;
    PlatformHost * m_host_p = nullptr;
    HWND m_hwnd = nullptr;
    WindowId m_id {};
    std::uint32_t m_slot_index = 0;

    WindowStateSnapshot m_state {};
    WINDOWPLACEMENT m_saved_placement {};
    DWORD m_saved_style = WS_OVERLAPPEDWINDOW;
    DWORD m_saved_ex_style = WS_EX_APPWINDOW;
    bool m_has_saved_placement = false;

    LogicalSize m_min_size {};
    LogicalSize m_max_size {};
    bool m_has_min_size = false;
    bool m_has_max_size = false;
    bool m_resizable = true;
    bool m_borderless = false;
    bool m_high_dpi = true;

    MouseButtonFlags m_mouse_buttons = MouseButtonFlags::eNone;
    float m_last_mouse_x = 0.0f;
    float m_last_mouse_y = 0.0f;
    bool m_has_last_mouse = false;
    bool m_mouse_inside = false;

    bool m_in_size_move = false;
    bool m_in_menu_loop = false;
    bool m_clip_active = false;
    bool m_raw_input_active = false;
    bool m_has_last_raw_abs = false;
    LONG m_last_raw_abs_x = 0;
    LONG m_last_raw_abs_y = 0;
    bool m_suppress_events = false;
};

struct Win32DisplayData
{
    PlatformHost * m_host_p = nullptr;
    HINSTANCE m_hinstance = nullptr;
    HMODULE m_shcore_dll = nullptr;
    ATOM m_class_atom = 0;
    std::atomic<HWND> m_wake_hwnd {nullptr};
    HANDLE m_waitable_timer = nullptr;
    DWORD m_owner_tid = 0;
    wchar_t m_class_name[48] {};

    GetDpiForWindowFn m_get_dpi_for_window = nullptr;
    GetDpiForMonitorFn m_get_dpi_for_monitor = nullptr;
    AdjustWindowRectExForDpiFn m_adjust_window_rect_for_dpi = nullptr;
    bool m_initialized = false;
};

static_assert(sizeof(Win32DisplayData) <= sizeof(PlatformDisplayStorage));
static_assert(alignof(Win32DisplayData) <= alignof(PlatformDisplayStorage));
static_assert(sizeof(Win32WindowData) <= sizeof(PlatformWindowStorage));
static_assert(alignof(Win32WindowData) <= alignof(PlatformWindowStorage));

Win32DisplayData & display_of(PlatformDisplayStorage & storage) noexcept
{
    return *std::launder(reinterpret_cast<Win32DisplayData *>(storage.m_bytes));
}

const Win32DisplayData & display_of(const PlatformDisplayStorage & storage) noexcept
{
    return *std::launder(reinterpret_cast<const Win32DisplayData *>(storage.m_bytes));
}

Win32WindowData & window_of(PlatformWindowStorage & storage) noexcept
{
    return *std::launder(reinterpret_cast<Win32WindowData *>(storage.m_bytes));
}

std::atomic<std::uint64_t> s_class_sequence {1};

void enable_process_dpi_awareness(HMODULE shcore_dll) noexcept
{
    static std::atomic<bool> s_configured {false};
    if (s_configured.exchange(true, std::memory_order_acq_rel)) { return; }

    if (const HMODULE user32 = GetModuleHandleW(L"user32.dll")) {
        const auto set_ctx = reinterpret_cast<SetProcessDpiAwarenessContextFn>(
            reinterpret_cast<void *>(GetProcAddress(user32, "SetProcessDpiAwarenessContext")));
        if (set_ctx) {
            // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 = (DPI_AWARENESS_CONTEXT)-4
            if (set_ctx(reinterpret_cast<HANDLE>(static_cast<std::intptr_t>(-4)))) {
                return;
            }
        }
    }
    if (shcore_dll) {
        const auto set_awareness = reinterpret_cast<SetProcessDpiAwarenessFn>(
            reinterpret_cast<void *>(GetProcAddress(shcore_dll, "SetProcessDpiAwareness")));
        if (set_awareness) {
            // PROCESS_PER_MONITOR_DPI_AWARE = 2
            if (SUCCEEDED(set_awareness(2))) {
                return;
            }
        }
    }
    SetProcessDPIAware();
}

UINT query_monitor_dpi(const Win32DisplayData & display, HMONITOR monitor) noexcept
{
    if (display.m_get_dpi_for_monitor and monitor) {
        UINT dpi_x = 96;
        UINT dpi_y = 96;
        if (SUCCEEDED(display.m_get_dpi_for_monitor(monitor, 0, &dpi_x, &dpi_y)) and dpi_x > 0) {
            return dpi_x;
        }
    }
    if (HDC hdc = GetDC(nullptr)) {
        const int dpi = GetDeviceCaps(hdc, LOGPIXELSX);
        ReleaseDC(nullptr, hdc);
        if (dpi > 0) { return static_cast<UINT>(dpi); }
    }
    return 96u;
}

UINT query_window_dpi(const Win32DisplayData & display, HWND hwnd) noexcept
{
    if (display.m_get_dpi_for_window and hwnd) {
        const UINT dpi = display.m_get_dpi_for_window(hwnd);
        if (dpi > 0) { return dpi; }
    }
    return query_monitor_dpi(display, MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST));
}

bool adjust_rect_for_dpi(
    const Win32DisplayData & display,
    RECT & rect,
    DWORD style,
    DWORD ex_style,
    UINT dpi) noexcept
{
    if (display.m_adjust_window_rect_for_dpi) {
        return display.m_adjust_window_rect_for_dpi(&rect, style, FALSE, ex_style, dpi) != FALSE;
    }
    return AdjustWindowRectEx(&rect, style, FALSE, ex_style) != FALSE;
}

std::uint32_t scale_logical_to_pixel(std::uint32_t logical, float scale) noexcept
{
    const float scaled = std::round(static_cast<float>(logical) * scale);
    return scaled < 1.0f ? 1u : static_cast<std::uint32_t>(scaled);
}

std::uint32_t scale_pixel_to_logical(std::uint32_t pixel, float scale) noexcept
{
    if (pixel == 0u) { return 0u; }
    const float inv = scale > 0.0f ? (static_cast<float>(pixel) / scale) : static_cast<float>(pixel);
    const float rounded = std::round(inv);
    return rounded < 1.0f ? 1u : static_cast<std::uint32_t>(rounded);
}

// Converts UTF-8 string_view into a null-terminated UTF-16 buffer (stack buffer -> zero heap allocs).
std::size_t utf8_to_utf16(std::string_view utf8, wchar_t * dst, std::size_t dst_cap) noexcept
{
    if (dst_cap == 0) { return 0; }
    if (utf8.empty()) {
        dst[0] = L'\0';
        return 0;
    }
    const int src_len = utf8.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())
        ? std::numeric_limits<int>::max()
        : static_cast<int>(utf8.size());
    const int max_out = static_cast<int>(dst_cap - 1u);
    int written = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), src_len, dst, max_out);
    if (written <= 0) {
        // Fallback: copy ASCII prefix if string exceeded stack capacity.
        const auto prefix = utf8.substr(0, dst_cap - 1u);
        stdr::transform(prefix, dst, [](char c) noexcept {
            const auto uc = static_cast<unsigned char>(c);
            return uc < 0x80u ? static_cast<wchar_t>(uc) : L'?';
        });
        dst[prefix.size()] = L'\0';
        return prefix.size();
    }
    dst[written] = L'\0';
    return static_cast<std::size_t>(written);
}

DisplayInfo build_display_info(const Win32DisplayData & display, HMONITOR monitor, std::uint32_t id) noexcept
{
    DisplayInfo info {};
    info.m_id = id;
    MONITORINFOEXW mi {};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(monitor, &mi)) {
        info.m_origin = {static_cast<std::int32_t>(mi.rcMonitor.left), static_cast<std::int32_t>(mi.rcMonitor.top)};
        info.m_pixel_size = {
            static_cast<std::uint32_t>(std::max<LONG>(0, mi.rcMonitor.right - mi.rcMonitor.left)),
            static_cast<std::uint32_t>(std::max<LONG>(0, mi.rcMonitor.bottom - mi.rcMonitor.top)),
        };
        info.m_work_origin = {static_cast<std::int32_t>(mi.rcWork.left), static_cast<std::int32_t>(mi.rcWork.top)};
        info.m_work_size = {
            static_cast<std::uint32_t>(std::max<LONG>(0, mi.rcWork.right - mi.rcWork.left)),
            static_cast<std::uint32_t>(std::max<LONG>(0, mi.rcWork.bottom - mi.rcWork.top)),
        };
        info.m_is_primary = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0u;

        DEVMODEW dm {};
        dm.dmSize = sizeof(dm);
        if (EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &dm) and dm.dmDisplayFrequency > 1u) {
            info.m_refresh_rate_hz = static_cast<float>(dm.dmDisplayFrequency);
        }
    }
    const float scale = static_cast<float>(query_monitor_dpi(display, monitor)) / 96.0f;
    info.m_scale = {scale, scale};
    return info;
}

DWORD compute_windowed_style(bool resizable, bool borderless) noexcept
{
    if (borderless) {
        DWORD style = WS_POPUP | WS_CLIPCHILDREN | WS_CLIPSIBLINGS;
        if (resizable) { style |= WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX; }
        return style;
    }
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN | WS_CLIPSIBLINGS;
    if (resizable) {
        style |= WS_THICKFRAME | WS_MAXIMIZEBOX;
    }
    return style;
}

KeyModFlags query_key_mods() noexcept
{
    KeyModFlags mods = KeyModFlags::eNone;
    if ((GetKeyState(VK_SHIFT) & 0x8000) != 0)                                     { mods |= KeyModFlags::eShift; }
    if ((GetKeyState(VK_CONTROL) & 0x8000) != 0)                                   { mods |= KeyModFlags::eControl; }
    if ((GetKeyState(VK_MENU) & 0x8000) != 0)                                      { mods |= KeyModFlags::eAlt; }
    if (((GetKeyState(VK_LWIN) | GetKeyState(VK_RWIN)) & 0x8000) != 0)             { mods |= KeyModFlags::eSuper; }
    if ((GetKeyState(VK_CAPITAL) & 0x0001) != 0)                                   { mods |= KeyModFlags::eCapsLock; }
    if ((GetKeyState(VK_NUMLOCK) & 0x0001) != 0)                                   { mods |= KeyModFlags::eNumLock; }
    return mods;
}

// Translates Win32 PS/2 Set 1 scancode + extended bit into physical KeyCode (SDL3/GLFW aligned).
KeyCode translate_scancode(WPARAM wparam, LPARAM lparam, std::uint32_t & out_scancode) noexcept
{
    const std::uint16_t raw_sc = static_cast<std::uint16_t>((static_cast<std::uint64_t>(lparam) >> 16u) & 0xFFu);
    const bool extended = (static_cast<std::uint64_t>(lparam) & (1ull << 24u)) != 0u;
    out_scancode = extended ? (0xE000u | raw_sc) : raw_sc;

    if (wparam == VK_PAUSE) { return KeyCode::ePause; }
    if (wparam == VK_SNAPSHOT) { return KeyCode::ePrintScreen; }

    if (not extended) {
        switch (raw_sc) {
            case 0x01: return KeyCode::eEscape;
            case 0x02: return KeyCode::eDigit1;
            case 0x03: return KeyCode::eDigit2;
            case 0x04: return KeyCode::eDigit3;
            case 0x05: return KeyCode::eDigit4;
            case 0x06: return KeyCode::eDigit5;
            case 0x07: return KeyCode::eDigit6;
            case 0x08: return KeyCode::eDigit7;
            case 0x09: return KeyCode::eDigit8;
            case 0x0A: return KeyCode::eDigit9;
            case 0x0B: return KeyCode::eDigit0;
            case 0x0C: return KeyCode::eMinus;
            case 0x0D: return KeyCode::eEqual;
            case 0x0E: return KeyCode::eBackspace;
            case 0x0F: return KeyCode::eTab;
            case 0x10: return KeyCode::eQ;
            case 0x11: return KeyCode::eW;
            case 0x12: return KeyCode::eE;
            case 0x13: return KeyCode::eR;
            case 0x14: return KeyCode::eT;
            case 0x15: return KeyCode::eY;
            case 0x16: return KeyCode::eU;
            case 0x17: return KeyCode::eI;
            case 0x18: return KeyCode::eO;
            case 0x19: return KeyCode::eP;
            case 0x1A: return KeyCode::eLeftBracket;
            case 0x1B: return KeyCode::eRightBracket;
            case 0x1C: return KeyCode::eEnter;
            case 0x1D: return KeyCode::eLeftControl;
            case 0x1E: return KeyCode::eA;
            case 0x1F: return KeyCode::eS;
            case 0x20: return KeyCode::eD;
            case 0x21: return KeyCode::eF;
            case 0x22: return KeyCode::eG;
            case 0x23: return KeyCode::eH;
            case 0x24: return KeyCode::eJ;
            case 0x25: return KeyCode::eK;
            case 0x26: return KeyCode::eL;
            case 0x27: return KeyCode::eSemicolon;
            case 0x28: return KeyCode::eApostrophe;
            case 0x29: return KeyCode::eGrave;
            case 0x2A: return KeyCode::eLeftShift;
            case 0x2B: return KeyCode::eBackslash;
            case 0x2C: return KeyCode::eZ;
            case 0x2D: return KeyCode::eX;
            case 0x2E: return KeyCode::eC;
            case 0x2F: return KeyCode::eV;
            case 0x30: return KeyCode::eB;
            case 0x31: return KeyCode::eN;
            case 0x32: return KeyCode::eM;
            case 0x33: return KeyCode::eComma;
            case 0x34: return KeyCode::ePeriod;
            case 0x35: return KeyCode::eSlash;
            case 0x36: return KeyCode::eRightShift;
            case 0x37: return KeyCode::eKpMultiply;
            case 0x38: return KeyCode::eLeftAlt;
            case 0x39: return KeyCode::eSpace;
            case 0x3A: return KeyCode::eCapsLock;
            case 0x3B: return KeyCode::eF1;
            case 0x3C: return KeyCode::eF2;
            case 0x3D: return KeyCode::eF3;
            case 0x3E: return KeyCode::eF4;
            case 0x3F: return KeyCode::eF5;
            case 0x40: return KeyCode::eF6;
            case 0x41: return KeyCode::eF7;
            case 0x42: return KeyCode::eF8;
            case 0x43: return KeyCode::eF9;
            case 0x44: return KeyCode::eF10;
            case 0x45: return KeyCode::ePause;
            case 0x46: return KeyCode::eScrollLock;
            case 0x47: return KeyCode::eKp7;
            case 0x48: return KeyCode::eKp8;
            case 0x49: return KeyCode::eKp9;
            case 0x4A: return KeyCode::eKpSubtract;
            case 0x4B: return KeyCode::eKp4;
            case 0x4C: return KeyCode::eKp5;
            case 0x4D: return KeyCode::eKp6;
            case 0x4E: return KeyCode::eKpAdd;
            case 0x4F: return KeyCode::eKp1;
            case 0x50: return KeyCode::eKp2;
            case 0x51: return KeyCode::eKp3;
            case 0x52: return KeyCode::eKp0;
            case 0x53: return KeyCode::eKpDecimal;
            case 0x57: return KeyCode::eF11;
            case 0x58: return KeyCode::eF12;
            case 0x59: return KeyCode::eKpEqual;
            case 0x64: return KeyCode::eF13;
            case 0x65: return KeyCode::eF14;
            case 0x66: return KeyCode::eF15;
            case 0x67: return KeyCode::eF16;
            case 0x68: return KeyCode::eF17;
            case 0x69: return KeyCode::eF18;
            case 0x6A: return KeyCode::eF19;
            case 0x6B: return KeyCode::eF20;
            case 0x6C: return KeyCode::eF21;
            case 0x6D: return KeyCode::eF22;
            case 0x6E: return KeyCode::eF23;
            case 0x76: return KeyCode::eF24;
            default:   return KeyCode::eUnknown;
        }
    }

    switch (raw_sc) {
        case 0x1C: return KeyCode::eKpEnter;
        case 0x1D: return KeyCode::eRightControl;
        case 0x35: return KeyCode::eKpDivide;
        case 0x36: return KeyCode::eRightShift;
        case 0x37: return KeyCode::ePrintScreen;
        case 0x38: return KeyCode::eRightAlt;
        case 0x45: return KeyCode::eNumLock;
        case 0x46: return KeyCode::ePause;
        case 0x47: return KeyCode::eHome;
        case 0x48: return KeyCode::eUp;
        case 0x49: return KeyCode::ePageUp;
        case 0x4B: return KeyCode::eLeft;
        case 0x4D: return KeyCode::eRight;
        case 0x4F: return KeyCode::eEnd;
        case 0x50: return KeyCode::eDown;
        case 0x51: return KeyCode::ePageDown;
        case 0x52: return KeyCode::eInsert;
        case 0x53: return KeyCode::eDelete;
        case 0x5B: return KeyCode::eLeftSuper;
        case 0x5C: return KeyCode::eRightSuper;
        case 0x5D: return KeyCode::eMenu;
        default:   return KeyCode::eUnknown;
    }
}

void publish_state(Win32WindowData & win) noexcept
{
    if (win.m_host_p) {
        win.m_host_p->storeWindowState(win.m_slot_index, win.m_state);
    }
}

void emit_event(Win32WindowData & win, EventPayload payload) noexcept
{
    if (win.m_suppress_events or not win.m_host_p) { return; }
    win.m_host_p->pushEvent(Event {
        .m_window_id = win.m_id,
        .m_timestamp = clock_t::now(),
        .m_payload = payload,
    });
}

void refresh_client_geometry(Win32WindowData & win) noexcept
{
    if (not win.m_hwnd) { return; }
    RECT client {};
    if (GetClientRect(win.m_hwnd, &client)) {
        const std::uint32_t pw = static_cast<std::uint32_t>(std::max<LONG>(0, client.right - client.left));
        const std::uint32_t ph = static_cast<std::uint32_t>(std::max<LONG>(0, client.bottom - client.top));
        const float scale = win.m_state.m_scale.m_x > 0.0f ? win.m_state.m_scale.m_x : 1.0f;
        win.m_state.m_pixel_size = {pw, ph};
        win.m_state.m_logical_size = {scale_pixel_to_logical(pw, scale), scale_pixel_to_logical(ph, scale)};
    }
    POINT origin {0, 0};
    if (ClientToScreen(win.m_hwnd, &origin)) {
        win.m_state.m_position = {static_cast<std::int32_t>(origin.x), static_cast<std::int32_t>(origin.y)};
    }
}

bool get_client_screen_rect(HWND hwnd, RECT & out_rect) noexcept
{
    if (not GetClientRect(hwnd, &out_rect)) { return false; }
    POINT tl {out_rect.left, out_rect.top};
    POINT br {out_rect.right, out_rect.bottom};
    if (not ClientToScreen(hwnd, &tl) or not ClientToScreen(hwnd, &br)) { return false; }
    out_rect.left = tl.x;
    out_rect.top = tl.y;
    out_rect.right = br.x;
    out_rect.bottom = br.y;
    return out_rect.right > out_rect.left and out_rect.bottom > out_rect.top;
}

void recenter_cursor_in_client(Win32WindowData & win) noexcept
{
    RECT screen_rc {};
    if (not get_client_screen_rect(win.m_hwnd, screen_rc)) { return; }
    const int cx = (screen_rc.left + screen_rc.right) / 2;
    const int cy = (screen_rc.top + screen_rc.bottom) / 2;
    SetCursorPos(cx, cy);
}

void set_raw_mouse_enabled(Win32WindowData & win, bool enable) noexcept
{
    if (enable == win.m_raw_input_active) { return; }
    RAWINPUTDEVICE rid {};
    rid.usUsagePage = k_hid_usage_page_generic;
    rid.usUsage = k_hid_usage_generic_mouse;
    if (enable) {
        rid.dwFlags = 0;
        rid.hwndTarget = win.m_hwnd;
    } else {
        rid.dwFlags = RIDEV_REMOVE;
        rid.hwndTarget = nullptr;
    }
    if (RegisterRawInputDevices(&rid, 1u, sizeof(rid)) != FALSE) {
        win.m_raw_input_active = enable;
        win.m_has_last_raw_abs = false;
    }
}

void sync_cursor_capture(Win32WindowData & win) noexcept
{
    if (not win.m_hwnd) { return; }
    const bool allow_lock = win.m_state.m_focused
        and win.m_state.m_visible
        and not win.m_state.m_minimized
        and not win.m_in_size_move
        and not win.m_in_menu_loop;

    const bool want_clip = allow_lock
        and (win.m_state.m_cursor_mode == CursorMode::eConfined or win.m_state.m_cursor_mode == CursorMode::eLocked);
    const bool want_raw = allow_lock and (win.m_state.m_cursor_mode == CursorMode::eLocked);

    if (want_clip) {
        RECT screen_rc {};
        if (get_client_screen_rect(win.m_hwnd, screen_rc)) {
            if (ClipCursor(&screen_rc) != FALSE) {
                win.m_clip_active = true;
            }
        }
    } else if (win.m_clip_active) {
        ClipCursor(nullptr);
        win.m_clip_active = false;
    }

    if (want_raw) {
        const bool newly_locked = not win.m_raw_input_active;
        set_raw_mouse_enabled(win, true);
        if (newly_locked) {
            recenter_cursor_in_client(win);
        }
    } else if (win.m_raw_input_active) {
        set_raw_mouse_enabled(win, false);
    }

    // Refresh cursor appearance immediately when the pointer is over the client area.
    POINT cursor_pos {};
    RECT screen_rc {};
    if (GetCursorPos(&cursor_pos) and get_client_screen_rect(win.m_hwnd, screen_rc) and PtInRect(&screen_rc, cursor_pos)) {
        if (allow_lock and (win.m_state.m_cursor_mode == CursorMode::eHidden or win.m_state.m_cursor_mode == CursorMode::eLocked)) {
            SetCursor(nullptr);
        } else {
            SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)));
        }
    }
}

void handle_mouse_button(Win32WindowData & win, MouseButton button, bool pressed, LPARAM lparam) noexcept
{
    const float x = static_cast<float>(GET_X_LPARAM(lparam));
    const float y = static_cast<float>(GET_Y_LPARAM(lparam));
    win.m_last_mouse_x = x;
    win.m_last_mouse_y = y;
    win.m_has_last_mouse = true;

    const MouseButtonFlags bit = to_mouse_button_flag(button);
    const MouseButtonFlags prev_buttons = win.m_mouse_buttons;
    if (pressed) {
        win.m_mouse_buttons |= bit;
        if (prev_buttons == MouseButtonFlags::eNone and win.m_state.m_cursor_mode != CursorMode::eLocked) {
            SetCapture(win.m_hwnd);
        }
    } else {
        win.m_mouse_buttons &= ~bit;
        if (win.m_mouse_buttons == MouseButtonFlags::eNone and GetCapture() == win.m_hwnd) {
            ReleaseCapture();
        }
    }

    emit_event(win, MouseButtonEvent {
        .m_button = button,
        .m_x = x,
        .m_y = y,
        .m_mods = query_key_mods(),
        .m_buttons = win.m_mouse_buttons,
        .m_pressed = pressed,
    });
}

void handle_raw_input(Win32WindowData & win, LPARAM lparam) noexcept
{
    if (win.m_state.m_cursor_mode != CursorMode::eLocked or not win.m_state.m_focused or win.m_in_size_move) {
        return;
    }

    alignas(8) std::byte stack_buf[sizeof(RAWINPUT) + 64] {};
    UINT size = sizeof(stack_buf);
    if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lparam), RID_INPUT, stack_buf, &size, sizeof(RAWINPUTHEADER)) == static_cast<UINT>(-1)) {
        return;
    }

    const auto * raw = reinterpret_cast<const RAWINPUT *>(stack_buf);
    if (raw->header.dwType != RIM_TYPEMOUSE) { return; }

    float dx = 0.0f;
    float dy = 0.0f;
    if ((raw->data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE) != 0u) {
        // RDP / virtualized absolute mouse fallback (same strategy as GLFW).
        const bool is_virtual_desktop = (raw->data.mouse.usFlags & MOUSE_VIRTUAL_DESKTOP) != 0u;
        const int width = GetSystemMetrics(is_virtual_desktop ? SM_CXVIRTUALSCREEN : SM_CXSCREEN);
        const int height = GetSystemMetrics(is_virtual_desktop ? SM_CYVIRTUALSCREEN : SM_CYSCREEN);
        const LONG abs_x = static_cast<LONG>((static_cast<double>(raw->data.mouse.lLastX) / 65535.0) * width);
        const LONG abs_y = static_cast<LONG>((static_cast<double>(raw->data.mouse.lLastY) / 65535.0) * height);
        if (win.m_has_last_raw_abs) {
            dx = static_cast<float>(abs_x - win.m_last_raw_abs_x);
            dy = static_cast<float>(abs_y - win.m_last_raw_abs_y);
        }
        win.m_last_raw_abs_x = abs_x;
        win.m_last_raw_abs_y = abs_y;
        win.m_has_last_raw_abs = true;
    } else {
        dx = static_cast<float>(raw->data.mouse.lLastX);
        dy = static_cast<float>(raw->data.mouse.lLastY);
    }

    if (dx != 0.0f or dy != 0.0f) {
        emit_event(win, MouseMoveEvent {
            .m_x = win.m_last_mouse_x,
            .m_y = win.m_last_mouse_y,
            .m_delta_x = dx,
            .m_delta_y = dy,
            .m_buttons = win.m_mouse_buttons,
            .m_is_relative = true,
        });
        recenter_cursor_in_client(win);
    }
}

LRESULT CALLBACK win32_wnd_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) noexcept
{
    if (msg == WM_NCCREATE) {
        const auto * cs = reinterpret_cast<const CREATESTRUCTW *>(lparam);
        if (cs and cs->lpCreateParams) {
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        }
        return DefWindowProcW(hwnd, msg, wparam, lparam);
    }

    if (msg == k_wm_app_wake) {
        return 0;
    }

    auto * win_p = reinterpret_cast<Win32WindowData *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (not win_p) {
        return DefWindowProcW(hwnd, msg, wparam, lparam);
    }
    auto & win = *win_p;

    switch (msg) {
        case WM_ERASEBKGND: {
            // Suppress GDI background erase to avoid white/black flicker during live resize.
            return 1;
        }

        case WM_CLOSE: {
            win.m_state.m_close_requested = true;
            publish_state(win);
            emit_event(win, CloseRequestedEvent {});
            return 0;
        }

        case WM_SIZE: {
            const std::uint32_t pw = static_cast<std::uint32_t>(LOWORD(lparam));
            const std::uint32_t ph = static_cast<std::uint32_t>(HIWORD(lparam));
            const bool minimized = (wparam == SIZE_MINIMIZED);
            const bool maximized = (wparam == SIZE_MAXIMIZED);
            const bool prev_minimized = win.m_state.m_minimized;
            const bool prev_maximized = win.m_state.m_maximized;
            const PixelSize prev_pixel = win.m_state.m_pixel_size;

            const float scale = win.m_state.m_scale.m_x > 0.0f ? win.m_state.m_scale.m_x : 1.0f;
            win.m_state.m_pixel_size = {pw, ph};
            win.m_state.m_logical_size = {scale_pixel_to_logical(pw, scale), scale_pixel_to_logical(ph, scale)};
            win.m_state.m_minimized = minimized;
            win.m_state.m_maximized = maximized;

            const bool size_changed = (win.m_state.m_pixel_size != prev_pixel);
            if (size_changed) {
                ++win.m_state.m_resize_epoch;
            }
            publish_state(win);

            if (minimized != prev_minimized) {
                emit_event(win, MinimizeEvent {.m_minimized = minimized});
                sync_cursor_capture(win);
            }
            if (maximized != prev_maximized) {
                emit_event(win, MaximizeEvent {.m_maximized = maximized});
            }
            if (size_changed) {
                const ResizeEvent resize_ev {
                    .m_pixel_size = win.m_state.m_pixel_size,
                    .m_logical_size = win.m_state.m_logical_size,
                    .m_epoch = win.m_state.m_resize_epoch,
                };
                emit_event(win, resize_ev);
                if (not win.m_suppress_events and win.m_host_p) {
                    win.m_host_p->notifyLiveResize(win.m_id, resize_ev);
                }
                if (win.m_clip_active) {
                    sync_cursor_capture(win);
                }
            }
            return 0;
        }

        case WM_MOVE: {
            const Position pos {
                static_cast<std::int32_t>(static_cast<short>(LOWORD(lparam))),
                static_cast<std::int32_t>(static_cast<short>(HIWORD(lparam))),
            };
            if (pos != win.m_state.m_position) {
                win.m_state.m_position = pos;
                publish_state(win);
                emit_event(win, MoveEvent {.m_position = pos});
                if (win.m_clip_active) {
                    sync_cursor_capture(win);
                }
            }
            return 0;
        }

        case k_wm_dpi_changed: {
            const UINT dpi = HIWORD(wparam);
            const float scale = dpi > 0 ? static_cast<float>(dpi) / 96.0f : 1.0f;
            win.m_state.m_scale = {scale, scale};
            // Always apply Windows' suggested rect to avoid cross-monitor resize feedback loops.
            if (const auto * suggested = reinterpret_cast<const RECT *>(lparam)) {
                SetWindowPos(
                    hwnd,
                    nullptr,
                    suggested->left,
                    suggested->top,
                    suggested->right - suggested->left,
                    suggested->bottom - suggested->top,
                    SWP_NOZORDER | SWP_NOACTIVATE);
            }
            refresh_client_geometry(win);
            publish_state(win);
            emit_event(win, DpiChangedEvent {
                .m_scale = win.m_state.m_scale,
                .m_pixel_size = win.m_state.m_pixel_size,
                .m_logical_size = win.m_state.m_logical_size,
            });
            return 0;
        }

        case WM_GETMINMAXINFO: {
            if (win.m_has_min_size or win.m_has_max_size) {
                auto * mmi = reinterpret_cast<MINMAXINFO *>(lparam);
                const UINT dpi = win.m_display_p ? query_window_dpi(*win.m_display_p, hwnd) : 96u;
                const float scale = static_cast<float>(dpi) / 96.0f;
                const DWORD style = static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_STYLE));
                const DWORD ex_style = static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_EXSTYLE));
                RECT frame {0, 0, 0, 0};
                if (win.m_display_p) {
                    adjust_rect_for_dpi(*win.m_display_p, frame, style, ex_style, dpi);
                }
                const LONG extra_w = frame.right - frame.left;
                const LONG extra_h = frame.bottom - frame.top;
                if (win.m_has_min_size) {
                    mmi->ptMinTrackSize.x = static_cast<LONG>(scale_logical_to_pixel(win.m_min_size.m_width, scale)) + extra_w;
                    mmi->ptMinTrackSize.y = static_cast<LONG>(scale_logical_to_pixel(win.m_min_size.m_height, scale)) + extra_h;
                }
                if (win.m_has_max_size) {
                    mmi->ptMaxTrackSize.x = static_cast<LONG>(scale_logical_to_pixel(win.m_max_size.m_width, scale)) + extra_w;
                    mmi->ptMaxTrackSize.y = static_cast<LONG>(scale_logical_to_pixel(win.m_max_size.m_height, scale)) + extra_h;
                }
                return 0;
            }
            break;
        }

        case WM_SETFOCUS: {
            win.m_state.m_focused = true;
            publish_state(win);
            emit_event(win, FocusEvent {.m_focused = true});
            sync_cursor_capture(win);
            return 0;
        }

        case WM_KILLFOCUS: {
            win.m_state.m_focused = false;
            win.m_mouse_buttons = MouseButtonFlags::eNone;
            if (GetCapture() == hwnd) { ReleaseCapture(); }
            publish_state(win);
            sync_cursor_capture(win);
            emit_event(win, FocusEvent {.m_focused = false});
            return 0;
        }

        case WM_ENTERSIZEMOVE: {
            win.m_in_size_move = true;
            sync_cursor_capture(win);
            return 0;
        }

        case WM_EXITSIZEMOVE: {
            win.m_in_size_move = false;
            sync_cursor_capture(win);
            return 0;
        }

        case WM_ENTERMENULOOP: {
            win.m_in_menu_loop = true;
            sync_cursor_capture(win);
            return 0;
        }

        case WM_EXITMENULOOP: {
            win.m_in_menu_loop = false;
            sync_cursor_capture(win);
            return 0;
        }

        case WM_SETCURSOR: {
            if (LOWORD(lparam) == HTCLIENT) {
                const bool hide = win.m_state.m_focused
                    and not win.m_in_size_move
                    and not win.m_in_menu_loop
                    and (win.m_state.m_cursor_mode == CursorMode::eHidden or win.m_state.m_cursor_mode == CursorMode::eLocked);
                if (hide) {
                    SetCursor(nullptr);
                    return TRUE;
                }
            }
            break;
        }

        case WM_CAPTURECHANGED: {
            win.m_mouse_buttons = MouseButtonFlags::eNone;
            return 0;
        }

        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
        case WM_KEYUP:
        case WM_SYSKEYUP: {
            const bool pressed = (msg == WM_KEYDOWN or msg == WM_SYSKEYDOWN);
            const bool repeat = pressed and ((static_cast<std::uint64_t>(lparam) & (1ull << 30u)) != 0u);
            const bool extended = (static_cast<std::uint64_t>(lparam) & (1ull << 24u)) != 0u;

            // Filter synthetic Left-Control injected by Windows right before AltGr (Right-Alt).
            if (wparam == VK_CONTROL and not extended) {
                MSG next {};
                const DWORD current_time = static_cast<DWORD>(GetMessageTime());
                if (PeekMessageW(&next, hwnd, 0, 0, PM_NOREMOVE)) {
                    if ((next.message == WM_KEYDOWN or next.message == WM_SYSKEYDOWN
                         or next.message == WM_KEYUP or next.message == WM_SYSKEYUP)
                        and next.wParam == VK_MENU
                        and ((static_cast<std::uint64_t>(next.lParam) & (1ull << 24u)) != 0u)
                        and next.time == current_time) {
                        return 0;
                    }
                }
            }

            std::uint32_t native_scancode = 0;
            KeyCode key = translate_scancode(wparam, lparam, native_scancode);
            if (key == KeyCode::eUnknown and wparam == VK_SHIFT) {
                const UINT mapped = MapVirtualKeyW(static_cast<UINT>((lparam >> 16) & 0xFF), MAPVK_VSC_TO_VK_EX);
                key = (mapped == VK_RSHIFT) ? KeyCode::eRightShift : KeyCode::eLeftShift;
            }

            emit_event(win, KeyEvent {
                .m_key = key,
                .m_native_scancode = native_scancode,
                .m_mods = query_key_mods(),
                .m_pressed = pressed,
                .m_repeat = repeat,
            });

            // Preserve Alt+F4 close shortcut while preventing F10 / bare Alt from stalling in system menu.
            if (msg == WM_SYSKEYDOWN and wparam == VK_F4) {
                return DefWindowProcW(hwnd, msg, wparam, lparam);
            }
            if (msg == WM_SYSKEYDOWN or msg == WM_SYSKEYUP) {
                return 0;
            }
            return 0;
        }

        case WM_INPUT: {
            handle_raw_input(win, lparam);
            return DefWindowProcW(hwnd, msg, wparam, lparam);
        }

        case WM_MOUSEMOVE: {
            if (not win.m_mouse_inside) {
                win.m_mouse_inside = true;
                TRACKMOUSEEVENT tme {};
                tme.cbSize = sizeof(tme);
                tme.dwFlags = TME_LEAVE;
                tme.hwndTrack = hwnd;
                TrackMouseEvent(&tme);
                emit_event(win, MouseEnterLeaveEvent {.m_entered = true});
            }

            if (win.m_state.m_cursor_mode == CursorMode::eLocked and win.m_state.m_focused and not win.m_in_size_move) {
                return 0;
            }

            const float x = static_cast<float>(GET_X_LPARAM(lparam));
            const float y = static_cast<float>(GET_Y_LPARAM(lparam));
            const float dx = win.m_has_last_mouse ? (x - win.m_last_mouse_x) : 0.0f;
            const float dy = win.m_has_last_mouse ? (y - win.m_last_mouse_y) : 0.0f;
            win.m_last_mouse_x = x;
            win.m_last_mouse_y = y;
            win.m_has_last_mouse = true;

            emit_event(win, MouseMoveEvent {
                .m_x = x,
                .m_y = y,
                .m_delta_x = dx,
                .m_delta_y = dy,
                .m_buttons = win.m_mouse_buttons,
                .m_is_relative = false,
            });
            return 0;
        }

        case WM_MOUSELEAVE: {
            win.m_mouse_inside = false;
            win.m_has_last_mouse = false;
            emit_event(win, MouseEnterLeaveEvent {.m_entered = false});
            return 0;
        }

        case WM_LBUTTONDOWN: handle_mouse_button(win, MouseButton::eLeft, true, lparam); return 0;
        case WM_LBUTTONUP:   handle_mouse_button(win, MouseButton::eLeft, false, lparam); return 0;
        case WM_RBUTTONDOWN: handle_mouse_button(win, MouseButton::eRight, true, lparam); return 0;
        case WM_RBUTTONUP:   handle_mouse_button(win, MouseButton::eRight, false, lparam); return 0;
        case WM_MBUTTONDOWN: handle_mouse_button(win, MouseButton::eMiddle, true, lparam); return 0;
        case WM_MBUTTONUP:   handle_mouse_button(win, MouseButton::eMiddle, false, lparam); return 0;
        case WM_XBUTTONDOWN: {
            const MouseButton btn = (GET_XBUTTON_WPARAM(wparam) == XBUTTON1) ? MouseButton::eX1 : MouseButton::eX2;
            handle_mouse_button(win, btn, true, lparam);
            return TRUE;
        }
        case WM_XBUTTONUP: {
            const MouseButton btn = (GET_XBUTTON_WPARAM(wparam) == XBUTTON1) ? MouseButton::eX1 : MouseButton::eX2;
            handle_mouse_button(win, btn, false, lparam);
            return TRUE;
        }

        case WM_MOUSEWHEEL: {
            const float delta = static_cast<float>(GET_WHEEL_DELTA_WPARAM(wparam)) / static_cast<float>(WHEEL_DELTA);
            emit_event(win, MouseScrollEvent {
                .m_delta_x = 0.0f,
                .m_delta_y = delta,
                .m_mode = ScrollMode::eLines,
                .m_mods = query_key_mods(),
            });
            return 0;
        }

        case k_wm_mouse_hwheel: {
            const float delta = static_cast<float>(GET_WHEEL_DELTA_WPARAM(wparam)) / static_cast<float>(WHEEL_DELTA);
            emit_event(win, MouseScrollEvent {
                .m_delta_x = delta,
                .m_delta_y = 0.0f,
                .m_mode = ScrollMode::eLines,
                .m_mods = query_key_mods(),
            });
            return 0;
        }

        case WM_SHOWWINDOW: {
            win.m_state.m_visible = (wparam != FALSE);
            publish_state(win);
            sync_cursor_capture(win);
            return 0;
        }

        case WM_DESTROY: {
            if (win.m_clip_active) {
                ClipCursor(nullptr);
                win.m_clip_active = false;
            }
            if (win.m_raw_input_active) {
                set_raw_mouse_enabled(win, false);
            }
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            return 0;
        }

        default: break;
    }

    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

struct MonitorEnumContext
{
    const Win32DisplayData * m_display_p = nullptr;
    std::size_t m_target_index = 0;
    std::size_t m_count = 0;
    bool m_found = false;
    DisplayInfo m_result {};
};

BOOL CALLBACK monitor_enum_proc(HMONITOR monitor, HDC, LPRECT, LPARAM lparam) noexcept
{
    auto * ctx = reinterpret_cast<MonitorEnumContext *>(lparam);
    if (ctx->m_display_p and ctx->m_count == ctx->m_target_index and not ctx->m_found) {
        ctx->m_result = build_display_info(*ctx->m_display_p, monitor, static_cast<std::uint32_t>(ctx->m_count));
        ctx->m_found = true;
    }
    ++ctx->m_count;
    return TRUE;
}

struct MonitorListContext
{
    const Win32DisplayData * m_display_p = nullptr;
    std::span<DisplayInfo> m_out {};
    std::size_t m_written = 0;
};

BOOL CALLBACK monitor_list_proc(HMONITOR monitor, HDC, LPRECT, LPARAM lparam) noexcept
{
    auto * ctx = reinterpret_cast<MonitorListContext *>(lparam);
    if (ctx->m_written >= ctx->m_out.size()) { return FALSE; }
    ctx->m_out[ctx->m_written] = build_display_info(
        *ctx->m_display_p,
        monitor,
        static_cast<std::uint32_t>(ctx->m_written));
    ++ctx->m_written;
    return ctx->m_written < ctx->m_out.size() ? TRUE : FALSE;
}

} // namespace

BackendKind backend_kind() noexcept
{
    return BackendKind::eWin32;
}

std::error_code display_init(PlatformDisplayStorage & storage, PlatformHost & host) noexcept
{
    auto * disp = std::construct_at(reinterpret_cast<Win32DisplayData *>(storage.m_bytes));
    disp->m_host_p = &host;
    disp->m_hinstance = GetModuleHandleW(nullptr);
    disp->m_owner_tid = GetCurrentThreadId();
    disp->m_shcore_dll = LoadLibraryW(L"shcore.dll");

    enable_process_dpi_awareness(disp->m_shcore_dll);

    if (const HMODULE user32 = GetModuleHandleW(L"user32.dll")) {
        disp->m_get_dpi_for_window = reinterpret_cast<GetDpiForWindowFn>(
            reinterpret_cast<void *>(GetProcAddress(user32, "GetDpiForWindow")));
        disp->m_adjust_window_rect_for_dpi = reinterpret_cast<AdjustWindowRectExForDpiFn>(
            reinterpret_cast<void *>(GetProcAddress(user32, "AdjustWindowRectExForDpi")));
    }
    if (disp->m_shcore_dll) {
        disp->m_get_dpi_for_monitor = reinterpret_cast<GetDpiForMonitorFn>(
            reinterpret_cast<void *>(GetProcAddress(disp->m_shcore_dll, "GetDpiForMonitor")));
    }
    if (const HMODULE kernel32 = GetModuleHandleW(L"kernel32.dll")) {
        const auto create_timer_ex = reinterpret_cast<CreateWaitableTimerExWFn>(
            reinterpret_cast<void *>(GetProcAddress(kernel32, "CreateWaitableTimerExW")));
        if (create_timer_ex) {
            disp->m_waitable_timer = create_timer_ex(nullptr, nullptr, k_create_waitable_timer_high_resolution, TIMER_ALL_ACCESS);
        }
    }

    const std::uint64_t seq = s_class_sequence.fetch_add(1u, std::memory_order_relaxed);
    std::swprintf(disp->m_class_name, std::size(disp->m_class_name), L"LCFWin_%lu_%llu",
        static_cast<unsigned long>(GetCurrentProcessId()),
        static_cast<unsigned long long>(seq));

    WNDCLASSEXW wc {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
    wc.lpfnWndProc = &win32_wnd_proc;
    wc.hInstance = disp->m_hinstance;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.hbrBackground = nullptr; // Avoid GDI background flash on resize.
    wc.lpszClassName = disp->m_class_name;

    disp->m_class_atom = RegisterClassExW(&wc);
    if (disp->m_class_atom == 0) {
        display_shutdown(storage, host);
        return make_error_code(errc::platform_init_failed);
    }

    // Message-only helper window guarantees reliable cross-thread wake() even during modal loops.
    HWND wake_hwnd = CreateWindowExW(
        0,
        disp->m_class_name,
        L"",
        0,
        0, 0, 0, 0,
        HWND_MESSAGE,
        nullptr,
        disp->m_hinstance,
        nullptr);
    if (not wake_hwnd) {
        display_shutdown(storage, host);
        return make_error_code(errc::platform_init_failed);
    }
    disp->m_wake_hwnd.store(wake_hwnd, std::memory_order_release);
    disp->m_initialized = true;
    return {};
}

void display_shutdown(PlatformDisplayStorage & storage, PlatformHost &) noexcept
{
    auto & disp = display_of(storage);
    if (HWND wake_hwnd = disp.m_wake_hwnd.exchange(nullptr, std::memory_order_acq_rel)) {
        DestroyWindow(wake_hwnd);
    }
    if (disp.m_class_atom != 0) {
        UnregisterClassW(disp.m_class_name, disp.m_hinstance);
        disp.m_class_atom = 0;
    }
    if (disp.m_waitable_timer) {
        CloseHandle(disp.m_waitable_timer);
        disp.m_waitable_timer = nullptr;
    }
    if (disp.m_shcore_dll) {
        FreeLibrary(disp.m_shcore_dll);
        disp.m_shcore_dll = nullptr;
    }
    disp.m_initialized = false;
    std::destroy_at(&disp);
}

std::expected<DisplayInfo, std::error_code> get_primary_display(const PlatformDisplayStorage & storage) noexcept
{
    const auto & disp = display_of(storage);
    HMONITOR primary = MonitorFromPoint(POINT {0, 0}, MONITOR_DEFAULTTOPRIMARY);
    if (not primary) { return std::unexpected(make_error_code(errc::display_query_failed)); }
    return build_display_info(disp, primary, 0u);
}

std::size_t get_display_count(const PlatformDisplayStorage &) noexcept
{
    MonitorEnumContext ctx {};
    EnumDisplayMonitors(nullptr, nullptr, &monitor_enum_proc, reinterpret_cast<LPARAM>(&ctx));
    return ctx.m_count;
}

std::expected<DisplayInfo, std::error_code> get_display(const PlatformDisplayStorage & storage, std::size_t index) noexcept
{
    const auto & disp = display_of(storage);
    MonitorEnumContext ctx {
        .m_display_p = &disp,
        .m_target_index = index,
    };
    EnumDisplayMonitors(nullptr, nullptr, &monitor_enum_proc, reinterpret_cast<LPARAM>(&ctx));
    if (not ctx.m_found) {
        return std::unexpected(make_error_code(errc::display_query_failed));
    }
    return ctx.m_result;
}

std::span<DisplayInfo> query_displays(const PlatformDisplayStorage & storage, std::span<DisplayInfo> out) noexcept
{
    if (out.empty()) { return {}; }
    const auto & disp = display_of(storage);
    MonitorListContext ctx {
        .m_display_p = &disp,
        .m_out = out,
    };
    EnumDisplayMonitors(nullptr, nullptr, &monitor_list_proc, reinterpret_cast<LPARAM>(&ctx));
    return out.first(ctx.m_written);
}

StepReport drive_one(PlatformDisplayStorage & storage, PlatformHost & host) noexcept
{
    auto & disp = display_of(storage);
    MSG msg {};
    if (not PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        (void)host.consumeWakeFlag();
        return StepReport::make_from_idle();
    }
    if (msg.hwnd == disp.m_wake_hwnd.load(std::memory_order_relaxed) and msg.message == k_wm_app_wake) {
        (void)host.consumeWakeFlag();
        return StepReport::make_from_succeeded(0u);
    }
    if (msg.message == WM_QUIT) {
        return StepReport::make_from_stopped();
    }
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
    return StepReport::make_from_succeeded(1u);
}

StepReport pump_events(PlatformDisplayStorage & storage, PlatformHost & host, std::size_t max_count) noexcept
{
    auto & disp = display_of(storage);
    const HWND wake_hwnd = disp.m_wake_hwnd.load(std::memory_order_relaxed);
    std::uint64_t processed = 0;
    MSG msg {};
    while (max_count == 0 or processed < max_count) {
        if (not PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            break;
        }
        if (msg.hwnd == wake_hwnd and msg.message == k_wm_app_wake) {
            (void)host.consumeWakeFlag();
            continue;
        }
        if (msg.message == WM_QUIT) {
            return StepReport::make_from_stopped(processed);
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
        ++processed;
    }
    if (processed == 0u) {
        (void)host.consumeWakeFlag();
        return StepReport::make_from_idle();
    }
    return StepReport::make_from_succeeded(processed);
}

bool has_pending_os_events(const PlatformDisplayStorage &) noexcept
{
    MSG msg {};
    return PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE) != FALSE;
}

std::error_code wait_until(
    PlatformDisplayStorage & storage,
    PlatformHost & host,
    std::chrono::steady_clock::time_point deadline) noexcept
{
    auto & disp = display_of(storage);
    if (host.consumeWakeFlag()) { return {}; }
    if (has_pending_os_events(storage)) { return {}; }

    if (deadline == clock_t::time_point::max()) {
        MsgWaitForMultipleObjectsEx(0, nullptr, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        (void)host.consumeWakeFlag();
        return {};
    }

    const auto now = clock_t::now();
    if (deadline <= now) { return {}; }

    if (disp.m_waitable_timer) {
        const auto remaining_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(deadline - now).count();
        const LONGLONG ticks_100ns = std::max<LONGLONG>(1, (remaining_ns + 99) / 100);
        LARGE_INTEGER due {};
        due.QuadPart = -ticks_100ns;
        if (SetWaitableTimer(disp.m_waitable_timer, &due, 0, nullptr, nullptr, FALSE) != FALSE) {
            HANDLE handles[1] {disp.m_waitable_timer};
            MsgWaitForMultipleObjectsEx(1, handles, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            CancelWaitableTimer(disp.m_waitable_timer);
            (void)host.consumeWakeFlag();
            return {};
        }
    }

    const auto remaining_ms = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count();
    const DWORD timeout_ms = remaining_ms >= static_cast<long long>(INFINITE - 1u)
        ? (INFINITE - 1u)
        : static_cast<DWORD>(std::max<long long>(1, remaining_ms));
    MsgWaitForMultipleObjectsEx(0, nullptr, timeout_ms, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    (void)host.consumeWakeFlag();
    return {};
}

void wake(PlatformDisplayStorage & storage) noexcept
{
    auto & disp = display_of(storage);
    if (HWND wake_hwnd = disp.m_wake_hwnd.load(std::memory_order_acquire)) {
        PostMessageW(wake_hwnd, k_wm_app_wake, 0, 0);
    }
}

std::error_code window_create(
    PlatformDisplayStorage & display_storage,
    PlatformWindowStorage & win_storage,
    PlatformHost & host,
    std::uint32_t slot_index,
    WindowId id,
    const WindowCreateInfo & info,
    WindowHandle & out_handle,
    WindowStateSnapshot & out_initial_state) noexcept
{
    auto & disp = display_of(display_storage);
    auto * win = std::construct_at(reinterpret_cast<Win32WindowData *>(win_storage.m_bytes));
    win->m_display_p = &disp;
    win->m_host_p = &host;
    win->m_id = id;
    win->m_slot_index = slot_index;
    win->m_resizable = has_flags(info.getFlags(), WindowFlags::eResizable);
    win->m_borderless = has_flags(info.getFlags(), WindowFlags::eBorderless);
    win->m_high_dpi = has_flags(info.getFlags(), WindowFlags::eHighDpi);
    win->m_suppress_events = true;

    if (const auto min_sz = info.getMinSize()) {
        win->m_min_size = *min_sz;
        win->m_has_min_size = true;
    }
    if (const auto max_sz = info.getMaxSize()) {
        win->m_max_size = *max_sz;
        win->m_has_max_size = true;
    }

    const auto primary_exp = get_primary_display(display_storage);
    const DisplayInfo primary = primary_exp.value_or(DisplayInfo {
        .m_pixel_size = {1920u, 1080u},
        .m_work_size = {1920u, 1080u},
        .m_scale = {1.0f, 1.0f},
        .m_is_primary = true,
    });
    const float initial_scale = primary.m_scale.m_x > 0.0f ? primary.m_scale.m_x : 1.0f;
    const UINT initial_dpi = static_cast<UINT>(std::round(initial_scale * 96.0f));
    win->m_state.m_scale = {initial_scale, initial_scale};
    win->m_state.m_cursor_mode = info.getCursorMode();

    std::uint32_t client_px_w = 0;
    std::uint32_t client_px_h = 0;
    if (const auto ratio = info.getSizeRatio()) {
        const std::uint32_t base_w = primary.m_work_size.m_width > 0 ? primary.m_work_size.m_width : primary.m_pixel_size.m_width;
        const std::uint32_t base_h = primary.m_work_size.m_height > 0 ? primary.m_work_size.m_height : primary.m_pixel_size.m_height;
        client_px_w = std::max<std::uint32_t>(1u, static_cast<std::uint32_t>(std::round(static_cast<float>(base_w) * ratio->first)));
        client_px_h = std::max<std::uint32_t>(1u, static_cast<std::uint32_t>(std::round(static_cast<float>(base_h) * ratio->second)));
    } else {
        const LogicalSize logical = info.getLogicalSize();
        client_px_w = scale_logical_to_pixel(logical.m_width, initial_scale);
        client_px_h = scale_logical_to_pixel(logical.m_height, initial_scale);
    }

    const bool want_fullscreen = has_flags(info.getFlags(), WindowFlags::eFullscreen);
    const bool want_hidden = has_flags(info.getFlags(), WindowFlags::eHidden);
    const bool want_maximized = has_flags(info.getFlags(), WindowFlags::eMaximized);
    const bool want_minimized = has_flags(info.getFlags(), WindowFlags::eMinimized);

    const DWORD style = compute_windowed_style(win->m_resizable, win->m_borderless);
    const DWORD ex_style = WS_EX_APPWINDOW;

    RECT rect {0, 0, static_cast<LONG>(client_px_w), static_cast<LONG>(client_px_h)};
    adjust_rect_for_dpi(disp, rect, style, ex_style, initial_dpi);
    const int outer_w = static_cast<int>(rect.right - rect.left);
    const int outer_h = static_cast<int>(rect.bottom - rect.top);

    int pos_x = CW_USEDEFAULT;
    int pos_y = CW_USEDEFAULT;
    if (const auto pos = info.getPosition()) {
        pos_x = static_cast<int>(pos->m_x) + static_cast<int>(rect.left);
        pos_y = static_cast<int>(pos->m_y) + static_cast<int>(rect.top);
    } else if (primary.m_work_size.m_width > 0 and primary.m_work_size.m_height > 0) {
        // Center neatly on primary monitor work area.
        pos_x = primary.m_work_origin.m_x + (static_cast<int>(primary.m_work_size.m_width) - outer_w) / 2;
        pos_y = primary.m_work_origin.m_y + (static_cast<int>(primary.m_work_size.m_height) - outer_h) / 2;
    }

    std::array<wchar_t, 512> title_buf {};
    utf8_to_utf16(info.getTitle(), title_buf.data(), title_buf.size());

    HWND hwnd = CreateWindowExW(
        ex_style,
        disp.m_class_name,
        title_buf.data(),
        style,
        pos_x,
        pos_y,
        outer_w,
        outer_h,
        nullptr,
        nullptr,
        disp.m_hinstance,
        win);
    if (not hwnd) {
        std::destroy_at(win);
        return make_error_code(errc::window_creation_failed);
    }
    win->m_hwnd = hwnd;

    // Query actual DPI of the monitor where Windows placed the window.
    const float actual_scale = static_cast<float>(query_window_dpi(disp, hwnd)) / 96.0f;
    win->m_state.m_scale = {actual_scale, actual_scale};
    refresh_client_geometry(*win);

    if (want_fullscreen) {
        (void)window_set_mode(display_storage, win_storage, WindowMode::eBorderlessFullscreen);
    }

    if (not want_hidden) {
        int show_cmd = SW_SHOWNORMAL;
        if (want_minimized)      { show_cmd = SW_SHOWMINIMIZED; }
        else if (want_maximized) { show_cmd = SW_SHOWMAXIMIZED; }
        ShowWindow(hwnd, show_cmd);
        win->m_state.m_visible = true;
        win->m_state.m_focused = (GetForegroundWindow() == hwnd);
    } else {
        win->m_state.m_visible = false;
        win->m_state.m_focused = false;
    }

    refresh_client_geometry(*win);
    win->m_state.m_resize_epoch = 1u;
    win->m_suppress_events = false;
    publish_state(*win);
    sync_cursor_capture(*win);

    out_handle = win32::WindowHandle {
        .m_hinstance = static_cast<void *>(disp.m_hinstance),
        .m_hwnd = static_cast<void *>(hwnd),
    };
    out_initial_state = win->m_state;
    return {};
}

void window_destroy(PlatformDisplayStorage &, PlatformWindowStorage & win_storage, PlatformHost &) noexcept
{
    auto & win = window_of(win_storage);
    win.m_suppress_events = true;
    if (win.m_clip_active) {
        ClipCursor(nullptr);
        win.m_clip_active = false;
    }
    if (win.m_raw_input_active) {
        set_raw_mouse_enabled(win, false);
    }
    if (win.m_hwnd) {
        HWND hwnd = win.m_hwnd;
        win.m_hwnd = nullptr;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        DestroyWindow(hwnd);
    }
    std::destroy_at(&win);
}

std::error_code window_show(PlatformDisplayStorage &, PlatformWindowStorage & win_storage) noexcept
{
    auto & win = window_of(win_storage);
    if (not win.m_hwnd) { return make_error_code(errc::window_not_created); }
    ShowWindow(win.m_hwnd, SW_SHOW);
    win.m_state.m_visible = true;
    publish_state(win);
    sync_cursor_capture(win);
    return {};
}

std::error_code window_hide(PlatformDisplayStorage &, PlatformWindowStorage & win_storage) noexcept
{
    auto & win = window_of(win_storage);
    if (not win.m_hwnd) { return make_error_code(errc::window_not_created); }
    ShowWindow(win.m_hwnd, SW_HIDE);
    win.m_state.m_visible = false;
    win.m_state.m_focused = false;
    publish_state(win);
    sync_cursor_capture(win);
    return {};
}

std::error_code window_focus(PlatformDisplayStorage &, PlatformWindowStorage & win_storage) noexcept
{
    auto & win = window_of(win_storage);
    if (not win.m_hwnd) { return make_error_code(errc::window_not_created); }
    BringWindowToTop(win.m_hwnd);
    SetForegroundWindow(win.m_hwnd);
    SetFocus(win.m_hwnd);
    return {};
}

std::error_code window_set_title(PlatformDisplayStorage &, PlatformWindowStorage & win_storage, std::string_view utf8_title) noexcept
{
    auto & win = window_of(win_storage);
    if (not win.m_hwnd) { return make_error_code(errc::window_not_created); }
    std::array<wchar_t, 512> title_buf {};
    utf8_to_utf16(utf8_title, title_buf.data(), title_buf.size());
    SetWindowTextW(win.m_hwnd, title_buf.data());
    return {};
}

std::error_code window_set_logical_size(PlatformDisplayStorage & display_storage, PlatformWindowStorage & win_storage, LogicalSize size) noexcept
{
    auto & disp = display_of(display_storage);
    auto & win = window_of(win_storage);
    if (not win.m_hwnd) { return make_error_code(errc::window_not_created); }

    const UINT dpi = query_window_dpi(disp, win.m_hwnd);
    const float scale = static_cast<float>(dpi) / 96.0f;
    const std::uint32_t px_w = scale_logical_to_pixel(size.m_width, scale);
    const std::uint32_t px_h = scale_logical_to_pixel(size.m_height, scale);

    const DWORD style = static_cast<DWORD>(GetWindowLongPtrW(win.m_hwnd, GWL_STYLE));
    const DWORD ex_style = static_cast<DWORD>(GetWindowLongPtrW(win.m_hwnd, GWL_EXSTYLE));
    RECT rect {0, 0, static_cast<LONG>(px_w), static_cast<LONG>(px_h)};
    adjust_rect_for_dpi(disp, rect, style, ex_style, dpi);

    SetWindowPos(
        win.m_hwnd,
        nullptr,
        0, 0,
        static_cast<int>(rect.right - rect.left),
        static_cast<int>(rect.bottom - rect.top),
        SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    return {};
}

std::error_code window_set_position(PlatformDisplayStorage & display_storage, PlatformWindowStorage & win_storage, Position position) noexcept
{
    auto & disp = display_of(display_storage);
    auto & win = window_of(win_storage);
    if (not win.m_hwnd) { return make_error_code(errc::window_not_created); }

    const UINT dpi = query_window_dpi(disp, win.m_hwnd);
    const DWORD style = static_cast<DWORD>(GetWindowLongPtrW(win.m_hwnd, GWL_STYLE));
    const DWORD ex_style = static_cast<DWORD>(GetWindowLongPtrW(win.m_hwnd, GWL_EXSTYLE));
    RECT rect {0, 0, 0, 0};
    adjust_rect_for_dpi(disp, rect, style, ex_style, dpi);

    SetWindowPos(
        win.m_hwnd,
        nullptr,
        static_cast<int>(position.m_x) + static_cast<int>(rect.left),
        static_cast<int>(position.m_y) + static_cast<int>(rect.top),
        0, 0,
        SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    return {};
}

std::error_code window_set_mode(PlatformDisplayStorage &, PlatformWindowStorage & win_storage, WindowMode mode) noexcept
{
    auto & win = window_of(win_storage);
    if (not win.m_hwnd) { return make_error_code(errc::window_not_created); }

    const bool want_fullscreen = (mode == WindowMode::eBorderlessFullscreen);
    if (want_fullscreen == win.m_state.m_fullscreen) { return {}; }

    if (want_fullscreen) {
        win.m_saved_style = static_cast<DWORD>(GetWindowLongPtrW(win.m_hwnd, GWL_STYLE));
        win.m_saved_ex_style = static_cast<DWORD>(GetWindowLongPtrW(win.m_hwnd, GWL_EXSTYLE));
        win.m_saved_placement.length = sizeof(WINDOWPLACEMENT);
        win.m_has_saved_placement = GetWindowPlacement(win.m_hwnd, &win.m_saved_placement) != FALSE;

        MONITORINFO mi {};
        mi.cbSize = sizeof(mi);
        HMONITOR monitor = MonitorFromWindow(win.m_hwnd, MONITOR_DEFAULTTONEAREST);
        if (not monitor or not GetMonitorInfoW(monitor, &mi)) {
            return make_error_code(errc::display_query_failed);
        }

        const DWORD fs_style = (win.m_saved_style & ~static_cast<DWORD>(WS_OVERLAPPEDWINDOW)) | WS_POPUP;
        SetWindowLongPtrW(win.m_hwnd, GWL_STYLE, static_cast<LONG_PTR>(fs_style));
        SetWindowPos(
            win.m_hwnd,
            HWND_TOP,
            mi.rcMonitor.left,
            mi.rcMonitor.top,
            mi.rcMonitor.right - mi.rcMonitor.left,
            mi.rcMonitor.bottom - mi.rcMonitor.top,
            SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        win.m_state.m_fullscreen = true;
    } else {
        const DWORD restored_style = compute_windowed_style(win.m_resizable, win.m_borderless)
            | (win.m_state.m_visible ? WS_VISIBLE : 0u);
        SetWindowLongPtrW(win.m_hwnd, GWL_STYLE, static_cast<LONG_PTR>(restored_style));
        SetWindowLongPtrW(win.m_hwnd, GWL_EXSTYLE, static_cast<LONG_PTR>(win.m_saved_ex_style));
        if (win.m_has_saved_placement) {
            SetWindowPlacement(win.m_hwnd, &win.m_saved_placement);
        }
        SetWindowPos(
            win.m_hwnd,
            nullptr,
            0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        win.m_state.m_fullscreen = false;
    }

    refresh_client_geometry(win);
    publish_state(win);
    sync_cursor_capture(win);
    return {};
}

std::error_code window_set_resizable(PlatformDisplayStorage &, PlatformWindowStorage & win_storage, bool resizable) noexcept
{
    auto & win = window_of(win_storage);
    if (not win.m_hwnd) { return make_error_code(errc::window_not_created); }
    win.m_resizable = resizable;
    if (not win.m_state.m_fullscreen) {
        const DWORD style = compute_windowed_style(win.m_resizable, win.m_borderless)
            | (win.m_state.m_visible ? WS_VISIBLE : 0u);
        SetWindowLongPtrW(win.m_hwnd, GWL_STYLE, static_cast<LONG_PTR>(style));
        SetWindowPos(win.m_hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
    return {};
}

std::error_code window_set_borderless(PlatformDisplayStorage &, PlatformWindowStorage & win_storage, bool borderless) noexcept
{
    auto & win = window_of(win_storage);
    if (not win.m_hwnd) { return make_error_code(errc::window_not_created); }
    win.m_borderless = borderless;
    if (not win.m_state.m_fullscreen) {
        const DWORD style = compute_windowed_style(win.m_resizable, win.m_borderless)
            | (win.m_state.m_visible ? WS_VISIBLE : 0u);
        SetWindowLongPtrW(win.m_hwnd, GWL_STYLE, static_cast<LONG_PTR>(style));
        SetWindowPos(win.m_hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
    return {};
}

std::error_code window_set_cursor_mode(PlatformDisplayStorage &, PlatformWindowStorage & win_storage, CursorMode mode) noexcept
{
    auto & win = window_of(win_storage);
    if (not win.m_hwnd) { return make_error_code(errc::window_not_created); }
    if (win.m_state.m_cursor_mode == mode) { return {}; }

    win.m_state.m_cursor_mode = mode;
    publish_state(win);
    sync_cursor_capture(win);
    emit_event(win, CursorModeChangedEvent {.m_mode = mode});
    return {};
}

} // namespace lcf::win::platform

#pragma once

#include "platform/platform.h"

#include <window/utils/UniqueHandle.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <new>
#include <ranges>
#include <string_view>

namespace lcf::win::details::platform::win32_detail {

namespace stdr = std::ranges;
using clock_t = std::chrono::steady_clock;

inline constexpr UINT k_wm_app_wake = WM_APP + 0x0401u;
inline constexpr UINT k_wm_dpi_changed = 0x02E0u;
inline constexpr UINT k_wm_mouse_hwheel = 0x020Eu;
inline constexpr DWORD k_create_waitable_timer_high_resolution = 0x00000002u;
inline constexpr USHORT k_hid_usage_page_generic = 0x01u;
inline constexpr USHORT k_hid_usage_generic_mouse = 0x02u;

using SetProcessDpiAwarenessContextFn = BOOL(WINAPI *)(HANDLE);
using SetProcessDpiAwarenessFn = HRESULT(WINAPI *)(int);
using GetDpiForWindowFn = UINT(WINAPI *)(HWND);
using GetDpiForMonitorFn = HRESULT(WINAPI *)(HMONITOR, int, UINT *, UINT *);
using AdjustWindowRectExForDpiFn = BOOL(WINAPI *)(LPRECT, DWORD, BOOL, DWORD, UINT);
using CreateWaitableTimerExWFn = HANDLE(WINAPI *)(LPSECURITY_ATTRIBUTES, LPCWSTR, DWORD, DWORD);

struct Win32DisplayData;

struct WindowHandleTraits
{
    static constexpr HWND invalid() noexcept { return nullptr; }
    static void close(HWND hwnd) noexcept
    {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        DestroyWindow(hwnd);
    }
};

struct KernelHandleTraits
{
    static constexpr HANDLE invalid() noexcept { return nullptr; }
    static void close(HANDLE handle) noexcept { CloseHandle(handle); }
};

struct ModuleHandleTraits
{
    static constexpr HMODULE invalid() noexcept { return nullptr; }
    static void close(HMODULE module) noexcept { FreeLibrary(module); }
};

struct ScreenDcTraits
{
    static constexpr HDC invalid() noexcept { return nullptr; }
    static void close(HDC hdc) noexcept { ReleaseDC(nullptr, hdc); }
};

using UniqueHwnd = UniqueHandle<HWND, WindowHandleTraits>;
using UniqueKernelHandle = UniqueHandle<HANDLE, KernelHandleTraits>;
using UniqueHmodule = UniqueHandle<HMODULE, ModuleHandleTraits>;
using UniqueScreenDc = UniqueHandle<HDC, ScreenDcTraits>;

struct Win32WindowData
{
    Win32DisplayData * m_display_p = nullptr;
    DisplayHost m_host {};
    UniqueHwnd m_hwnd {};
    WindowId m_id = WindowId::eInvalid;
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
    wchar_t m_high_surrogate = 0;
    bool m_suppress_events = false;
};

struct Win32DisplayData
{
    DisplayHost m_host {};
    HINSTANCE m_hinstance = nullptr;
    UniqueHmodule m_shcore_dll {};
    ATOM m_class_atom = 0;
    std::atomic<HWND> m_wake_hwnd {nullptr};
    UniqueKernelHandle m_waitable_timer {};
    DWORD m_owner_tid = 0;
    std::array<wchar_t, 48> m_class_name {};
    GetDpiForWindowFn m_get_dpi_for_window = nullptr;
    GetDpiForMonitorFn m_get_dpi_for_monitor = nullptr;
    AdjustWindowRectExForDpiFn m_adjust_window_rect_for_dpi = nullptr;
    bool m_initialized = false;
};

static_assert(sizeof(Win32DisplayData) <= sizeof(PlatformDisplayStorage));
static_assert(alignof(Win32DisplayData) <= alignof(PlatformDisplayStorage));
static_assert(sizeof(Win32WindowData) <= sizeof(PlatformWindowStorage));
static_assert(alignof(Win32WindowData) <= alignof(PlatformWindowStorage));

inline Win32DisplayData & display_of(PlatformDisplayStorage & storage) noexcept
{ return *std::launder(reinterpret_cast<Win32DisplayData *>(storage.m_bytes)); }

inline const Win32DisplayData & display_of(const PlatformDisplayStorage & storage) noexcept
{ return *std::launder(reinterpret_cast<const Win32DisplayData *>(storage.m_bytes)); }

inline Win32WindowData & window_of(PlatformWindowStorage & storage) noexcept
{ return *std::launder(reinterpret_cast<Win32WindowData *>(storage.m_bytes)); }

constexpr DWORD compute_windowed_style(bool resizable, bool borderless) noexcept
{
    if (borderless) {
        return WS_POPUP | WS_CLIPCHILDREN | WS_CLIPSIBLINGS
            | (resizable ? (WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX) : 0u);
    }
    return WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN | WS_CLIPSIBLINGS
        | (resizable ? (WS_THICKFRAME | WS_MAXIMIZEBOX) : 0u);
}

inline UINT query_monitor_dpi(const Win32DisplayData & display, HMONITOR monitor) noexcept
{
    if (display.m_get_dpi_for_monitor and monitor) {
        UINT dpi_x = 96, dpi_y = 96;
        if (SUCCEEDED(display.m_get_dpi_for_monitor(monitor, 0, &dpi_x, &dpi_y)) and dpi_x > 0) { return dpi_x; }
    }
    if (UniqueScreenDc hdc {GetDC(nullptr)}; hdc) {
        if (const int dpi = GetDeviceCaps(hdc.get(), LOGPIXELSX); dpi > 0) { return static_cast<UINT>(dpi); }
    }
    return 96u;
}

inline UINT query_window_dpi(const Win32DisplayData & display, HWND hwnd) noexcept
{
    if (display.m_get_dpi_for_window and hwnd) {
        if (const UINT dpi = display.m_get_dpi_for_window(hwnd); dpi > 0) { return dpi; }
    }
    return query_monitor_dpi(display, MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST));
}

inline bool adjust_rect_for_dpi(const Win32DisplayData & display, RECT & rect, DWORD style, DWORD ex_style, UINT dpi) noexcept
{
    return display.m_adjust_window_rect_for_dpi
        ? display.m_adjust_window_rect_for_dpi(&rect, style, FALSE, ex_style, dpi) != FALSE
        : AdjustWindowRectEx(&rect, style, FALSE, ex_style) != FALSE;
}

inline std::uint32_t scale_logical_to_pixel(std::uint32_t logical, float scale) noexcept
{
    const float scaled = std::round(static_cast<float>(logical) * scale);
    return scaled < 1.0f ? 1u : static_cast<std::uint32_t>(scaled);
}

inline std::uint32_t scale_pixel_to_logical(std::uint32_t pixel, float scale) noexcept
{
    if (pixel == 0u) { return 0u; }
    const float rounded = std::round(scale > 0.0f ? (static_cast<float>(pixel) / scale) : static_cast<float>(pixel));
    return rounded < 1.0f ? 1u : static_cast<std::uint32_t>(rounded);
}

inline std::size_t utf8_to_utf16(std::string_view utf8, wchar_t * dst, std::size_t dst_cap) noexcept
{
    if (dst_cap == 0u) { return 0u; }
    if (utf8.empty()) { dst[0] = L'\0'; return 0u; }
    const int max_dst = static_cast<int>(std::min<std::size_t>(dst_cap - 1u, static_cast<std::size_t>(std::numeric_limits<int>::max())));
    const std::size_t initial_len = std::min<std::size_t>(utf8.size(), static_cast<std::size_t>(std::numeric_limits<int>::max()));
    const auto try_convert = [&](std::size_t byte_len) noexcept -> int {
        if (byte_len == 0u) { return 0; }
        return MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(byte_len), dst, max_dst);
    };
    int written = try_convert(initial_len);
    if (written <= 0 and GetLastError() == ERROR_INSUFFICIENT_BUFFER) {
        const auto clamp_boundary = [&](std::size_t pos) noexcept {
            while (pos > 0u and pos < initial_len and (static_cast<unsigned char>(utf8[pos]) & 0xC0u) == 0x80u) { --pos; }
            return pos;
        };
        std::size_t lo = 0u;
        std::size_t hi = clamp_boundary(std::min<std::size_t>(initial_len, static_cast<std::size_t>(max_dst) * 4u));
        while (lo < hi) {
            std::size_t mid = clamp_boundary(lo + (hi - lo + 1u) / 2u);
            if (mid == lo) {
                mid = lo + 1u;
                while (mid < hi and (static_cast<unsigned char>(utf8[mid]) & 0xC0u) == 0x80u) { ++mid; }
            }
            if (try_convert(mid) > 0) { lo = mid; }
            else { hi = clamp_boundary(mid - 1u); }
        }
        written = try_convert(lo);
        dst[written > 0 ? written : 0] = L'\0';
        return written > 0 ? static_cast<std::size_t>(written) : 0u;
    }
    if (written <= 0) {
        const auto prefix = utf8.substr(0u, static_cast<std::size_t>(max_dst));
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

inline DisplayInfo build_display_info(const Win32DisplayData & display, HMONITOR monitor, std::uint32_t id) noexcept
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

inline void publish_state(Win32WindowData & win) noexcept
{
    if (win.m_host) { win.m_host.storeWindowState(win.m_slot_index, win.m_state); }
}

inline void emit_event(Win32WindowData & win, EventPayload payload) noexcept
{
    if (win.m_suppress_events or not win.m_host) { return; }
    win.m_host.pushEvent(Event {.m_window_id = win.m_id, .m_payload = payload});
}

inline void refresh_client_geometry(Win32WindowData & win) noexcept
{
    const HWND hwnd = win.m_hwnd.get();
    if (not hwnd) { return; }
    RECT client {};
    if (GetClientRect(hwnd, &client)) {
        const auto pw = static_cast<std::uint32_t>(std::max<LONG>(0, client.right - client.left));
        const auto ph = static_cast<std::uint32_t>(std::max<LONG>(0, client.bottom - client.top));
        const float scale = win.m_state.m_scale.m_x > 0.0f ? win.m_state.m_scale.m_x : 1.0f;
        win.m_state.m_pixel_size = {pw, ph};
        win.m_state.m_logical_size = {scale_pixel_to_logical(pw, scale), scale_pixel_to_logical(ph, scale)};
    }
    POINT origin {0, 0};
    if (ClientToScreen(hwnd, &origin)) {
        win.m_state.m_position = {static_cast<std::int32_t>(origin.x), static_cast<std::int32_t>(origin.y)};
    }
}

LRESULT CALLBACK win32_wnd_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) noexcept;

} // namespace lcf::win::details::platform::win32_detail

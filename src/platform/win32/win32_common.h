#pragma once

#include "platform/platform.h"

#include <window/utils/handle/BorrowedHandle.h>
#include <window/utils/handle/UniqueHandle.h>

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
#include <optional>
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

struct window_handle_traits
{
    static constexpr bool is_dereferenceable = false;
    static void destroy(HWND hwnd) noexcept
    {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        DestroyWindow(hwnd);
    }
};

struct kernel_handle_traits
{
    static constexpr bool is_dereferenceable = false;
    static void destroy(HANDLE handle) noexcept { CloseHandle(handle); }
};

struct module_handle_traits
{
    static constexpr bool is_dereferenceable = false;
    static void destroy(HMODULE module) noexcept { FreeLibrary(module); }
};

struct screen_dc_traits
{
    static constexpr bool is_dereferenceable = false;
    static void destroy(HDC hdc) noexcept { ReleaseDC(nullptr, hdc); }
};

using UniqueHwnd = utils::UniqueHandle<HWND, window_handle_traits>;
using UniqueKernelHandle = utils::UniqueHandle<HANDLE, kernel_handle_traits>;
using UniqueHmodule = utils::UniqueHandle<HMODULE, module_handle_traits>;
using UniqueScreenDc = utils::UniqueHandle<HDC, screen_dc_traits>;

struct Win32WindowData
{
    Win32WindowData(Win32DisplayData & display, DisplayHost host, WindowSlotIndex slot_index, WindowId id) noexcept :
        m_display(display), m_host(host), m_id(id), m_slot_index(slot_index) {}

    Win32DisplayData & m_display;
    DisplayHost m_host;
    UniqueHwnd m_hwnd_uh {};
    WindowId m_id = WindowId::eInvalid;
    WindowSlotIndex m_slot_index {};
    WindowStateSnapshot m_state {};
    WINDOWPLACEMENT m_saved_placement {};
    DWORD m_saved_style = WS_OVERLAPPEDWINDOW;
    DWORD m_saved_ex_style = WS_EX_APPWINDOW;
    bool m_has_saved_placement = false;
    bool m_fullscreen_style_active = false;
    std::optional<LogicalSize> m_min_size {};
    std::optional<LogicalSize> m_max_size {};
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
    explicit Win32DisplayData(DisplayHost host) noexcept : m_host(host) {}

    DisplayHost m_host;
    HINSTANCE m_hinstance = nullptr;
    UniqueHmodule m_shcore_dll_uh {};
    ATOM m_class_atom = 0;
    std::atomic<HWND> m_wake_hwnd {nullptr};
    UniqueKernelHandle m_waitable_timer_uh {};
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

constexpr float sanitize_scale(float scale) noexcept
{
    if (scale > 0.0f) { return scale; }
    return 1.0f;
}

constexpr float dpi_to_scale(UINT dpi) noexcept
{
    if (dpi > 0u) { return static_cast<float>(dpi) / 96.0f; }
    return 1.0f;
}

constexpr PixelSize rect_pixel_size(const RECT & rect) noexcept
{
    return {
        static_cast<std::uint32_t>(std::max<LONG>(0, rect.right - rect.left)),
        static_cast<std::uint32_t>(std::max<LONG>(0, rect.bottom - rect.top)),
    };
}

constexpr DWORD compute_windowed_style(bool resizable, bool borderless) noexcept
{
    if (borderless) {
        DWORD style = WS_POPUP | WS_CLIPCHILDREN | WS_CLIPSIBLINGS;
        if (resizable) { style |= WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX; }
        return style;
    }
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN | WS_CLIPSIBLINGS;
    if (resizable) { style |= WS_THICKFRAME | WS_MAXIMIZEBOX; }
    return style;
}

inline UINT query_monitor_dpi(const Win32DisplayData & display, HMONITOR monitor) noexcept
{
    if (display.m_get_dpi_for_monitor and monitor) {
        UINT dpi_x = 96, dpi_y = 96;
        if (SUCCEEDED(display.m_get_dpi_for_monitor(monitor, 0, &dpi_x, &dpi_y)) and dpi_x > 0) { return dpi_x; }
    }
    if (UniqueScreenDc hdc_uh {GetDC(nullptr)}; hdc_uh) {
        if (const int dpi = GetDeviceCaps(hdc_uh.get(), LOGPIXELSX); dpi > 0) { return static_cast<UINT>(dpi); }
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
    if (display.m_adjust_window_rect_for_dpi) {
        return display.m_adjust_window_rect_for_dpi(&rect, style, FALSE, ex_style, dpi) != FALSE;
    }
    return AdjustWindowRectEx(&rect, style, FALSE, ex_style) != FALSE;
}

inline std::uint32_t scale_logical_to_pixel(std::uint32_t logical, float scale) noexcept
{
    return static_cast<std::uint32_t>(std::max(1.0f, std::round(static_cast<float>(logical) * scale)));
}

inline std::uint32_t scale_pixel_to_logical(std::uint32_t pixel, float scale) noexcept
{
    if (pixel == 0u) { return 0u; }
    return static_cast<std::uint32_t>(std::max(1.0f, std::round(static_cast<float>(pixel) / sanitize_scale(scale))));
}

inline std::size_t utf8_to_utf16(std::string_view utf8, wchar_t * dst, std::size_t dst_cap) noexcept
{
    if (dst_cap == 0u) { return 0u; }
    if (dst_cap == 1u or utf8.empty()) { dst[0] = L'\0'; return 0u; }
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
        written = std::max(0, try_convert(lo));
        dst[written] = L'\0';
        return static_cast<std::size_t>(written);
    }
    if (written <= 0) {
        const auto prefix = utf8.substr(0u, static_cast<std::size_t>(max_dst));
        stdr::transform(prefix, dst, [](char ch) noexcept {
            const auto byte = static_cast<unsigned char>(ch);
            if (byte < 0x80u) { return static_cast<wchar_t>(byte); }
            return L'?';
        });
        dst[prefix.size()] = L'\0';
        return prefix.size();
    }
    dst[written] = L'\0';
    return static_cast<std::size_t>(written);
}

inline MonitorInfo build_monitor_info(const Win32DisplayData & display, HMONITOR monitor, std::uint32_t id) noexcept
{
    MonitorInfo info {};
    info.m_id = id;
    MONITORINFOEXW monitor_info {};
    monitor_info.cbSize = sizeof(monitor_info);
    if (GetMonitorInfoW(monitor, &monitor_info)) {
        info.m_origin = {static_cast<std::int32_t>(monitor_info.rcMonitor.left), static_cast<std::int32_t>(monitor_info.rcMonitor.top)};
        info.m_pixel_size = rect_pixel_size(monitor_info.rcMonitor);
        info.m_work_origin = {static_cast<std::int32_t>(monitor_info.rcWork.left), static_cast<std::int32_t>(monitor_info.rcWork.top)};
        info.m_work_size = rect_pixel_size(monitor_info.rcWork);
        info.m_is_primary = (monitor_info.dwFlags & MONITORINFOF_PRIMARY) != 0u;
        DEVMODEW dev_mode {};
        dev_mode.dmSize = sizeof(dev_mode);
        if (EnumDisplaySettingsW(monitor_info.szDevice, ENUM_CURRENT_SETTINGS, &dev_mode) and dev_mode.dmDisplayFrequency > 1u) {
            info.m_refresh_rate_hz = static_cast<float>(dev_mode.dmDisplayFrequency);
        }
    }
    const float scale = dpi_to_scale(query_monitor_dpi(display, monitor));
    info.m_scale = {scale, scale};
    return info;
}

inline void publish_state(Win32WindowData & window_data) noexcept
{
    window_data.m_host.storeWindowState(window_data.m_slot_index, window_data.m_state);
}

inline void emit_event(Win32WindowData & window_data, EventPayload payload) noexcept
{
    if (window_data.m_suppress_events) { return; }
    window_data.m_host.pushEvent(Event {.m_window_id = window_data.m_id, .m_payload = payload});
}

inline void refresh_client_geometry(Win32WindowData & window_data) noexcept
{
    const HWND hwnd = window_data.m_hwnd_uh.get();
    if (not hwnd) { return; }
    RECT client {};
    if (GetClientRect(hwnd, &client)) {
        const PixelSize pixel_size = rect_pixel_size(client);
        const float scale = sanitize_scale(window_data.m_state.m_scale.m_x);
        window_data.m_state.m_pixel_size = pixel_size;
        window_data.m_state.m_logical_size = {scale_pixel_to_logical(pixel_size.m_width, scale), scale_pixel_to_logical(pixel_size.m_height, scale)};
    }
    POINT origin {0, 0};
    if (ClientToScreen(hwnd, &origin)) {
        window_data.m_state.m_position = {static_cast<std::int32_t>(origin.x), static_cast<std::int32_t>(origin.y)};
    }
}

LRESULT CALLBACK win32_wnd_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) noexcept;

} // namespace lcf::win::details::platform::win32_detail

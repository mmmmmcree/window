#include "platform/win32/win32_common.h"
#include "platform/win32/win32_keycodes.h"

#include <window/config/defaults.h>
#include <window/error.h>
#include <window/utils/handle/BorrowedHandle.h>

#include <windowsx.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

namespace lcf::win::details::platform::win32_detail {

namespace {

bool get_client_screen_rect(UniqueHwnd::borrowed_t hwnd_bh, RECT & out_rect) noexcept
{
    if (not hwnd_bh or not GetClientRect(hwnd_bh.get(), &out_rect)) { return false; }
    POINT top_left {out_rect.left, out_rect.top};
    POINT bottom_right {out_rect.right, out_rect.bottom};
    if (not ClientToScreen(hwnd_bh.get(), &top_left) or not ClientToScreen(hwnd_bh.get(), &bottom_right)) { return false; }
    out_rect = {top_left.x, top_left.y, bottom_right.x, bottom_right.y};
    return out_rect.right > out_rect.left and out_rect.bottom > out_rect.top;
}

void recenter_cursor_in_client(Win32WindowData & window_data) noexcept
{
    RECT screen_rect {};
    if (not get_client_screen_rect(window_data.m_hwnd_uh.borrow(), screen_rect)) { return; }
    SetCursorPos((screen_rect.left + screen_rect.right) / 2, (screen_rect.top + screen_rect.bottom) / 2);
}

void set_raw_mouse_enabled(Win32WindowData & window_data, bool enable) noexcept
{
    if (enable == window_data.m_raw_input_active) { return; }
    RAWINPUTDEVICE device {
        .usUsagePage = k_hid_usage_page_generic,
        .usUsage = k_hid_usage_generic_mouse,
        .dwFlags = static_cast<DWORD>(RIDEV_REMOVE),
        .hwndTarget = nullptr,
    };
    if (enable) {
        device.dwFlags = 0u;
        device.hwndTarget = window_data.m_hwnd_uh.get();
    }
    if (RegisterRawInputDevices(&device, 1u, sizeof(device)) != FALSE) {
        window_data.m_raw_input_active = enable;
        window_data.m_has_last_raw_abs = false;
    }
}

void sync_cursor_capture(Win32WindowData & window_data) noexcept
{
    const auto hwnd_bh = window_data.m_hwnd_uh.borrow();
    if (not hwnd_bh) { return; }
    const bool allow_lock = window_data.m_state.m_focused and window_data.m_state.m_visible
        and not window_data.m_state.isMinimized() and not window_data.m_in_size_move and not window_data.m_in_menu_loop;
    const bool want_clip = allow_lock
        and (window_data.m_state.m_cursor_mode == CursorMode::eConfined or window_data.m_state.m_cursor_mode == CursorMode::eLocked);
    const bool want_raw = allow_lock and (window_data.m_state.m_cursor_mode == CursorMode::eLocked);

    if (want_clip) {
        RECT screen_rect {};
        if (get_client_screen_rect(hwnd_bh, screen_rect) and ClipCursor(&screen_rect) != FALSE) { window_data.m_clip_active = true; }
    } else if (window_data.m_clip_active) {
        ClipCursor(nullptr);
        window_data.m_clip_active = false;
    }

    if (want_raw) {
        const bool newly_locked = not window_data.m_raw_input_active;
        set_raw_mouse_enabled(window_data, true);
        if (newly_locked) { recenter_cursor_in_client(window_data); }
    } else if (window_data.m_raw_input_active) {
        set_raw_mouse_enabled(window_data, false);
    }

    POINT cursor_pos {};
    RECT screen_rect {};
    if (GetCursorPos(&cursor_pos) and get_client_screen_rect(hwnd_bh, screen_rect) and PtInRect(&screen_rect, cursor_pos)) {
        const bool hide = allow_lock and (window_data.m_state.m_cursor_mode == CursorMode::eHidden or window_data.m_state.m_cursor_mode == CursorMode::eLocked);
        if (hide) { SetCursor(nullptr); }
        else { SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(32512))); }
    }
}

constexpr MouseButton mouse_xbutton_of(WPARAM wparam) noexcept
{
    if (GET_XBUTTON_WPARAM(wparam) == XBUTTON1) { return MouseButton::eX1; }
    return MouseButton::eX2;
}

DWORD compute_live_windowed_style(const Win32WindowData & window_data) noexcept
{
    DWORD style = compute_windowed_style(window_data.m_resizable, window_data.m_borderless);
    if (window_data.m_state.m_visible) { style |= WS_VISIBLE; }
    return style;
}

void handle_mouse_button(Win32WindowData & window_data, MouseButton button, bool pressed, LPARAM lparam) noexcept
{
    const HWND hwnd = window_data.m_hwnd_uh.get();
    const float pos_x = static_cast<float>(GET_X_LPARAM(lparam));
    const float pos_y = static_cast<float>(GET_Y_LPARAM(lparam));
    window_data.m_last_mouse_x = pos_x;
    window_data.m_last_mouse_y = pos_y;
    window_data.m_has_last_mouse = true;

    const MouseButtonFlags bit = to_mouse_button_flag(button);
    const MouseButtonFlags previous_buttons = window_data.m_mouse_buttons;
    if (pressed) {
        window_data.m_mouse_buttons |= bit;
        if (previous_buttons == MouseButtonFlags::eNone and window_data.m_state.m_cursor_mode != CursorMode::eLocked) { SetCapture(hwnd); }
    } else {
        window_data.m_mouse_buttons &= ~bit;
        if (window_data.m_mouse_buttons == MouseButtonFlags::eNone and GetCapture() == hwnd) { ReleaseCapture(); }
    }
    const KeyModifierFlags modifiers = query_key_modifiers();
    if (pressed) {
        emit_event(window_data, MouseButtonPressedEvent {.m_x = pos_x, .m_y = pos_y, .m_modifiers = modifiers, .m_button = button, .m_buttons = window_data.m_mouse_buttons});
    } else {
        emit_event(window_data, MouseButtonReleasedEvent {.m_x = pos_x, .m_y = pos_y, .m_modifiers = modifiers, .m_button = button, .m_buttons = window_data.m_mouse_buttons});
    }
}

void release_cursor_capture(Win32WindowData & window_data) noexcept
{
    if (window_data.m_clip_active) { ClipCursor(nullptr); window_data.m_clip_active = false; }
    if (window_data.m_raw_input_active) { set_raw_mouse_enabled(window_data, false); }
}

bool adjust_window_rect(const Win32DisplayData & display, HWND hwnd, RECT & rect, UINT dpi) noexcept
{
    return adjust_rect_for_dpi(display, rect, static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_STYLE)), static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_EXSTYLE)), dpi);
}

void handle_raw_input(Win32WindowData & window_data, LPARAM lparam) noexcept
{
    if (window_data.m_state.m_cursor_mode != CursorMode::eLocked or not window_data.m_state.m_focused or window_data.m_in_size_move) { return; }
    alignas(RAWINPUT) std::array<std::byte, sizeof(RAWINPUT) + 64u> stack_buffer {};
    UINT size = static_cast<UINT>(stack_buffer.size());
    if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lparam), RID_INPUT, stack_buffer.data(), &size, sizeof(RAWINPUTHEADER)) == static_cast<UINT>(-1)) { return; }
    const auto * raw_input_p = reinterpret_cast<const RAWINPUT *>(stack_buffer.data());
    if (raw_input_p->header.dwType != RIM_TYPEMOUSE) { return; }

    float delta_x = 0.0f;
    float delta_y = 0.0f;
    if ((raw_input_p->data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE) != 0u) {
        // RDP / VM absolute raw mouse fallback.
        const bool virtual_desktop = (raw_input_p->data.mouse.usFlags & MOUSE_VIRTUAL_DESKTOP) != 0u;
        int metric_x = SM_CXSCREEN;
        int metric_y = SM_CYSCREEN;
        if (virtual_desktop) {
            metric_x = SM_CXVIRTUALSCREEN;
            metric_y = SM_CYVIRTUALSCREEN;
        }
        const LONG abs_x = static_cast<LONG>((static_cast<double>(raw_input_p->data.mouse.lLastX) / 65535.0) * GetSystemMetrics(metric_x));
        const LONG abs_y = static_cast<LONG>((static_cast<double>(raw_input_p->data.mouse.lLastY) / 65535.0) * GetSystemMetrics(metric_y));
        if (window_data.m_has_last_raw_abs) {
            delta_x = static_cast<float>(abs_x - window_data.m_last_raw_abs_x);
            delta_y = static_cast<float>(abs_y - window_data.m_last_raw_abs_y);
        }
        window_data.m_last_raw_abs_x = abs_x;
        window_data.m_last_raw_abs_y = abs_y;
        window_data.m_has_last_raw_abs = true;
    } else {
        delta_x = static_cast<float>(raw_input_p->data.mouse.lLastX);
        delta_y = static_cast<float>(raw_input_p->data.mouse.lLastY);
    }
    if (delta_x != 0.0f or delta_y != 0.0f) {
        emit_event(window_data, RawMouseDeltaEvent {.m_delta_x = delta_x, .m_delta_y = delta_y, .m_buttons = window_data.m_mouse_buttons});
        recenter_cursor_in_client(window_data);
    }
}

// Filter synthetic Left-Control injected by Windows right before AltGr (Right-Alt).
bool is_altgr_synthetic_ctrl(HWND hwnd, WPARAM wparam, bool extended) noexcept
{
    if (wparam != VK_CONTROL or extended) { return false; }
    MSG next {};
    const auto current_time = static_cast<DWORD>(GetMessageTime());
    if (not PeekMessageW(&next, hwnd, 0, 0, PM_NOREMOVE)) { return false; }
    const bool is_key_msg = next.message == WM_KEYDOWN or next.message == WM_SYSKEYDOWN
        or next.message == WM_KEYUP or next.message == WM_SYSKEYUP;
    return is_key_msg and next.wParam == VK_MENU
        and ((static_cast<std::uint64_t>(next.lParam) & (1ull << 24u)) != 0u)
        and next.time == current_time;
}

TextInputEvent encode_utf8_codepoint(char32_t codepoint) noexcept
{
    TextInputEvent event {};
    if (codepoint < 0x80u) {
        event.m_utf8[0] = static_cast<char>(codepoint);
        event.m_length = 1u;
    } else if (codepoint < 0x800u) {
        event.m_utf8[0] = static_cast<char>(0xC0u | (codepoint >> 6u));
        event.m_utf8[1] = static_cast<char>(0x80u | (codepoint & 0x3Fu));
        event.m_length = 2u;
    } else if (codepoint < 0x10000u) {
        event.m_utf8[0] = static_cast<char>(0xE0u | (codepoint >> 12u));
        event.m_utf8[1] = static_cast<char>(0x80u | ((codepoint >> 6u) & 0x3Fu));
        event.m_utf8[2] = static_cast<char>(0x80u | (codepoint & 0x3Fu));
        event.m_length = 3u;
    } else if (codepoint <= 0x10FFFFu) {
        event.m_utf8[0] = static_cast<char>(0xF0u | (codepoint >> 18u));
        event.m_utf8[1] = static_cast<char>(0x80u | ((codepoint >> 12u) & 0x3Fu));
        event.m_utf8[2] = static_cast<char>(0x80u | ((codepoint >> 6u) & 0x3Fu));
        event.m_utf8[3] = static_cast<char>(0x80u | (codepoint & 0x3Fu));
        event.m_length = 4u;
    }
    return event;
}

constexpr int show_cmd_for_mode(WindowMode mode) noexcept
{
    switch (mode) {
        case WindowMode::eWindowed: return SW_SHOWNORMAL;
        case WindowMode::eMinimized: return SW_SHOWMINIMIZED;
        case WindowMode::eMaximized: return SW_SHOWMAXIMIZED;
        case WindowMode::eFullscreen: return SW_SHOW;
    }
    return SW_SHOWNORMAL;
}

void apply_windowed_style(Win32WindowData & window_data) noexcept
{
    if (window_data.m_fullscreen_style_active) { return; }
    const HWND hwnd = window_data.m_hwnd_uh.get();
    DWORD style = compute_live_windowed_style(window_data);
    if (window_data.m_state.m_window_mode == WindowMode::eMaximized) { style |= WS_MAXIMIZE; }
    else if (window_data.m_state.m_window_mode == WindowMode::eMinimized) { style |= WS_MINIMIZE; }
    SetWindowLongPtrW(hwnd, GWL_STYLE, static_cast<LONG_PTR>(style));
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
}

std::error_code enter_fullscreen_style(Win32WindowData & window_data) noexcept
{
    const HWND hwnd = window_data.m_hwnd_uh.get();
    MONITORINFO monitor_info {};
    monitor_info.cbSize = sizeof(monitor_info);
    HMONITOR monitor = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    if (not monitor or not GetMonitorInfoW(monitor, &monitor_info)) { return make_error_code(errc::monitor_query_failed); }
    if (not window_data.m_fullscreen_style_active) {
        window_data.m_saved_style = static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_STYLE));
        window_data.m_saved_ex_style = static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_EXSTYLE));
        window_data.m_saved_placement.length = sizeof(WINDOWPLACEMENT);
        window_data.m_has_saved_placement = GetWindowPlacement(hwnd, &window_data.m_saved_placement) != FALSE;
        window_data.m_fullscreen_style_active = true;
        if (window_data.m_state.m_visible and IsIconic(hwnd)) { ShowWindow(hwnd, SW_RESTORE); }
        DWORD fs_style = (window_data.m_saved_style & ~static_cast<DWORD>(WS_OVERLAPPEDWINDOW | WS_MAXIMIZE | WS_MINIMIZE)) | WS_POPUP;
        if (window_data.m_state.m_visible) { fs_style |= WS_VISIBLE; }
        SetWindowLongPtrW(hwnd, GWL_STYLE, static_cast<LONG_PTR>(fs_style));
    } else if (window_data.m_state.m_visible and IsIconic(hwnd)) {
        ShowWindow(hwnd, SW_RESTORE);
    }
    SetWindowPos(hwnd, HWND_TOP, monitor_info.rcMonitor.left, monitor_info.rcMonitor.top,
        monitor_info.rcMonitor.right - monitor_info.rcMonitor.left,
        monitor_info.rcMonitor.bottom - monitor_info.rcMonitor.top,
        SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    return {};
}

void exit_fullscreen_style(Win32WindowData & window_data, int target_show_cmd) noexcept
{
    if (not window_data.m_fullscreen_style_active) { return; }
    const HWND hwnd = window_data.m_hwnd_uh.get();
    window_data.m_fullscreen_style_active = false;
    SetWindowLongPtrW(hwnd, GWL_STYLE, static_cast<LONG_PTR>(compute_live_windowed_style(window_data)));
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, static_cast<LONG_PTR>(window_data.m_saved_ex_style));
    if (window_data.m_has_saved_placement) {
        WINDOWPLACEMENT restored = window_data.m_saved_placement;
        restored.showCmd = static_cast<UINT>(target_show_cmd);
        SetWindowPlacement(hwnd, &restored);
    }
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
}

} // namespace

LRESULT CALLBACK win32_wnd_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) noexcept
{
    if (msg == WM_NCCREATE) {
        if (const auto * create_struct = reinterpret_cast<const CREATESTRUCTW *>(lparam); create_struct and create_struct->lpCreateParams) {
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create_struct->lpCreateParams));
        }
        return DefWindowProcW(hwnd, msg, wparam, lparam);
    }
    if (msg == k_wm_app_wake) { return 0; }
    auto * window_data_p = reinterpret_cast<Win32WindowData *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (not window_data_p) { return DefWindowProcW(hwnd, msg, wparam, lparam); }
    auto & window_data = *window_data_p;

    switch (msg) {
        case WM_ERASEBKGND: { return 1; } // Prevent GDI background flash during live resize.
        case WM_CLOSE: {
            window_data.m_state.m_close_requested = true;
            publish_state(window_data);
            emit_event(window_data, CloseRequestedEvent {});
        } return 0;
        case WM_SIZE: {
            const auto pixel_width = static_cast<std::uint32_t>(LOWORD(lparam));
            const auto pixel_height = static_cast<std::uint32_t>(HIWORD(lparam));
            const WindowMode prev_mode = window_data.m_state.m_window_mode;
            WindowMode next_mode = WindowMode::eWindowed;
            if (wparam == SIZE_MINIMIZED) { next_mode = WindowMode::eMinimized; }
            else if (window_data.m_fullscreen_style_active) { next_mode = WindowMode::eFullscreen; }
            else if (wparam == SIZE_MAXIMIZED) { next_mode = WindowMode::eMaximized; }
            const PixelSize prev_pixel_size = window_data.m_state.m_pixel_size;
            const float scale = sanitize_scale(window_data.m_state.m_scale.m_x);
            window_data.m_state.m_pixel_size = {pixel_width, pixel_height};
            window_data.m_state.m_logical_size = {scale_pixel_to_logical(pixel_width, scale), scale_pixel_to_logical(pixel_height, scale)};
            window_data.m_state.m_window_mode = next_mode;
            const bool size_changed = (window_data.m_state.m_pixel_size != prev_pixel_size);
            if (size_changed) { ++window_data.m_state.m_resize_epoch; }
            publish_state(window_data);
            if (next_mode != prev_mode) {
                emit_event(window_data, WindowModeChangedEvent {.m_mode = next_mode});
                if (next_mode == WindowMode::eMinimized or prev_mode == WindowMode::eMinimized) { sync_cursor_capture(window_data); }
            }
            if (size_changed) {
                const ResizeEvent resize_event {
                    .m_pixel_size = window_data.m_state.m_pixel_size,
                    .m_logical_size = window_data.m_state.m_logical_size,
                    .m_resize_epoch = window_data.m_state.m_resize_epoch,
                };
                emit_event(window_data, resize_event);
                if (not window_data.m_suppress_events and window_data.m_in_size_move) {
                    window_data.m_host.notifyLiveResize(window_data.m_id, resize_event);
                }
                if (window_data.m_clip_active) { sync_cursor_capture(window_data); }
            }
        } return 0;
        case WM_MOVE: {
            const Position position {static_cast<std::int32_t>(GET_X_LPARAM(lparam)), static_cast<std::int32_t>(GET_Y_LPARAM(lparam))};
            if (position != window_data.m_state.m_position) {
                window_data.m_state.m_position = position;
                publish_state(window_data);
                emit_event(window_data, MoveEvent {.m_position = position});
                if (window_data.m_clip_active) { sync_cursor_capture(window_data); }
            }
        } return 0;
        case k_wm_dpi_changed: {
            const float scale = dpi_to_scale(HIWORD(wparam));
            window_data.m_state.m_scale = {scale, scale};
            // Apply Windows' suggested rect verbatim to avoid cross-monitor resize feedback loops.
            if (const auto * rect = reinterpret_cast<const RECT *>(lparam)) {
                SetWindowPos(hwnd, nullptr, rect->left, rect->top, rect->right - rect->left, rect->bottom - rect->top, SWP_NOZORDER | SWP_NOACTIVATE);
            }
            refresh_client_geometry(window_data);
            publish_state(window_data);
            emit_event(window_data, DpiChangedEvent {.m_scale = window_data.m_state.m_scale, .m_pixel_size = window_data.m_state.m_pixel_size, .m_logical_size = window_data.m_state.m_logical_size});
        } return 0;
        case WM_GETMINMAXINFO: {
            if (not window_data.m_min_size and not window_data.m_max_size) { break; }
            auto * min_max_info = reinterpret_cast<MINMAXINFO *>(lparam);
            const UINT dpi = query_window_dpi(window_data.m_display, hwnd);
            const float scale = dpi_to_scale(dpi);
            RECT frame {0, 0, 0, 0};
            adjust_window_rect(window_data.m_display, hwnd, frame, dpi);
            const LONG extra_width = frame.right - frame.left;
            const LONG extra_height = frame.bottom - frame.top;
            if (window_data.m_min_size) {
                min_max_info->ptMinTrackSize.x = static_cast<LONG>(scale_logical_to_pixel(window_data.m_min_size->m_width, scale)) + extra_width;
                min_max_info->ptMinTrackSize.y = static_cast<LONG>(scale_logical_to_pixel(window_data.m_min_size->m_height, scale)) + extra_height;
            }
            if (window_data.m_max_size) {
                min_max_info->ptMaxTrackSize.x = static_cast<LONG>(scale_logical_to_pixel(window_data.m_max_size->m_width, scale)) + extra_width;
                min_max_info->ptMaxTrackSize.y = static_cast<LONG>(scale_logical_to_pixel(window_data.m_max_size->m_height, scale)) + extra_height;
            }
        } return 0;
        case WM_SETFOCUS: {
            window_data.m_state.m_focused = true;
            publish_state(window_data);
            emit_event(window_data, FocusGainedEvent {});
            sync_cursor_capture(window_data);
        } return 0;
        case WM_KILLFOCUS: {
            window_data.m_state.m_focused = false;
            window_data.m_mouse_buttons = MouseButtonFlags::eNone;
            window_data.m_high_surrogate = 0;
            if (GetCapture() == hwnd) { ReleaseCapture(); }
            publish_state(window_data);
            sync_cursor_capture(window_data);
            emit_event(window_data, FocusLostEvent {});
        } return 0;
        case WM_ENTERSIZEMOVE: { window_data.m_in_size_move = true; sync_cursor_capture(window_data); } return 0;
        case WM_EXITSIZEMOVE: { window_data.m_in_size_move = false; sync_cursor_capture(window_data); } return 0;
        case WM_ENTERMENULOOP: { window_data.m_in_menu_loop = true; sync_cursor_capture(window_data); } return 0;
        case WM_EXITMENULOOP: { window_data.m_in_menu_loop = false; sync_cursor_capture(window_data); } return 0;
        case WM_CAPTURECHANGED: { window_data.m_mouse_buttons = MouseButtonFlags::eNone; } return 0;
        case WM_SETCURSOR: {
            if (LOWORD(lparam) == HTCLIENT and window_data.m_state.m_focused and not window_data.m_in_size_move and not window_data.m_in_menu_loop
                and (window_data.m_state.m_cursor_mode == CursorMode::eHidden or window_data.m_state.m_cursor_mode == CursorMode::eLocked)) {
                SetCursor(nullptr);
                return TRUE;
            }
        } break;
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
        case WM_KEYUP:
        case WM_SYSKEYUP: {
            const bool pressed = (msg == WM_KEYDOWN or msg == WM_SYSKEYDOWN);
            const bool repeat = pressed and ((static_cast<std::uint64_t>(lparam) & (1ull << 30u)) != 0u);
            const bool extended = (static_cast<std::uint64_t>(lparam) & (1ull << 24u)) != 0u;
            if (is_altgr_synthetic_ctrl(hwnd, wparam, extended)) { return 0; }
            std::uint32_t native_scancode = 0;
            KeyCode key = translate_scancode(wparam, lparam, native_scancode);
            if (key == KeyCode::eUnknown and wparam == VK_SHIFT) {
                const UINT mapped = MapVirtualKeyW(static_cast<UINT>(native_scancode & 0xFFu), MAPVK_VSC_TO_VK_EX);
                if (mapped == VK_RSHIFT) { key = KeyCode::eRightShift; }
                else { key = KeyCode::eLeftShift; }
            }
            const KeyModifierFlags modifiers = query_key_modifiers();
            if (not pressed) {
                emit_event(window_data, KeyReleasedEvent {.m_native_scancode = native_scancode, .m_key = key, .m_modifiers = modifiers});
            } else if (repeat) {
                emit_event(window_data, KeyRepeatEvent {.m_native_scancode = native_scancode, .m_key = key, .m_modifiers = modifiers});
            } else {
                emit_event(window_data, KeyPressedEvent {.m_native_scancode = native_scancode, .m_key = key, .m_modifiers = modifiers});
            }
            // Keep Alt+F4 working while preventing F10 / bare Alt from stalling inside system menu.
            if (msg == WM_SYSKEYDOWN and wparam == VK_F4) { return DefWindowProcW(hwnd, msg, wparam, lparam); }
        } return 0;
        case WM_CHAR: {
            const auto unit = static_cast<std::uint16_t>(wparam);
            if (unit >= 0xD800u and unit <= 0xDBFFu) {
                window_data.m_high_surrogate = static_cast<wchar_t>(unit);
                return 0;
            }
            char32_t codepoint = 0;
            if (unit >= 0xDC00u and unit <= 0xDFFFu) {
                if (window_data.m_high_surrogate == 0) { return 0; }
                const auto high = static_cast<char32_t>(window_data.m_high_surrogate);
                window_data.m_high_surrogate = 0;
                codepoint = 0x10000u + (((high - 0xD800u) << 10u) | (static_cast<char32_t>(unit) - 0xDC00u));
            } else {
                window_data.m_high_surrogate = 0;
                if (unit < 0x20u or unit == 0x7Fu) { return 0; }
                codepoint = static_cast<char32_t>(unit);
            }
            if (const auto event = encode_utf8_codepoint(codepoint); event.m_length > 0u) { emit_event(window_data, event); }
        } return 0;
        case WM_INPUT: { handle_raw_input(window_data, lparam); } return DefWindowProcW(hwnd, msg, wparam, lparam);
        case WM_MOUSEMOVE: {
            if (not window_data.m_mouse_inside) {
                window_data.m_mouse_inside = true;
                TRACKMOUSEEVENT track {.cbSize = sizeof(track), .dwFlags = TME_LEAVE, .hwndTrack = hwnd, .dwHoverTime = 0};
                TrackMouseEvent(&track);
                emit_event(window_data, CursorEnterEvent {});
            }
            if (window_data.m_state.m_cursor_mode == CursorMode::eLocked and window_data.m_state.m_focused and not window_data.m_in_size_move) { return 0; }
            const float pos_x = static_cast<float>(GET_X_LPARAM(lparam));
            const float pos_y = static_cast<float>(GET_Y_LPARAM(lparam));
            float delta_x = 0.0f;
            float delta_y = 0.0f;
            if (window_data.m_has_last_mouse) {
                delta_x = pos_x - window_data.m_last_mouse_x;
                delta_y = pos_y - window_data.m_last_mouse_y;
            }
            window_data.m_last_mouse_x = pos_x;
            window_data.m_last_mouse_y = pos_y;
            window_data.m_has_last_mouse = true;
            emit_event(window_data, CursorMoveEvent {.m_x = pos_x, .m_y = pos_y, .m_delta_x = delta_x, .m_delta_y = delta_y, .m_buttons = window_data.m_mouse_buttons});
        } return 0;
        case WM_MOUSELEAVE: {
            window_data.m_mouse_inside = false;
            window_data.m_has_last_mouse = false;
            emit_event(window_data, CursorLeaveEvent {});
        } return 0;
        case WM_LBUTTONDOWN: { handle_mouse_button(window_data, MouseButton::eLeft, true, lparam); } return 0;
        case WM_LBUTTONUP: { handle_mouse_button(window_data, MouseButton::eLeft, false, lparam); } return 0;
        case WM_RBUTTONDOWN: { handle_mouse_button(window_data, MouseButton::eRight, true, lparam); } return 0;
        case WM_RBUTTONUP: { handle_mouse_button(window_data, MouseButton::eRight, false, lparam); } return 0;
        case WM_MBUTTONDOWN: { handle_mouse_button(window_data, MouseButton::eMiddle, true, lparam); } return 0;
        case WM_MBUTTONUP: { handle_mouse_button(window_data, MouseButton::eMiddle, false, lparam); } return 0;
        case WM_XBUTTONDOWN: { handle_mouse_button(window_data, mouse_xbutton_of(wparam), true, lparam); } return TRUE; // Win32 requires TRUE for XBUTTON.
        case WM_XBUTTONUP: { handle_mouse_button(window_data, mouse_xbutton_of(wparam), false, lparam); } return TRUE;
        case WM_MOUSEWHEEL: {
            const float delta = static_cast<float>(GET_WHEEL_DELTA_WPARAM(wparam)) / static_cast<float>(WHEEL_DELTA);
            emit_event(window_data, MouseScrollEvent {.m_delta_x = 0.0f, .m_delta_y = delta, .m_modifiers = query_key_modifiers(), .m_mode = ScrollMode::eLines});
        } return 0;
        case k_wm_mouse_hwheel: {
            const float delta = static_cast<float>(GET_WHEEL_DELTA_WPARAM(wparam)) / static_cast<float>(WHEEL_DELTA);
            emit_event(window_data, MouseScrollEvent {.m_delta_x = delta, .m_delta_y = 0.0f, .m_modifiers = query_key_modifiers(), .m_mode = ScrollMode::eLines});
        } return 0;
        case WM_SHOWWINDOW: {
            window_data.m_state.m_visible = (wparam != FALSE);
            publish_state(window_data);
            sync_cursor_capture(window_data);
        } break;
        case WM_DESTROY: {
            release_cursor_capture(window_data);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        } return 0;
        default: break;
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

} // namespace lcf::win::details::platform::win32_detail

namespace lcf::win::details::platform {

using namespace win32_detail;

std::error_code window_create(
    PlatformDisplayStorage & display_storage, PlatformWindowStorage & window_storage, DisplayHost host,
    WindowSlotIndex slot_index, WindowId id, const WindowOptions & options,
    win::platform::WindowHandle & out_handle, WindowStateSnapshot & out_initial_state) noexcept
{
    auto & display = display_of(display_storage);
    auto * window_data_p = std::construct_at(reinterpret_cast<Win32WindowData *>(window_storage.m_bytes), display, host, slot_index, id);
    window_data_p->m_resizable = utils::has_flags(options.getFlags(), WindowFlags::eResizable);
    window_data_p->m_borderless = utils::has_flags(options.getFlags(), WindowFlags::eBorderless);
    window_data_p->m_suppress_events = true;
    window_data_p->m_min_size = options.getMinSize();
    window_data_p->m_max_size = options.getMaxSize();

    const MonitorInfo primary = get_primary_monitor(display_storage).value_or(MonitorInfo {
        .m_pixel_size = config::k_fallback_monitor_pixel_size,
        .m_work_size = config::k_fallback_monitor_pixel_size,
        .m_scale = {1.0f, 1.0f},
        .m_is_primary = true,
    });
    const float initial_scale = sanitize_scale(primary.m_scale.m_x);
    const auto initial_dpi = static_cast<UINT>(std::round(initial_scale * 96.0f));
    window_data_p->m_state.m_scale = {initial_scale, initial_scale};
    window_data_p->m_state.m_cursor_mode = options.getCursorMode();

    std::uint32_t client_pixel_width = 0;
    std::uint32_t client_pixel_height = 0;
    if (const auto ratio = options.getSizeRatio()) {
        std::uint32_t base_width = primary.m_pixel_size.m_width;
        if (primary.m_work_size.m_width > 0u) { base_width = primary.m_work_size.m_width; }
        std::uint32_t base_height = primary.m_pixel_size.m_height;
        if (primary.m_work_size.m_height > 0u) { base_height = primary.m_work_size.m_height; }
        client_pixel_width = std::max<std::uint32_t>(1u, static_cast<std::uint32_t>(std::round(static_cast<float>(base_width) * ratio->first)));
        client_pixel_height = std::max<std::uint32_t>(1u, static_cast<std::uint32_t>(std::round(static_cast<float>(base_height) * ratio->second)));
    } else {
        client_pixel_width = scale_logical_to_pixel(options.getLogicalSize().m_width, initial_scale);
        client_pixel_height = scale_logical_to_pixel(options.getLogicalSize().m_height, initial_scale);
    }

    const DWORD style = compute_windowed_style(window_data_p->m_resizable, window_data_p->m_borderless);
    const DWORD ex_style = WS_EX_APPWINDOW;
    RECT rect {0, 0, static_cast<LONG>(client_pixel_width), static_cast<LONG>(client_pixel_height)};
    adjust_rect_for_dpi(display, rect, style, ex_style, initial_dpi);
    const int outer_width = static_cast<int>(rect.right - rect.left);
    const int outer_height = static_cast<int>(rect.bottom - rect.top);

    int pos_x = CW_USEDEFAULT;
    int pos_y = CW_USEDEFAULT;
    if (const auto position = options.getPosition()) {
        pos_x = static_cast<int>(position->m_x) + static_cast<int>(rect.left);
        pos_y = static_cast<int>(position->m_y) + static_cast<int>(rect.top);
    } else if (primary.m_work_size.m_width > 0 and primary.m_work_size.m_height > 0) {
        pos_x = primary.m_work_origin.m_x + (static_cast<int>(primary.m_work_size.m_width) - outer_width) / 2;
        pos_y = primary.m_work_origin.m_y + (static_cast<int>(primary.m_work_size.m_height) - outer_height) / 2;
    }

    std::array<wchar_t, 512> title_buffer {};
    utf8_to_utf16(options.getTitle(), title_buffer.data(), title_buffer.size());
    window_data_p->m_hwnd_uh.reset(CreateWindowExW(ex_style, display.m_class_name.data(), title_buffer.data(), style, pos_x, pos_y, outer_width, outer_height, nullptr, nullptr, display.m_hinstance, window_data_p));
    if (not window_data_p->m_hwnd_uh) { std::destroy_at(window_data_p); return make_error_code(errc::window_creation_failed); }
    const HWND hwnd = window_data_p->m_hwnd_uh.get();

    const float actual_scale = dpi_to_scale(query_window_dpi(display, hwnd));
    window_data_p->m_state.m_scale = {actual_scale, actual_scale};
    refresh_client_geometry(*window_data_p);
    const WindowMode initial_mode = options.getMode();
    if (initial_mode == WindowMode::eFullscreen) {
        if (const auto ec = enter_fullscreen_style(*window_data_p)) {
            std::destroy_at(window_data_p);
            return ec;
        }
    }
    window_data_p->m_state.m_window_mode = initial_mode;
    if (not utils::has_flags(options.getFlags(), WindowFlags::eHidden)) {
        ShowWindow(hwnd, show_cmd_for_mode(initial_mode));
        window_data_p->m_state.m_visible = true;
        window_data_p->m_state.m_focused = (GetForegroundWindow() == hwnd);
    }

    refresh_client_geometry(*window_data_p);
    window_data_p->m_state.m_resize_epoch = 1u;
    window_data_p->m_suppress_events = false;
    publish_state(*window_data_p);
    sync_cursor_capture(*window_data_p);
    out_handle = win::platform::WindowHandle {.m_hinstance = static_cast<void *>(display.m_hinstance), .m_hwnd = static_cast<void *>(hwnd)};
    out_initial_state = window_data_p->m_state;
    return {};
}

void window_destroy(PlatformDisplayStorage &, PlatformWindowStorage & window_storage, DisplayHost) noexcept
{
    auto & window_data = window_of(window_storage);
    window_data.m_suppress_events = true;
    release_cursor_capture(window_data);
    window_data.m_hwnd_uh.reset();
    std::destroy_at(&window_data);
}

std::error_code window_show(PlatformDisplayStorage &, PlatformWindowStorage & window_storage) noexcept
{
    auto & window_data = window_of(window_storage);
    ShowWindow(window_data.m_hwnd_uh.get(), show_cmd_for_mode(window_data.m_state.m_window_mode));
    window_data.m_state.m_visible = true;
    refresh_client_geometry(window_data);
    publish_state(window_data);
    sync_cursor_capture(window_data);
    return {};
}

std::error_code window_hide(PlatformDisplayStorage &, PlatformWindowStorage & window_storage) noexcept
{
    auto & window_data = window_of(window_storage);
    ShowWindow(window_data.m_hwnd_uh.get(), SW_HIDE);
    window_data.m_state.m_visible = false;
    window_data.m_state.m_focused = false;
    publish_state(window_data);
    sync_cursor_capture(window_data);
    return {};
}

std::error_code window_focus(PlatformDisplayStorage &, PlatformWindowStorage & window_storage) noexcept
{
    auto & window_data = window_of(window_storage);
    const HWND hwnd = window_data.m_hwnd_uh.get();
    BringWindowToTop(hwnd);
    SetForegroundWindow(hwnd);
    SetFocus(hwnd);
    return {};
}

std::error_code window_set_title(PlatformDisplayStorage &, PlatformWindowStorage & window_storage, std::string_view utf8_title) noexcept
{
    auto & window_data = window_of(window_storage);
    std::array<wchar_t, 512> title_buffer {};
    utf8_to_utf16(utf8_title, title_buffer.data(), title_buffer.size());
    SetWindowTextW(window_data.m_hwnd_uh.get(), title_buffer.data());
    return {};
}

std::error_code window_set_logical_size(PlatformDisplayStorage & display_storage, PlatformWindowStorage & window_storage, LogicalSize size) noexcept
{
    auto & display = display_of(display_storage);
    auto & window_data = window_of(window_storage);
    const HWND hwnd = window_data.m_hwnd_uh.get();
    const UINT dpi = query_window_dpi(display, hwnd);
    const float scale = dpi_to_scale(dpi);
    RECT rect {0, 0, static_cast<LONG>(scale_logical_to_pixel(size.m_width, scale)), static_cast<LONG>(scale_logical_to_pixel(size.m_height, scale))};
    adjust_window_rect(display, hwnd, rect, dpi);
    SetWindowPos(hwnd, nullptr, 0, 0, static_cast<int>(rect.right - rect.left), static_cast<int>(rect.bottom - rect.top), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    return {};
}

std::error_code window_set_position(PlatformDisplayStorage & display_storage, PlatformWindowStorage & window_storage, Position position) noexcept
{
    auto & display = display_of(display_storage);
    auto & window_data = window_of(window_storage);
    const HWND hwnd = window_data.m_hwnd_uh.get();
    const UINT dpi = query_window_dpi(display, hwnd);
    RECT rect {0, 0, 0, 0};
    adjust_window_rect(display, hwnd, rect, dpi);
    SetWindowPos(hwnd, nullptr, static_cast<int>(position.m_x) + static_cast<int>(rect.left), static_cast<int>(position.m_y) + static_cast<int>(rect.top), 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    return {};
}

std::error_code window_set_mode(PlatformDisplayStorage &, PlatformWindowStorage & window_storage, WindowMode mode) noexcept
{
    auto & window_data = window_of(window_storage);
    if (mode == window_data.m_state.m_window_mode) { return {}; }
    const HWND hwnd = window_data.m_hwnd_uh.get();
    const bool visible = window_data.m_state.m_visible;
    switch (mode) {
        case WindowMode::eFullscreen: {
            if (const auto ec = enter_fullscreen_style(window_data)) { return ec; }
        } break;
        case WindowMode::eWindowed: {
            if (window_data.m_fullscreen_style_active) {
                int target_show_cmd = SW_HIDE;
                if (visible) { target_show_cmd = SW_SHOWNORMAL; }
                exit_fullscreen_style(window_data, target_show_cmd);
            } else if (visible) {
                ShowWindow(hwnd, SW_SHOWNORMAL);
            }
        } break;
        case WindowMode::eMaximized: {
            if (window_data.m_fullscreen_style_active) {
                int target_show_cmd = SW_HIDE;
                if (visible) { target_show_cmd = SW_SHOWMAXIMIZED; }
                exit_fullscreen_style(window_data, target_show_cmd);
            } else if (visible) {
                ShowWindow(hwnd, SW_SHOWMAXIMIZED);
            }
        } break;
        case WindowMode::eMinimized: {
            if (visible) { ShowWindow(hwnd, SW_SHOWMINIMIZED); }
            else if (window_data.m_fullscreen_style_active) { exit_fullscreen_style(window_data, SW_HIDE); }
        } break;
        default: { return make_error_code(errc::invalid_argument); }
    }
    const bool needs_mode_event = (window_data.m_state.m_window_mode != mode);
    window_data.m_state.m_window_mode = mode;
    refresh_client_geometry(window_data);
    publish_state(window_data);
    sync_cursor_capture(window_data);
    if (needs_mode_event) { emit_event(window_data, WindowModeChangedEvent {.m_mode = mode}); }
    return {};
}

std::error_code window_set_resizable(PlatformDisplayStorage &, PlatformWindowStorage & window_storage, bool resizable) noexcept
{
    auto & window_data = window_of(window_storage);
    window_data.m_resizable = resizable;
    apply_windowed_style(window_data);
    return {};
}

std::error_code window_set_borderless(PlatformDisplayStorage &, PlatformWindowStorage & window_storage, bool borderless) noexcept
{
    auto & window_data = window_of(window_storage);
    window_data.m_borderless = borderless;
    apply_windowed_style(window_data);
    return {};
}

std::error_code window_set_cursor_mode(PlatformDisplayStorage &, PlatformWindowStorage & window_storage, CursorMode mode) noexcept
{
    auto & window_data = window_of(window_storage);
    if (window_data.m_state.m_cursor_mode == mode) { return {}; }
    window_data.m_state.m_cursor_mode = mode;
    publish_state(window_data);
    sync_cursor_capture(window_data);
    emit_event(window_data, CursorModeChangedEvent {.m_mode = mode});
    return {};
}

} // namespace lcf::win::details::platform

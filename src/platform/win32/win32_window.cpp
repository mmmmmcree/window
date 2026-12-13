#include "platform/win32/win32_common.h"
#include "platform/win32/win32_keycodes.h"

#include <window/config/defaults.h>
#include <window/error.h>

#include <windowsx.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

namespace lcf::win::details::platform::win32_detail {

namespace {

bool get_client_screen_rect(HWND hwnd, RECT & out_rect) noexcept
{
    if (not GetClientRect(hwnd, &out_rect)) { return false; }
    POINT tl {out_rect.left, out_rect.top};
    POINT br {out_rect.right, out_rect.bottom};
    if (not ClientToScreen(hwnd, &tl) or not ClientToScreen(hwnd, &br)) { return false; }
    out_rect = {tl.x, tl.y, br.x, br.y};
    return out_rect.right > out_rect.left and out_rect.bottom > out_rect.top;
}

void recenter_cursor_in_client(Win32WindowData & win) noexcept
{
    RECT screen_rc {};
    if (not get_client_screen_rect(win.m_hwnd.get(), screen_rc)) { return; }
    SetCursorPos((screen_rc.left + screen_rc.right) / 2, (screen_rc.top + screen_rc.bottom) / 2);
}

void set_raw_mouse_enabled(Win32WindowData & win, bool enable) noexcept
{
    if (enable == win.m_raw_input_active) { return; }
    RAWINPUTDEVICE rid {
        .usUsagePage = k_hid_usage_page_generic,
        .usUsage = k_hid_usage_generic_mouse,
        .dwFlags = enable ? 0u : static_cast<DWORD>(RIDEV_REMOVE),
        .hwndTarget = enable ? win.m_hwnd.get() : nullptr,
    };
    if (RegisterRawInputDevices(&rid, 1u, sizeof(rid)) != FALSE) {
        win.m_raw_input_active = enable;
        win.m_has_last_raw_abs = false;
    }
}

void sync_cursor_capture(Win32WindowData & win) noexcept
{
    const HWND hwnd = win.m_hwnd.get();
    if (not hwnd) { return; }
    const bool allow_lock = win.m_state.m_focused and win.m_state.m_visible
        and not win.m_state.m_minimized and not win.m_in_size_move and not win.m_in_menu_loop;
    const bool want_clip = allow_lock
        and (win.m_state.m_cursor_mode == CursorMode::eConfined or win.m_state.m_cursor_mode == CursorMode::eLocked);
    const bool want_raw = allow_lock and (win.m_state.m_cursor_mode == CursorMode::eLocked);

    if (want_clip) {
        RECT screen_rc {};
        if (get_client_screen_rect(hwnd, screen_rc) and ClipCursor(&screen_rc) != FALSE) { win.m_clip_active = true; }
    } else if (win.m_clip_active) {
        ClipCursor(nullptr);
        win.m_clip_active = false;
    }

    if (want_raw) {
        const bool newly_locked = not win.m_raw_input_active;
        set_raw_mouse_enabled(win, true);
        if (newly_locked) { recenter_cursor_in_client(win); }
    } else if (win.m_raw_input_active) {
        set_raw_mouse_enabled(win, false);
    }

    POINT cursor_pos {};
    RECT screen_rc {};
    if (GetCursorPos(&cursor_pos) and get_client_screen_rect(hwnd, screen_rc) and PtInRect(&screen_rc, cursor_pos)) {
        const bool hide = allow_lock and (win.m_state.m_cursor_mode == CursorMode::eHidden or win.m_state.m_cursor_mode == CursorMode::eLocked);
        SetCursor(hide ? nullptr : LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)));
    }
}

void handle_mouse_button(Win32WindowData & win, MouseButton button, bool pressed, LPARAM lparam) noexcept
{
    const HWND hwnd = win.m_hwnd.get();
    const float x = static_cast<float>(GET_X_LPARAM(lparam));
    const float y = static_cast<float>(GET_Y_LPARAM(lparam));
    win.m_last_mouse_x = x;
    win.m_last_mouse_y = y;
    win.m_has_last_mouse = true;

    const MouseButtonFlags bit = to_mouse_button_flag(button);
    const MouseButtonFlags prev = win.m_mouse_buttons;
    if (pressed) {
        win.m_mouse_buttons |= bit;
        if (prev == MouseButtonFlags::eNone and win.m_state.m_cursor_mode != CursorMode::eLocked) { SetCapture(hwnd); }
    } else {
        win.m_mouse_buttons &= ~bit;
        if (win.m_mouse_buttons == MouseButtonFlags::eNone and GetCapture() == hwnd) { ReleaseCapture(); }
    }
    const KeyModFlags mods = query_key_mods();
    if (pressed) {
        emit_event(win, MouseButtonPressedEvent {.m_x = x, .m_y = y, .m_mods = mods, .m_button = button, .m_buttons = win.m_mouse_buttons});
    } else {
        emit_event(win, MouseButtonReleasedEvent {.m_x = x, .m_y = y, .m_mods = mods, .m_button = button, .m_buttons = win.m_mouse_buttons});
    }
}

void handle_raw_input(Win32WindowData & win, LPARAM lparam) noexcept
{
    if (win.m_state.m_cursor_mode != CursorMode::eLocked or not win.m_state.m_focused or win.m_in_size_move) { return; }
    alignas(8) std::array<std::byte, sizeof(RAWINPUT) + 64u> stack_buf {};
    UINT size = static_cast<UINT>(stack_buf.size());
    if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lparam), RID_INPUT, stack_buf.data(), &size, sizeof(RAWINPUTHEADER)) == static_cast<UINT>(-1)) { return; }
    const auto * raw = reinterpret_cast<const RAWINPUT *>(stack_buf.data());
    if (raw->header.dwType != RIM_TYPEMOUSE) { return; }

    float dx = 0.0f, dy = 0.0f;
    if ((raw->data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE) != 0u) {
        // RDP / VM absolute raw mouse fallback.
        const bool vdesk = (raw->data.mouse.usFlags & MOUSE_VIRTUAL_DESKTOP) != 0u;
        const LONG abs_x = static_cast<LONG>((static_cast<double>(raw->data.mouse.lLastX) / 65535.0) * GetSystemMetrics(vdesk ? SM_CXVIRTUALSCREEN : SM_CXSCREEN));
        const LONG abs_y = static_cast<LONG>((static_cast<double>(raw->data.mouse.lLastY) / 65535.0) * GetSystemMetrics(vdesk ? SM_CYVIRTUALSCREEN : SM_CYSCREEN));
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
        emit_event(win, RawMouseDeltaEvent {.m_delta_x = dx, .m_delta_y = dy, .m_buttons = win.m_mouse_buttons});
        recenter_cursor_in_client(win);
    }
}

// Filter synthetic Left-Control injected by Windows right before AltGr (Right-Alt).
bool is_altgr_synthetic_ctrl(HWND hwnd, WPARAM wparam, bool extended) noexcept
{
    if (wparam != VK_CONTROL or extended) { return false; }
    MSG next {};
    const auto cur_time = static_cast<DWORD>(GetMessageTime());
    if (not PeekMessageW(&next, hwnd, 0, 0, PM_NOREMOVE)) { return false; }
    const bool is_key_msg = next.message == WM_KEYDOWN or next.message == WM_SYSKEYDOWN
        or next.message == WM_KEYUP or next.message == WM_SYSKEYUP;
    return is_key_msg and next.wParam == VK_MENU
        and ((static_cast<std::uint64_t>(next.lParam) & (1ull << 24u)) != 0u)
        and next.time == cur_time;
}

TextInputEvent encode_utf8_codepoint(char32_t cp) noexcept
{
    TextInputEvent ev {};
    if (cp < 0x80u) {
        ev.m_utf8[0] = static_cast<char>(cp);
        ev.m_length = 1u;
    } else if (cp < 0x800u) {
        ev.m_utf8[0] = static_cast<char>(0xC0u | (cp >> 6u));
        ev.m_utf8[1] = static_cast<char>(0x80u | (cp & 0x3Fu));
        ev.m_length = 2u;
    } else if (cp < 0x10000u) {
        ev.m_utf8[0] = static_cast<char>(0xE0u | (cp >> 12u));
        ev.m_utf8[1] = static_cast<char>(0x80u | ((cp >> 6u) & 0x3Fu));
        ev.m_utf8[2] = static_cast<char>(0x80u | (cp & 0x3Fu));
        ev.m_length = 3u;
    } else if (cp <= 0x10FFFFu) {
        ev.m_utf8[0] = static_cast<char>(0xF0u | (cp >> 18u));
        ev.m_utf8[1] = static_cast<char>(0x80u | ((cp >> 12u) & 0x3Fu));
        ev.m_utf8[2] = static_cast<char>(0x80u | ((cp >> 6u) & 0x3Fu));
        ev.m_utf8[3] = static_cast<char>(0x80u | (cp & 0x3Fu));
        ev.m_length = 4u;
    }
    return ev;
}

} // namespace

LRESULT CALLBACK win32_wnd_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) noexcept
{
    if (msg == WM_NCCREATE) {
        if (const auto * cs = reinterpret_cast<const CREATESTRUCTW *>(lparam); cs and cs->lpCreateParams) {
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        }
        return DefWindowProcW(hwnd, msg, wparam, lparam);
    }
    if (msg == k_wm_app_wake) { return 0; }
    auto * win_p = reinterpret_cast<Win32WindowData *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (not win_p) { return DefWindowProcW(hwnd, msg, wparam, lparam); }
    auto & win = *win_p;

    switch (msg) {
        case WM_ERASEBKGND: { return 1; } // Prevent GDI background flash during live resize.
        case WM_CLOSE: {
            win.m_state.m_close_requested = true;
            publish_state(win);
            emit_event(win, CloseRequestedEvent {});
        } return 0;
        case WM_SIZE: {
            const auto pw = static_cast<std::uint32_t>(LOWORD(lparam));
            const auto ph = static_cast<std::uint32_t>(HIWORD(lparam));
            const bool minimized = (wparam == SIZE_MINIMIZED);
            const bool maximized = (wparam == SIZE_MAXIMIZED);
            const bool prev_min = win.m_state.m_minimized;
            const bool prev_max = win.m_state.m_maximized;
            const PixelSize prev_px = win.m_state.m_pixel_size;
            const float scale = win.m_state.m_scale.m_x > 0.0f ? win.m_state.m_scale.m_x : 1.0f;
            win.m_state.m_pixel_size = {pw, ph};
            win.m_state.m_logical_size = {scale_pixel_to_logical(pw, scale), scale_pixel_to_logical(ph, scale)};
            win.m_state.m_minimized = minimized;
            win.m_state.m_maximized = maximized;
            const bool size_changed = (win.m_state.m_pixel_size != prev_px);
            if (size_changed) { ++win.m_state.m_resize_epoch; }
            publish_state(win);
            if (minimized and not prev_min) {
                emit_event(win, MinimizedEvent {});
                sync_cursor_capture(win);
            } else if (maximized and not prev_max) {
                emit_event(win, MaximizedEvent {});
                if (prev_min) { sync_cursor_capture(win); }
            } else if (not minimized and not maximized and (prev_min or prev_max)) {
                emit_event(win, RestoredEvent {});
                if (prev_min) { sync_cursor_capture(win); }
            }
            if (size_changed) {
                const ResizeEvent ev {.m_pixel_size = win.m_state.m_pixel_size, .m_logical_size = win.m_state.m_logical_size, .m_epoch = win.m_state.m_resize_epoch};
                emit_event(win, ev);
                if (not win.m_suppress_events and win.m_host) { win.m_host.notifyLiveResize(win.m_id, ev); }
                if (win.m_clip_active) { sync_cursor_capture(win); }
            }
        } return 0;
        case WM_MOVE: {
            const Position pos {static_cast<std::int32_t>(GET_X_LPARAM(lparam)), static_cast<std::int32_t>(GET_Y_LPARAM(lparam))};
            if (pos != win.m_state.m_position) {
                win.m_state.m_position = pos;
                publish_state(win);
                emit_event(win, MoveEvent {.m_position = pos});
                if (win.m_clip_active) { sync_cursor_capture(win); }
            }
        } return 0;
        case k_wm_dpi_changed: {
            const UINT dpi = HIWORD(wparam);
            const float scale = dpi > 0 ? static_cast<float>(dpi) / 96.0f : 1.0f;
            win.m_state.m_scale = {scale, scale};
            // Apply Windows' suggested rect verbatim to avoid cross-monitor resize feedback loops.
            if (const auto * rc = reinterpret_cast<const RECT *>(lparam)) {
                SetWindowPos(hwnd, nullptr, rc->left, rc->top, rc->right - rc->left, rc->bottom - rc->top, SWP_NOZORDER | SWP_NOACTIVATE);
            }
            refresh_client_geometry(win);
            publish_state(win);
            emit_event(win, DpiChangedEvent {.m_scale = win.m_state.m_scale, .m_pixel_size = win.m_state.m_pixel_size, .m_logical_size = win.m_state.m_logical_size});
        } return 0;
        case WM_GETMINMAXINFO: {
            if (not win.m_has_min_size and not win.m_has_max_size) { break; }
            auto * mmi = reinterpret_cast<MINMAXINFO *>(lparam);
            const UINT dpi = win.m_display_p ? query_window_dpi(*win.m_display_p, hwnd) : 96u;
            const float scale = static_cast<float>(dpi) / 96.0f;
            RECT frame {0, 0, 0, 0};
            if (win.m_display_p) {
                adjust_rect_for_dpi(*win.m_display_p, frame, static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_STYLE)), static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_EXSTYLE)), dpi);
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
        } return 0;
        case WM_SETFOCUS: {
            win.m_state.m_focused = true;
            publish_state(win);
            emit_event(win, FocusGainedEvent {});
            sync_cursor_capture(win);
        } return 0;
        case WM_KILLFOCUS: {
            win.m_state.m_focused = false;
            win.m_mouse_buttons = MouseButtonFlags::eNone;
            win.m_high_surrogate = 0;
            if (GetCapture() == hwnd) { ReleaseCapture(); }
            publish_state(win);
            sync_cursor_capture(win);
            emit_event(win, FocusLostEvent {});
        } return 0;
        case WM_ENTERSIZEMOVE: { win.m_in_size_move = true; sync_cursor_capture(win); } return 0;
        case WM_EXITSIZEMOVE: { win.m_in_size_move = false; sync_cursor_capture(win); } return 0;
        case WM_ENTERMENULOOP: { win.m_in_menu_loop = true; sync_cursor_capture(win); } return 0;
        case WM_EXITMENULOOP: { win.m_in_menu_loop = false; sync_cursor_capture(win); } return 0;
        case WM_CAPTURECHANGED: { win.m_mouse_buttons = MouseButtonFlags::eNone; } return 0;
        case WM_SETCURSOR: {
            if (LOWORD(lparam) == HTCLIENT and win.m_state.m_focused and not win.m_in_size_move and not win.m_in_menu_loop
                and (win.m_state.m_cursor_mode == CursorMode::eHidden or win.m_state.m_cursor_mode == CursorMode::eLocked)) {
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
                const UINT mapped = MapVirtualKeyW(static_cast<UINT>((lparam >> 16) & 0xFF), MAPVK_VSC_TO_VK_EX);
                key = (mapped == VK_RSHIFT) ? KeyCode::eRightShift : KeyCode::eLeftShift;
            }
            const KeyModFlags mods = query_key_mods();
            if (not pressed) {
                emit_event(win, KeyReleasedEvent {.m_native_scancode = native_scancode, .m_key = key, .m_mods = mods});
            } else if (repeat) {
                emit_event(win, KeyRepeatEvent {.m_native_scancode = native_scancode, .m_key = key, .m_mods = mods});
            } else {
                emit_event(win, KeyPressedEvent {.m_native_scancode = native_scancode, .m_key = key, .m_mods = mods});
            }
            // Keep Alt+F4 working while preventing F10 / bare Alt from stalling inside system menu.
            if (msg == WM_SYSKEYDOWN and wparam == VK_F4) { return DefWindowProcW(hwnd, msg, wparam, lparam); }
        } return 0;
        case WM_CHAR: {
            const auto unit = static_cast<std::uint16_t>(wparam);
            if (unit >= 0xD800u and unit <= 0xDBFFu) {
                win.m_high_surrogate = static_cast<wchar_t>(unit);
                return 0;
            }
            char32_t cp = 0;
            if (unit >= 0xDC00u and unit <= 0xDFFFu) {
                if (win.m_high_surrogate == 0) { return 0; }
                const auto hi = static_cast<char32_t>(win.m_high_surrogate);
                win.m_high_surrogate = 0;
                cp = 0x10000u + (((hi - 0xD800u) << 10u) | (static_cast<char32_t>(unit) - 0xDC00u));
            } else {
                win.m_high_surrogate = 0;
                if (unit < 0x20u or unit == 0x7Fu) { return 0; }
                cp = static_cast<char32_t>(unit);
            }
            if (const auto ev = encode_utf8_codepoint(cp); ev.m_length > 0u) { emit_event(win, ev); }
        } return 0;
        case WM_INPUT: { handle_raw_input(win, lparam); } return DefWindowProcW(hwnd, msg, wparam, lparam);
        case WM_MOUSEMOVE: {
            if (not win.m_mouse_inside) {
                win.m_mouse_inside = true;
                TRACKMOUSEEVENT tme {.cbSize = sizeof(tme), .dwFlags = TME_LEAVE, .hwndTrack = hwnd, .dwHoverTime = 0};
                TrackMouseEvent(&tme);
                emit_event(win, PointerEnterEvent {});
            }
            if (win.m_state.m_cursor_mode == CursorMode::eLocked and win.m_state.m_focused and not win.m_in_size_move) { return 0; }
            const float x = static_cast<float>(GET_X_LPARAM(lparam));
            const float y = static_cast<float>(GET_Y_LPARAM(lparam));
            const float dx = win.m_has_last_mouse ? (x - win.m_last_mouse_x) : 0.0f;
            const float dy = win.m_has_last_mouse ? (y - win.m_last_mouse_y) : 0.0f;
            win.m_last_mouse_x = x;
            win.m_last_mouse_y = y;
            win.m_has_last_mouse = true;
            emit_event(win, PointerMoveEvent {.m_x = x, .m_y = y, .m_delta_x = dx, .m_delta_y = dy, .m_buttons = win.m_mouse_buttons});
        } return 0;
        case WM_MOUSELEAVE: {
            win.m_mouse_inside = false;
            win.m_has_last_mouse = false;
            emit_event(win, PointerLeaveEvent {});
        } return 0;
        case WM_LBUTTONDOWN: { handle_mouse_button(win, MouseButton::eLeft, true, lparam); } return 0;
        case WM_LBUTTONUP: { handle_mouse_button(win, MouseButton::eLeft, false, lparam); } return 0;
        case WM_RBUTTONDOWN: { handle_mouse_button(win, MouseButton::eRight, true, lparam); } return 0;
        case WM_RBUTTONUP: { handle_mouse_button(win, MouseButton::eRight, false, lparam); } return 0;
        case WM_MBUTTONDOWN: { handle_mouse_button(win, MouseButton::eMiddle, true, lparam); } return 0;
        case WM_MBUTTONUP: { handle_mouse_button(win, MouseButton::eMiddle, false, lparam); } return 0;
        case WM_XBUTTONDOWN: { handle_mouse_button(win, GET_XBUTTON_WPARAM(wparam) == XBUTTON1 ? MouseButton::eX1 : MouseButton::eX2, true, lparam); } return TRUE; // Win32 requires TRUE for XBUTTON.
        case WM_XBUTTONUP: { handle_mouse_button(win, GET_XBUTTON_WPARAM(wparam) == XBUTTON1 ? MouseButton::eX1 : MouseButton::eX2, false, lparam); } return TRUE;
        case WM_MOUSEWHEEL: {
            const float delta = static_cast<float>(GET_WHEEL_DELTA_WPARAM(wparam)) / static_cast<float>(WHEEL_DELTA);
            emit_event(win, MouseScrollEvent {.m_delta_x = 0.0f, .m_delta_y = delta, .m_mods = query_key_mods(), .m_mode = ScrollMode::eLines});
        } return 0;
        case k_wm_mouse_hwheel: {
            const float delta = static_cast<float>(GET_WHEEL_DELTA_WPARAM(wparam)) / static_cast<float>(WHEEL_DELTA);
            emit_event(win, MouseScrollEvent {.m_delta_x = delta, .m_delta_y = 0.0f, .m_mods = query_key_mods(), .m_mode = ScrollMode::eLines});
        } return 0;
        case WM_SHOWWINDOW: {
            win.m_state.m_visible = (wparam != FALSE);
            publish_state(win);
            sync_cursor_capture(win);
        } break;
        case WM_DESTROY: {
            if (win.m_clip_active) { ClipCursor(nullptr); win.m_clip_active = false; }
            if (win.m_raw_input_active) { set_raw_mouse_enabled(win, false); }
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
    PlatformDisplayStorage & display_storage, PlatformWindowStorage & win_storage, DisplayHost host,
    std::uint32_t slot_index, WindowId id, const WindowOptions & options,
    win::platform::WindowHandle & out_handle, WindowStateSnapshot & out_initial_state) noexcept
{
    auto & disp = display_of(display_storage);
    auto * win = std::construct_at(reinterpret_cast<Win32WindowData *>(win_storage.m_bytes));
    win->m_display_p = &disp;
    win->m_host = host;
    win->m_id = id;
    win->m_slot_index = slot_index;
    win->m_resizable = has_flags(options.getFlags(), WindowFlags::eResizable);
    win->m_borderless = has_flags(options.getFlags(), WindowFlags::eBorderless);
    win->m_suppress_events = true;
    if (const auto min_sz = options.getMinSize()) { win->m_min_size = *min_sz; win->m_has_min_size = true; }
    if (const auto max_sz = options.getMaxSize()) { win->m_max_size = *max_sz; win->m_has_max_size = true; }

    const DisplayInfo primary = get_primary_display(display_storage).value_or(DisplayInfo {
        .m_pixel_size = config::k_fallback_display_pixel_size,
        .m_work_size = config::k_fallback_display_pixel_size,
        .m_scale = {1.0f, 1.0f},
        .m_is_primary = true,
    });
    const float initial_scale = primary.m_scale.m_x > 0.0f ? primary.m_scale.m_x : 1.0f;
    const auto initial_dpi = static_cast<UINT>(std::round(initial_scale * 96.0f));
    win->m_state.m_scale = {initial_scale, initial_scale};
    win->m_state.m_cursor_mode = options.getCursorMode();

    std::uint32_t client_px_w = 0, client_px_h = 0;
    if (const auto ratio = options.getSizeRatio()) {
        const std::uint32_t base_w = primary.m_work_size.m_width > 0 ? primary.m_work_size.m_width : primary.m_pixel_size.m_width;
        const std::uint32_t base_h = primary.m_work_size.m_height > 0 ? primary.m_work_size.m_height : primary.m_pixel_size.m_height;
        client_px_w = std::max<std::uint32_t>(1u, static_cast<std::uint32_t>(std::round(static_cast<float>(base_w) * ratio->first)));
        client_px_h = std::max<std::uint32_t>(1u, static_cast<std::uint32_t>(std::round(static_cast<float>(base_h) * ratio->second)));
    } else {
        client_px_w = scale_logical_to_pixel(options.getLogicalSize().m_width, initial_scale);
        client_px_h = scale_logical_to_pixel(options.getLogicalSize().m_height, initial_scale);
    }

    const DWORD style = compute_windowed_style(win->m_resizable, win->m_borderless);
    const DWORD ex_style = WS_EX_APPWINDOW;
    RECT rect {0, 0, static_cast<LONG>(client_px_w), static_cast<LONG>(client_px_h)};
    adjust_rect_for_dpi(disp, rect, style, ex_style, initial_dpi);
    const int outer_w = static_cast<int>(rect.right - rect.left);
    const int outer_h = static_cast<int>(rect.bottom - rect.top);

    int pos_x = CW_USEDEFAULT, pos_y = CW_USEDEFAULT;
    if (const auto pos = options.getPosition()) {
        pos_x = static_cast<int>(pos->m_x) + static_cast<int>(rect.left);
        pos_y = static_cast<int>(pos->m_y) + static_cast<int>(rect.top);
    } else if (primary.m_work_size.m_width > 0 and primary.m_work_size.m_height > 0) {
        pos_x = primary.m_work_origin.m_x + (static_cast<int>(primary.m_work_size.m_width) - outer_w) / 2;
        pos_y = primary.m_work_origin.m_y + (static_cast<int>(primary.m_work_size.m_height) - outer_h) / 2;
    }

    std::array<wchar_t, 512> title_buf {};
    utf8_to_utf16(options.getTitle(), title_buf.data(), title_buf.size());
    win->m_hwnd.reset(CreateWindowExW(ex_style, disp.m_class_name.data(), title_buf.data(), style, pos_x, pos_y, outer_w, outer_h, nullptr, nullptr, disp.m_hinstance, win));
    if (not win->m_hwnd) { std::destroy_at(win); return make_error_code(errc::window_creation_failed); }
    const HWND hwnd = win->m_hwnd.get();

    const float actual_scale = static_cast<float>(query_window_dpi(disp, hwnd)) / 96.0f;
    win->m_state.m_scale = {actual_scale, actual_scale};
    refresh_client_geometry(*win);
    const bool want_fullscreen = has_flags(options.getFlags(), WindowFlags::eFullscreen);
    if (want_fullscreen) { window_set_mode(display_storage, win_storage, WindowMode::eBorderlessFullscreen); }
    if (not has_flags(options.getFlags(), WindowFlags::eHidden)) {
        int show_cmd = SW_SHOWNORMAL;
        if (has_flags(options.getFlags(), WindowFlags::eMinimized)) { show_cmd = SW_SHOWMINIMIZED; }
        else if (not want_fullscreen and has_flags(options.getFlags(), WindowFlags::eMaximized)) { show_cmd = SW_SHOWMAXIMIZED; }
        ShowWindow(hwnd, show_cmd);
        win->m_state.m_visible = true;
        win->m_state.m_focused = (GetForegroundWindow() == hwnd);
    }

    refresh_client_geometry(*win);
    win->m_state.m_resize_epoch = 1u;
    win->m_suppress_events = false;
    publish_state(*win);
    sync_cursor_capture(*win);
    out_handle = win::platform::WindowHandle {.m_hinstance = static_cast<void *>(disp.m_hinstance), .m_hwnd = static_cast<void *>(hwnd)};
    out_initial_state = win->m_state;
    return {};
}

void window_destroy(PlatformDisplayStorage &, PlatformWindowStorage & win_storage, DisplayHost) noexcept
{
    auto & win = window_of(win_storage);
    win.m_suppress_events = true;
    if (win.m_clip_active) { ClipCursor(nullptr); win.m_clip_active = false; }
    if (win.m_raw_input_active) { set_raw_mouse_enabled(win, false); }
    win.m_hwnd.reset();
    std::destroy_at(&win);
}

std::error_code window_show(PlatformDisplayStorage &, PlatformWindowStorage & win_storage) noexcept
{
    auto & win = window_of(win_storage);
    const HWND hwnd = win.m_hwnd.get();
    if (not hwnd) { return make_error_code(errc::window_not_created); }
    ShowWindow(hwnd, SW_SHOW);
    win.m_state.m_visible = true;
    publish_state(win);
    sync_cursor_capture(win);
    return {};
}

std::error_code window_hide(PlatformDisplayStorage &, PlatformWindowStorage & win_storage) noexcept
{
    auto & win = window_of(win_storage);
    const HWND hwnd = win.m_hwnd.get();
    if (not hwnd) { return make_error_code(errc::window_not_created); }
    ShowWindow(hwnd, SW_HIDE);
    win.m_state.m_visible = false;
    win.m_state.m_focused = false;
    publish_state(win);
    sync_cursor_capture(win);
    return {};
}

std::error_code window_focus(PlatformDisplayStorage &, PlatformWindowStorage & win_storage) noexcept
{
    auto & win = window_of(win_storage);
    const HWND hwnd = win.m_hwnd.get();
    if (not hwnd) { return make_error_code(errc::window_not_created); }
    BringWindowToTop(hwnd);
    SetForegroundWindow(hwnd);
    SetFocus(hwnd);
    return {};
}

std::error_code window_set_title(PlatformDisplayStorage &, PlatformWindowStorage & win_storage, std::string_view utf8_title) noexcept
{
    auto & win = window_of(win_storage);
    const HWND hwnd = win.m_hwnd.get();
    if (not hwnd) { return make_error_code(errc::window_not_created); }
    std::array<wchar_t, 512> title_buf {};
    utf8_to_utf16(utf8_title, title_buf.data(), title_buf.size());
    SetWindowTextW(hwnd, title_buf.data());
    return {};
}

std::error_code window_set_logical_size(PlatformDisplayStorage & display_storage, PlatformWindowStorage & win_storage, LogicalSize size) noexcept
{
    auto & disp = display_of(display_storage);
    auto & win = window_of(win_storage);
    const HWND hwnd = win.m_hwnd.get();
    if (not hwnd) { return make_error_code(errc::window_not_created); }
    const UINT dpi = query_window_dpi(disp, hwnd);
    const float scale = static_cast<float>(dpi) / 96.0f;
    RECT rect {0, 0, static_cast<LONG>(scale_logical_to_pixel(size.m_width, scale)), static_cast<LONG>(scale_logical_to_pixel(size.m_height, scale))};
    adjust_rect_for_dpi(disp, rect, static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_STYLE)), static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_EXSTYLE)), dpi);
    SetWindowPos(hwnd, nullptr, 0, 0, static_cast<int>(rect.right - rect.left), static_cast<int>(rect.bottom - rect.top), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    return {};
}

std::error_code window_set_position(PlatformDisplayStorage & display_storage, PlatformWindowStorage & win_storage, Position position) noexcept
{
    auto & disp = display_of(display_storage);
    auto & win = window_of(win_storage);
    const HWND hwnd = win.m_hwnd.get();
    if (not hwnd) { return make_error_code(errc::window_not_created); }
    const UINT dpi = query_window_dpi(disp, hwnd);
    RECT rect {0, 0, 0, 0};
    adjust_rect_for_dpi(disp, rect, static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_STYLE)), static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_EXSTYLE)), dpi);
    SetWindowPos(hwnd, nullptr, static_cast<int>(position.m_x) + static_cast<int>(rect.left), static_cast<int>(position.m_y) + static_cast<int>(rect.top), 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    return {};
}

std::error_code window_set_mode(PlatformDisplayStorage &, PlatformWindowStorage & win_storage, WindowMode mode) noexcept
{
    auto & win = window_of(win_storage);
    const HWND hwnd = win.m_hwnd.get();
    if (not hwnd) { return make_error_code(errc::window_not_created); }
    const bool want_fullscreen = (mode == WindowMode::eBorderlessFullscreen);
    if (want_fullscreen == win.m_state.m_fullscreen) { return {}; }
    if (want_fullscreen) {
        win.m_saved_style = static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_STYLE));
        win.m_saved_ex_style = static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_EXSTYLE));
        win.m_saved_placement.length = sizeof(WINDOWPLACEMENT);
        win.m_has_saved_placement = GetWindowPlacement(hwnd, &win.m_saved_placement) != FALSE;
        MONITORINFO mi {};
        mi.cbSize = sizeof(mi);
        HMONITOR monitor = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
        if (not monitor or not GetMonitorInfoW(monitor, &mi)) { return make_error_code(errc::display_query_failed); }
        SetWindowLongPtrW(hwnd, GWL_STYLE, static_cast<LONG_PTR>((win.m_saved_style & ~static_cast<DWORD>(WS_OVERLAPPEDWINDOW)) | WS_POPUP));
        SetWindowPos(hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        win.m_state.m_fullscreen = true;
    } else {
        const DWORD style = compute_windowed_style(win.m_resizable, win.m_borderless) | (win.m_state.m_visible ? WS_VISIBLE : 0u);
        SetWindowLongPtrW(hwnd, GWL_STYLE, static_cast<LONG_PTR>(style));
        SetWindowLongPtrW(hwnd, GWL_EXSTYLE, static_cast<LONG_PTR>(win.m_saved_ex_style));
        if (win.m_has_saved_placement) {
            WINDOWPLACEMENT restored = win.m_saved_placement;
            if (not win.m_state.m_visible) { restored.showCmd = SW_HIDE; }
            else if (restored.showCmd == SW_HIDE) { restored.showCmd = SW_SHOWNORMAL; }
            SetWindowPlacement(hwnd, &restored);
        }
        SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        win.m_state.m_fullscreen = false;
    }
    refresh_client_geometry(win);
    publish_state(win);
    sync_cursor_capture(win);
    return {};
}

namespace {

void apply_windowed_style(Win32WindowData & win) noexcept
{
    if (win.m_state.m_fullscreen) { return; }
    const HWND hwnd = win.m_hwnd.get();
    const DWORD style = compute_windowed_style(win.m_resizable, win.m_borderless) | (win.m_state.m_visible ? WS_VISIBLE : 0u);
    SetWindowLongPtrW(hwnd, GWL_STYLE, static_cast<LONG_PTR>(style));
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
}

} // namespace

std::error_code window_set_resizable(PlatformDisplayStorage &, PlatformWindowStorage & win_storage, bool resizable) noexcept
{
    auto & win = window_of(win_storage);
    if (not win.m_hwnd) { return make_error_code(errc::window_not_created); }
    win.m_resizable = resizable;
    apply_windowed_style(win);
    return {};
}

std::error_code window_set_borderless(PlatformDisplayStorage &, PlatformWindowStorage & win_storage, bool borderless) noexcept
{
    auto & win = window_of(win_storage);
    if (not win.m_hwnd) { return make_error_code(errc::window_not_created); }
    win.m_borderless = borderless;
    apply_windowed_style(win);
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

} // namespace lcf::win::details::platform

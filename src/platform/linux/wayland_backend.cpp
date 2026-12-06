#include "platform/linux/wayland_backend.h"

#include "platform/linux/linux_keycodes.h"
#include "platform/linux/wayland_abi.h"

#include <window/core/error.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <new>
#include <ranges>
#include <span>
#include <string>
#include <string_view>

#include <cerrno>
#include <linux/input-event-codes.h>
#include <poll.h>
#include <unistd.h>

namespace lcf::win::details::platform::linux_wayland {

namespace stdr = std::ranges;
using namespace abi;
using linux_detail::WakeEventFd;
using linux_detail::compute_poll_timeout_ms;
using linux_detail::evdev_to_key_code;
using linux_detail::key_code_to_mod_flag;
using linux_detail::make_fallback_display_info;
using linux_detail::resolve_initial_logical_size;
using linux_detail::scale_logical_to_pixel;

namespace {

inline constexpr std::size_t k_max_outputs = 8u;
inline constexpr std::size_t k_max_win_outputs = 4u;

struct WaylandDisplayData;
struct WaylandWindowData;

struct WaylandOutputEntry
{
    WaylandDisplayData * m_display_p = nullptr;
    wl_output * m_output = nullptr;
    std::uint32_t m_global_name = 0u;
    DisplayInfo m_info {};
    bool m_active = false;
};

struct WaylandDisplayData
{
    const WaylandApi * m_api_p = nullptr;
    wl_display * m_wl_display = nullptr;
    wl_registry * m_registry = nullptr;
    wl_compositor * m_compositor = nullptr;
    wl_shm * m_shm = nullptr;
    wl_seat * m_seat = nullptr;
    wl_pointer * m_pointer = nullptr;
    wl_keyboard * m_keyboard = nullptr;
    xdg_wm_base * m_xdg_wm_base = nullptr;
    zwp_relative_pointer_manager_v1 * m_relative_pointer_manager = nullptr;
    zwp_pointer_constraints_v1 * m_pointer_constraints = nullptr;
    zxdg_decoration_manager_v1 * m_decoration_manager = nullptr;
    wl_cursor_theme * m_cursor_theme = nullptr;
    wl_surface * m_cursor_surface = nullptr;
    wl_cursor * m_default_cursor = nullptr;

    DisplayHost m_host {};
    WakeEventFd m_wake_event_fd {};
    std::uint32_t m_compositor_version = 1u;

    std::array<WaylandOutputEntry, k_max_outputs> m_outputs {};

    std::uint32_t m_keyboard_slot_index = 0u;
    WindowId m_keyboard_window_id = WindowId::eInvalid;
    std::uint32_t m_pointer_slot_index = 0u;
    WindowId m_pointer_window_id = WindowId::eInvalid;
    std::uint32_t m_pointer_enter_serial = 0u;
    KeyModFlags m_mods = KeyModFlags::eNone;

    bool m_has_scroll = false;
    float m_scroll_dx = 0.0f;
    float m_scroll_dy = 0.0f;
    ScrollMode m_scroll_mode = ScrollMode::ePixels;

    std::int32_t m_repeat_rate = 25;
    std::int32_t m_repeat_delay_ms = 600;
    bool m_has_repeat = false;
    std::uint32_t m_repeat_scancode = 0u;
    KeyCode m_repeat_key = KeyCode::eUnknown;
    clock_t::time_point m_repeat_next_time {};
};

struct WaylandWindowData
{
    WaylandDisplayData * m_display_p = nullptr;
    wl_surface * m_surface = nullptr;
    xdg_surface * m_xdg_surface = nullptr;
    xdg_toplevel * m_xdg_toplevel = nullptr;
    zxdg_toplevel_decoration_v1 * m_decoration = nullptr;
    zwp_locked_pointer_v1 * m_locked_pointer = nullptr;
    zwp_confined_pointer_v1 * m_confined_pointer = nullptr;
    zwp_relative_pointer_v1 * m_relative_pointer = nullptr;

    DisplayHost m_host {};
    std::uint32_t m_slot_index = 0u;
    WindowId m_id = WindowId::eInvalid;
    WindowStateSnapshot m_state {};
    LogicalSize m_min_size {};
    LogicalSize m_max_size {};
    std::array<wl_output *, k_max_win_outputs> m_entered_outputs {};

    MouseButtonFlags m_mouse_buttons = MouseButtonFlags::eNone;
    float m_last_mouse_x = 0.0f;
    float m_last_mouse_y = 0.0f;
    bool m_has_last_mouse = false;
    bool m_resizable = true;
    bool m_borderless = false;
    bool m_configured = false;

    std::int32_t m_pending_width = 0;
    std::int32_t m_pending_height = 0;
    bool m_pending_maximized = false;
    bool m_pending_fullscreen = false;
    bool m_pending_resizing = false;
    bool m_pending_activated = false;
};

static_assert(sizeof(WaylandDisplayData) <= linux_detail::k_linux_backend_storage_bytes);
static_assert(sizeof(WaylandWindowData) <= sizeof(PlatformWindowStorage));

WaylandDisplayData & as_disp(LinuxDisplayStorage & s) noexcept { return *std::launder(reinterpret_cast<WaylandDisplayData *>(s.m_backend_storage)); }
const WaylandDisplayData & as_disp(const LinuxDisplayStorage & s) noexcept { return *std::launder(reinterpret_cast<const WaylandDisplayData *>(s.m_backend_storage)); }
WaylandWindowData & as_win(PlatformWindowStorage & s) noexcept { return *std::launder(reinterpret_cast<WaylandWindowData *>(s.m_bytes)); }

template <typename Proxy>
wl_proxy * as_proxy(Proxy * p) noexcept { return reinterpret_cast<wl_proxy *>(p); }

template <typename Listener>
void add_listener(const WaylandApi & api, void * proxy, const Listener & listener, void * data) noexcept
{
    api.proxy_add_listener(
        reinterpret_cast<wl_proxy *>(proxy),
        reinterpret_cast<void (**)(void)>(const_cast<Listener *>(&listener)),
        data);
}

void destroy_proxy_opcode0(const WaylandApi & api, void * proxy) noexcept
{
    if (not proxy) { return; }
    auto * p = reinterpret_cast<wl_proxy *>(proxy);
    (void)api.proxy_marshal_flags(p, 0u, nullptr, api.proxy_get_version(p), k_wl_marshal_flag_destroy);
}

WaylandWindowData * find_window_by_slot(WaylandDisplayData & d, std::uint32_t slot, WindowId id) noexcept
{
    if (not is_valid(id)) { return nullptr; }
    if (d.m_host.getSlotWindowId(slot) != id) { return nullptr; }
    auto * storage = d.m_host.getWindowStorage(slot);
    return storage ? &as_win(*storage) : nullptr;
}

WaylandWindowData * find_window_by_surface(WaylandDisplayData & d, wl_surface * surface) noexcept
{
    if (not surface) { return nullptr; }
    const std::size_t max_slots = d.m_host.getMaxWindowCount();
    for (std::size_t i = 0; i < max_slots; ++i) {
        const auto slot_idx = static_cast<std::uint32_t>(i);
        if (not is_valid(d.m_host.getSlotWindowId(slot_idx))) { continue; }
        if (auto * storage = d.m_host.getWindowStorage(slot_idx)) {
            auto & win = as_win(*storage);
            if (win.m_surface == surface) { return &win; }
        }
    }
    return nullptr;
}

void publish_state(WaylandWindowData & win) noexcept
{
    if (win.m_host) { win.m_host.storeWindowState(win.m_slot_index, win.m_state); }
}

void emit_event(WaylandWindowData & win, EventPayload payload) noexcept
{
    if (win.m_host) { win.m_host.pushEvent(Event {.m_window_id = win.m_id, .m_payload = payload}); }
}

void wl_surface_commit(const WaylandApi & api, wl_surface * surface) noexcept
{
    if (not surface) { return; }
    (void)api.proxy_marshal_flags(as_proxy(surface), 6u, nullptr, api.proxy_get_version(as_proxy(surface)), 0u);
}

void wl_surface_attach_null(const WaylandApi & api, wl_surface * surface) noexcept
{
    if (not surface) { return; }
    (void)api.proxy_marshal_flags(as_proxy(surface), 1u, nullptr, api.proxy_get_version(as_proxy(surface)), 0u, nullptr, std::int32_t {0}, std::int32_t {0});
}

void wl_surface_set_buffer_scale(const WaylandApi & api, wl_surface * surface, std::int32_t scale) noexcept
{
    if (not surface) { return; }
    const auto ver = api.proxy_get_version(as_proxy(surface));
    if (ver >= 3u) {
        (void)api.proxy_marshal_flags(as_proxy(surface), 8u, nullptr, ver, 0u, scale);
    }
}

void update_pointer_cursor(WaylandDisplayData & d, WaylandWindowData * win) noexcept
{
    if (not d.m_pointer or d.m_pointer_enter_serial == 0u) { return; }
    const bool hide = win and (win->m_state.m_cursor_mode == CursorMode::eHidden or win->m_state.m_cursor_mode == CursorMode::eLocked);
    if (hide) {
        (void)d.m_api_p->proxy_marshal_flags(as_proxy(d.m_pointer), 0u, nullptr, d.m_api_p->proxy_get_version(as_proxy(d.m_pointer)), 0u, d.m_pointer_enter_serial, nullptr, std::int32_t {0}, std::int32_t {0});
        return;
    }
    if (not d.m_api_p->m_has_cursor or not d.m_default_cursor or d.m_default_cursor->image_count == 0u or not d.m_cursor_surface) { return; }
    auto * img = d.m_default_cursor->images[0];
    auto * buf = d.m_api_p->cursor_image_get_buffer(img);
    if (not buf) { return; }
    (void)d.m_api_p->proxy_marshal_flags(as_proxy(d.m_pointer), 0u, nullptr, d.m_api_p->proxy_get_version(as_proxy(d.m_pointer)), 0u, d.m_pointer_enter_serial, d.m_cursor_surface, static_cast<std::int32_t>(img->hotspot_x), static_cast<std::int32_t>(img->hotspot_y));
    (void)d.m_api_p->proxy_marshal_flags(as_proxy(d.m_cursor_surface), 1u, nullptr, d.m_api_p->proxy_get_version(as_proxy(d.m_cursor_surface)), 0u, buf, std::int32_t {0}, std::int32_t {0});
    (void)d.m_api_p->proxy_marshal_flags(as_proxy(d.m_cursor_surface), 2u, nullptr, d.m_api_p->proxy_get_version(as_proxy(d.m_cursor_surface)), 0u, std::int32_t {0}, std::int32_t {0}, static_cast<std::int32_t>(img->width), static_cast<std::int32_t>(img->height));
    wl_surface_commit(*d.m_api_p, d.m_cursor_surface);
}

void on_rel_motion(void * data, zwp_relative_pointer_v1 *, std::uint32_t, std::uint32_t, wl_fixed_t, wl_fixed_t, wl_fixed_t dx_unaccel, wl_fixed_t dy_unaccel) noexcept
{
    auto & win = *static_cast<WaylandWindowData *>(data);
    if (win.m_state.m_cursor_mode != CursorMode::eLocked) { return; }
    const float dx = wl_fixed_to_float(dx_unaccel);
    const float dy = wl_fixed_to_float(dy_unaccel);
    if (dx != 0.0f or dy != 0.0f) {
        emit_event(win, RawMouseDeltaEvent {.m_delta_x = dx, .m_delta_y = dy, .m_buttons = win.m_mouse_buttons});
    }
}

void on_locked_noop(void *, zwp_locked_pointer_v1 *) noexcept {}
void on_confined_noop(void *, zwp_confined_pointer_v1 *) noexcept {}

const zwp_relative_pointer_v1_listener k_rel_ptr_listener {on_rel_motion};
const zwp_locked_pointer_v1_listener k_locked_ptr_listener {on_locked_noop, on_locked_noop};
const zwp_confined_pointer_v1_listener k_confined_ptr_listener {on_confined_noop, on_confined_noop};

void destroy_pointer_constraints(WaylandDisplayData & d, WaylandWindowData & win) noexcept
{
    if (win.m_relative_pointer) { destroy_proxy_opcode0(*d.m_api_p, win.m_relative_pointer); win.m_relative_pointer = nullptr; }
    if (win.m_locked_pointer) { destroy_proxy_opcode0(*d.m_api_p, win.m_locked_pointer); win.m_locked_pointer = nullptr; }
    if (win.m_confined_pointer) { destroy_proxy_opcode0(*d.m_api_p, win.m_confined_pointer); win.m_confined_pointer = nullptr; }
}

void sync_cursor_capture(WaylandDisplayData & d, WaylandWindowData & win) noexcept
{
    destroy_pointer_constraints(d, win);
    if (d.m_pointer_window_id == win.m_id) { update_pointer_cursor(d, &win); }
    const bool active = win.m_state.m_focused and d.m_pointer and win.m_surface;
    if (not active) { return; }
    if (win.m_state.m_cursor_mode == CursorMode::eLocked) {
        if (d.m_pointer_constraints) {
            win.m_locked_pointer = reinterpret_cast<zwp_locked_pointer_v1 *>(d.m_api_p->proxy_marshal_flags(
                as_proxy(d.m_pointer_constraints), 1u, d.m_api_p->iface_locked_pointer,
                d.m_api_p->proxy_get_version(as_proxy(d.m_pointer_constraints)), 0u,
                nullptr, win.m_surface, d.m_pointer, nullptr, k_zwp_pointer_constraints_lifetime_persistent));
            if (win.m_locked_pointer) { add_listener(*d.m_api_p, win.m_locked_pointer, k_locked_ptr_listener, &win); }
        }
        if (d.m_relative_pointer_manager) {
            win.m_relative_pointer = reinterpret_cast<zwp_relative_pointer_v1 *>(d.m_api_p->proxy_marshal_flags(
                as_proxy(d.m_relative_pointer_manager), 1u, d.m_api_p->iface_rel_pointer,
                d.m_api_p->proxy_get_version(as_proxy(d.m_relative_pointer_manager)), 0u, nullptr, d.m_pointer));
            if (win.m_relative_pointer) { add_listener(*d.m_api_p, win.m_relative_pointer, k_rel_ptr_listener, &win); }
        }
    } else if (win.m_state.m_cursor_mode == CursorMode::eConfined and d.m_pointer_constraints) {
        win.m_confined_pointer = reinterpret_cast<zwp_confined_pointer_v1 *>(d.m_api_p->proxy_marshal_flags(
            as_proxy(d.m_pointer_constraints), 2u, d.m_api_p->iface_confined_pointer,
            d.m_api_p->proxy_get_version(as_proxy(d.m_pointer_constraints)), 0u,
            nullptr, win.m_surface, d.m_pointer, nullptr, k_zwp_pointer_constraints_lifetime_persistent));
        if (win.m_confined_pointer) { add_listener(*d.m_api_p, win.m_confined_pointer, k_confined_ptr_listener, &win); }
    }
}

void refresh_window_scale(WaylandWindowData & win) noexcept
{
    auto & d = *win.m_display_p;
    std::int32_t max_scale = 1;
    for (wl_output * out : win.m_entered_outputs) {
        if (not out) { continue; }
        const auto it = stdr::find_if(d.m_outputs, [&](const auto & e) noexcept { return e.m_active and e.m_output == out; });
        if (it != d.m_outputs.end()) {
            max_scale = std::max(max_scale, static_cast<std::int32_t>(it->m_info.m_scale.m_x));
        }
    }
    const float fscale = static_cast<float>(max_scale);
    if (fscale == win.m_state.m_scale.m_x) { return; }
    win.m_state.m_scale = {fscale, fscale};
    win.m_state.m_pixel_size = {
        scale_logical_to_pixel(win.m_state.m_logical_size.m_width, fscale),
        scale_logical_to_pixel(win.m_state.m_logical_size.m_height, fscale),
    };
    wl_surface_set_buffer_scale(*d.m_api_p, win.m_surface, max_scale);
    publish_state(win);
    emit_event(win, DpiChangedEvent {
        .m_scale = win.m_state.m_scale,
        .m_pixel_size = win.m_state.m_pixel_size,
        .m_logical_size = win.m_state.m_logical_size,
    });
}

void on_output_geometry(void * data, wl_output *, std::int32_t x, std::int32_t y, std::int32_t, std::int32_t, std::int32_t, const char *, const char *, std::int32_t) noexcept
{
    auto & entry = *static_cast<WaylandOutputEntry *>(data);
    entry.m_info.m_origin = {x, y};
    entry.m_info.m_work_origin = {x, y};
}

void on_output_mode(void * data, wl_output *, std::uint32_t flags, std::int32_t width, std::int32_t height, std::int32_t refresh_mhz) noexcept
{
    if ((flags & k_wl_output_mode_current) == 0u or width <= 0 or height <= 0) { return; }
    auto & entry = *static_cast<WaylandOutputEntry *>(data);
    entry.m_info.m_pixel_size = {static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)};
    entry.m_info.m_work_size = entry.m_info.m_pixel_size;
    if (refresh_mhz > 0) { entry.m_info.m_refresh_rate_hz = static_cast<float>(refresh_mhz) / 1000.0f; }
}

void on_output_done(void *, wl_output *) noexcept {}

void on_output_scale(void * data, wl_output *, std::int32_t factor) noexcept
{
    auto & entry = *static_cast<WaylandOutputEntry *>(data);
    const float s = static_cast<float>(std::max<std::int32_t>(1, factor));
    entry.m_info.m_scale = {s, s};
}

const wl_output_listener k_output_listener {on_output_geometry, on_output_mode, on_output_done, on_output_scale};

void on_pointer_enter(void * data, wl_pointer *, std::uint32_t serial, wl_surface * surface, wl_fixed_t sx, wl_fixed_t sy) noexcept
{
    auto & d = *static_cast<WaylandDisplayData *>(data);
    d.m_pointer_enter_serial = serial;
    auto * win = find_window_by_surface(d, surface);
    if (not win) { d.m_pointer_window_id = WindowId::eInvalid; return; }
    d.m_pointer_slot_index = win->m_slot_index;
    d.m_pointer_window_id = win->m_id;
    win->m_last_mouse_x = wl_fixed_to_float(sx);
    win->m_last_mouse_y = wl_fixed_to_float(sy);
    win->m_has_last_mouse = true;
    update_pointer_cursor(d, win);
    emit_event(*win, PointerEnterEvent {});
}

void on_pointer_leave(void * data, wl_pointer *, std::uint32_t, wl_surface * surface) noexcept
{
    auto & d = *static_cast<WaylandDisplayData *>(data);
    if (auto * win = find_window_by_surface(d, surface)) {
        win->m_has_last_mouse = false;
        if (d.m_pointer_window_id == win->m_id) { d.m_pointer_window_id = WindowId::eInvalid; }
        emit_event(*win, PointerLeaveEvent {});
    }
}

void on_pointer_motion(void * data, wl_pointer *, std::uint32_t, wl_fixed_t sx, wl_fixed_t sy) noexcept
{
    auto & d = *static_cast<WaylandDisplayData *>(data);
    auto * win = find_window_by_slot(d, d.m_pointer_slot_index, d.m_pointer_window_id);
    if (not win or (win->m_state.m_cursor_mode == CursorMode::eLocked and win->m_relative_pointer)) { return; }
    const float x = wl_fixed_to_float(sx);
    const float y = wl_fixed_to_float(sy);
    const float dx = win->m_has_last_mouse ? (x - win->m_last_mouse_x) : 0.0f;
    const float dy = win->m_has_last_mouse ? (y - win->m_last_mouse_y) : 0.0f;
    win->m_last_mouse_x = x;
    win->m_last_mouse_y = y;
    win->m_has_last_mouse = true;
    emit_event(*win, PointerMoveEvent {.m_x = x, .m_y = y, .m_delta_x = dx, .m_delta_y = dy, .m_buttons = win->m_mouse_buttons});
}

void on_pointer_button(void * data, wl_pointer *, std::uint32_t, std::uint32_t, std::uint32_t button, std::uint32_t state) noexcept
{
    auto & d = *static_cast<WaylandDisplayData *>(data);
    auto * win = find_window_by_slot(d, d.m_pointer_slot_index, d.m_pointer_window_id);
    if (not win) { return; }
    MouseButton btn = MouseButton::eLeft;
    switch (button) {
        case BTN_LEFT: { btn = MouseButton::eLeft; } break;
        case BTN_RIGHT: { btn = MouseButton::eRight; } break;
        case BTN_MIDDLE: { btn = MouseButton::eMiddle; } break;
        case BTN_SIDE: { btn = MouseButton::eX1; } break;
        case BTN_EXTRA: { btn = MouseButton::eX2; } break;
        default: { return; }
    }
    const bool pressed = (state != 0u);
    const MouseButtonFlags bit = to_mouse_button_flag(btn);
    if (pressed) { win->m_mouse_buttons |= bit; }
    else { win->m_mouse_buttons &= ~bit; }
    if (pressed) {
        emit_event(*win, MouseButtonPressedEvent {.m_x = win->m_last_mouse_x, .m_y = win->m_last_mouse_y, .m_mods = d.m_mods, .m_button = btn, .m_buttons = win->m_mouse_buttons});
    } else {
        emit_event(*win, MouseButtonReleasedEvent {.m_x = win->m_last_mouse_x, .m_y = win->m_last_mouse_y, .m_mods = d.m_mods, .m_button = btn, .m_buttons = win->m_mouse_buttons});
    }
}

void on_pointer_axis(void * data, wl_pointer *, std::uint32_t, std::uint32_t axis, wl_fixed_t value) noexcept
{
    auto & d = *static_cast<WaylandDisplayData *>(data);
    const float v = wl_fixed_to_float(value);
    d.m_has_scroll = true;
    // Wayland vertical axis is +down; invert to match +Y = up/forward.
    if (axis == k_wl_pointer_axis_vertical) { d.m_scroll_dy -= v / 10.0f; }
    else if (axis == k_wl_pointer_axis_horizontal) { d.m_scroll_dx += v / 10.0f; }
}

void on_pointer_frame(void * data, wl_pointer *) noexcept
{
    auto & d = *static_cast<WaylandDisplayData *>(data);
    if (not d.m_has_scroll) { return; }
    if (auto * win = find_window_by_slot(d, d.m_pointer_slot_index, d.m_pointer_window_id)) {
        emit_event(*win, MouseScrollEvent {.m_delta_x = d.m_scroll_dx, .m_delta_y = d.m_scroll_dy, .m_mods = d.m_mods, .m_mode = d.m_scroll_mode});
    }
    d.m_has_scroll = false;
    d.m_scroll_dx = 0.0f;
    d.m_scroll_dy = 0.0f;
    d.m_scroll_mode = ScrollMode::ePixels;
}

void on_pointer_axis_source(void * data, wl_pointer *, std::uint32_t source) noexcept
{
    auto & d = *static_cast<WaylandDisplayData *>(data);
    d.m_scroll_mode = (source == k_wl_pointer_axis_source_wheel) ? ScrollMode::eLines : ScrollMode::ePixels;
}

void on_pointer_axis_stop(void *, wl_pointer *, std::uint32_t, std::uint32_t) noexcept {}

void on_pointer_axis_discrete(void * data, wl_pointer *, std::uint32_t axis, std::int32_t discrete) noexcept
{
    auto & d = *static_cast<WaylandDisplayData *>(data);
    d.m_has_scroll = true;
    d.m_scroll_mode = ScrollMode::eLines;
    if (axis == k_wl_pointer_axis_vertical) { d.m_scroll_dy = -static_cast<float>(discrete); }
    else if (axis == k_wl_pointer_axis_horizontal) { d.m_scroll_dx = static_cast<float>(discrete); }
}

const wl_pointer_listener k_pointer_listener {
    on_pointer_enter, on_pointer_leave, on_pointer_motion, on_pointer_button,
    on_pointer_axis, on_pointer_frame, on_pointer_axis_source, on_pointer_axis_stop, on_pointer_axis_discrete,
};

void on_keyboard_keymap(void *, wl_keyboard *, std::uint32_t, std::int32_t fd, std::uint32_t) noexcept
{
    // Compositor hands ownership of keymap fd; close immediately to prevent fd exhaustion.
    if (fd >= 0) { ::close(fd); }
}

void on_keyboard_enter(void * data, wl_keyboard *, std::uint32_t, wl_surface * surface, wl_array *) noexcept
{
    auto & d = *static_cast<WaylandDisplayData *>(data);
    auto * win = find_window_by_surface(d, surface);
    if (not win) { d.m_keyboard_window_id = WindowId::eInvalid; return; }
    d.m_keyboard_slot_index = win->m_slot_index;
    d.m_keyboard_window_id = win->m_id;
    if (not win->m_state.m_focused) {
        win->m_state.m_focused = true;
        publish_state(*win);
        emit_event(*win, FocusGainedEvent {});
        sync_cursor_capture(d, *win);
    }
}

void on_keyboard_leave(void * data, wl_keyboard *, std::uint32_t, wl_surface * surface) noexcept
{
    auto & d = *static_cast<WaylandDisplayData *>(data);
    d.m_has_repeat = false;
    d.m_mods = KeyModFlags::eNone;
    if (auto * win = find_window_by_surface(d, surface)) {
        if (d.m_keyboard_window_id == win->m_id) { d.m_keyboard_window_id = WindowId::eInvalid; }
        win->m_mouse_buttons = MouseButtonFlags::eNone;
        if (win->m_state.m_focused) {
            win->m_state.m_focused = false;
            publish_state(*win);
            sync_cursor_capture(d, *win);
            emit_event(*win, FocusLostEvent {});
        }
    }
}

void on_keyboard_key(void * data, wl_keyboard *, std::uint32_t, std::uint32_t, std::uint32_t key, std::uint32_t state) noexcept
{
    auto & d = *static_cast<WaylandDisplayData *>(data);
    const KeyCode code = evdev_to_key_code(key);
    const bool pressed = (state != 0u);
    if (const KeyModFlags mod = key_code_to_mod_flag(code); mod != KeyModFlags::eNone) {
        if (pressed) { d.m_mods |= mod; }
        else { d.m_mods &= ~mod; }
    }
    auto * win = find_window_by_slot(d, d.m_keyboard_slot_index, d.m_keyboard_window_id);
    if (not win) { return; }
    if (pressed) {
        emit_event(*win, KeyPressedEvent {.m_native_scancode = key, .m_key = code, .m_mods = d.m_mods});
        if (const char ch = linux_detail::key_code_to_ascii(code, d.m_mods); ch != '\0') {
            TextInputEvent tev {};
            tev.m_utf8[0] = ch;
            tev.m_length = 1u;
            emit_event(*win, tev);
        }
        if (d.m_repeat_rate > 0 and key_code_to_mod_flag(code) == KeyModFlags::eNone) {
            d.m_has_repeat = true;
            d.m_repeat_scancode = key;
            d.m_repeat_key = code;
            d.m_repeat_next_time = clock_t::now() + std::chrono::milliseconds(std::max<std::int32_t>(50, d.m_repeat_delay_ms));
        }
    } else {
        if (d.m_has_repeat and d.m_repeat_scancode == key) { d.m_has_repeat = false; }
        emit_event(*win, KeyReleasedEvent {.m_native_scancode = key, .m_key = code, .m_mods = d.m_mods});
    }
}

void on_keyboard_modifiers(void * data, wl_keyboard *, std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t mods_locked, std::uint32_t) noexcept
{
    auto & d = *static_cast<WaylandDisplayData *>(data);
    if (mods_locked & (1u << 1)) { d.m_mods |= KeyModFlags::eCapsLock; }
    else { d.m_mods &= ~KeyModFlags::eCapsLock; }
    if (mods_locked & (1u << 4)) { d.m_mods |= KeyModFlags::eNumLock; }
    else { d.m_mods &= ~KeyModFlags::eNumLock; }
}

void on_keyboard_repeat_info(void * data, wl_keyboard *, std::int32_t rate, std::int32_t delay) noexcept
{
    auto & d = *static_cast<WaylandDisplayData *>(data);
    d.m_repeat_rate = rate;
    d.m_repeat_delay_ms = delay;
}

const wl_keyboard_listener k_keyboard_listener {
    on_keyboard_keymap, on_keyboard_enter, on_keyboard_leave, on_keyboard_key, on_keyboard_modifiers, on_keyboard_repeat_info,
};

void on_seat_capabilities(void * data, wl_seat * seat, std::uint32_t caps) noexcept
{
    auto & d = *static_cast<WaylandDisplayData *>(data);
    const bool has_ptr = (caps & k_wl_seat_capability_pointer) != 0u;
    const bool has_kbd = (caps & k_wl_seat_capability_keyboard) != 0u;

    if (has_ptr and not d.m_pointer) {
        d.m_pointer = reinterpret_cast<wl_pointer *>(d.m_api_p->proxy_marshal_flags(
            as_proxy(seat), 0u, d.m_api_p->iface_pointer, d.m_api_p->proxy_get_version(as_proxy(seat)), 0u, nullptr));
        if (d.m_pointer) { add_listener(*d.m_api_p, d.m_pointer, k_pointer_listener, &d); }
    } else if (not has_ptr and d.m_pointer) {
        if (d.m_api_p->proxy_get_version(as_proxy(d.m_pointer)) >= 3u) {
            (void)d.m_api_p->proxy_marshal_flags(as_proxy(d.m_pointer), 1u, nullptr, d.m_api_p->proxy_get_version(as_proxy(d.m_pointer)), k_wl_marshal_flag_destroy);
        } else {
            d.m_api_p->proxy_destroy(as_proxy(d.m_pointer));
        }
        d.m_pointer = nullptr;
    }

    if (has_kbd and not d.m_keyboard) {
        d.m_keyboard = reinterpret_cast<wl_keyboard *>(d.m_api_p->proxy_marshal_flags(
            as_proxy(seat), 1u, d.m_api_p->iface_keyboard, d.m_api_p->proxy_get_version(as_proxy(seat)), 0u, nullptr));
        if (d.m_keyboard) { add_listener(*d.m_api_p, d.m_keyboard, k_keyboard_listener, &d); }
    } else if (not has_kbd and d.m_keyboard) {
        if (d.m_api_p->proxy_get_version(as_proxy(d.m_keyboard)) >= 3u) {
            destroy_proxy_opcode0(*d.m_api_p, d.m_keyboard);
        } else {
            d.m_api_p->proxy_destroy(as_proxy(d.m_keyboard));
        }
        d.m_keyboard = nullptr;
    }
}

void on_seat_name(void *, wl_seat *, const char *) noexcept {}
const wl_seat_listener k_seat_listener {on_seat_capabilities, on_seat_name};

void on_xdg_wm_base_ping(void * data, xdg_wm_base * base, std::uint32_t serial) noexcept
{
    auto & d = *static_cast<WaylandDisplayData *>(data);
    (void)d.m_api_p->proxy_marshal_flags(as_proxy(base), 3u, nullptr, d.m_api_p->proxy_get_version(as_proxy(base)), 0u, serial);
}

const xdg_wm_base_listener k_xdg_wm_base_listener {on_xdg_wm_base_ping};

wl_proxy * registry_bind(const WaylandApi & api, wl_registry * reg, std::uint32_t name, const wl_interface * iface, std::uint32_t version) noexcept
{
    return api.proxy_marshal_flags(as_proxy(reg), 0u, iface, version, 0u, name, iface->name, version, nullptr);
}

void on_registry_global(void * data, wl_registry * reg, std::uint32_t name, const char * iface_str, std::uint32_t version) noexcept
{
    auto & d = *static_cast<WaylandDisplayData *>(data);
    const std::string_view iface {iface_str ? iface_str : ""};

    if (iface == "wl_compositor" and not d.m_compositor) {
        d.m_compositor_version = std::min<std::uint32_t>(version, 4u);
        d.m_compositor = reinterpret_cast<wl_compositor *>(registry_bind(*d.m_api_p, reg, name, d.m_api_p->iface_compositor, d.m_compositor_version));
    } else if (iface == "wl_shm" and not d.m_shm) {
        d.m_shm = reinterpret_cast<wl_shm *>(registry_bind(*d.m_api_p, reg, name, d.m_api_p->iface_shm, 1u));
    } else if (iface == "xdg_wm_base" and not d.m_xdg_wm_base) {
        const auto ver = std::min<std::uint32_t>(version, 2u);
        d.m_xdg_wm_base = reinterpret_cast<xdg_wm_base *>(registry_bind(*d.m_api_p, reg, name, d.m_api_p->iface_xdg_wm_base, ver));
        if (d.m_xdg_wm_base) { add_listener(*d.m_api_p, d.m_xdg_wm_base, k_xdg_wm_base_listener, &d); }
    } else if (iface == "wl_seat" and not d.m_seat) {
        const auto ver = std::min<std::uint32_t>(version, 5u);
        d.m_seat = reinterpret_cast<wl_seat *>(registry_bind(*d.m_api_p, reg, name, d.m_api_p->iface_seat, ver));
        if (d.m_seat) { add_listener(*d.m_api_p, d.m_seat, k_seat_listener, &d); }
    } else if (iface == "wl_output") {
        const auto it = stdr::find_if(d.m_outputs, [](const auto & e) noexcept { return not e.m_active; });
        if (it != d.m_outputs.end()) {
            const auto ver = std::min<std::uint32_t>(version, 3u);
            auto * out = reinterpret_cast<wl_output *>(registry_bind(*d.m_api_p, reg, name, d.m_api_p->iface_output, ver));
            if (out) {
                const auto idx = static_cast<std::uint32_t>(stdr::distance(d.m_outputs.begin(), it));
                it->m_display_p = &d;
                it->m_output = out;
                it->m_global_name = name;
                it->m_active = true;
                it->m_info = DisplayInfo {
                    .m_id = idx,
                    .m_origin = {0, 0},
                    .m_pixel_size = config::k_fallback_display_pixel_size,
                    .m_work_origin = {0, 0},
                    .m_work_size = config::k_fallback_display_pixel_size,
                    .m_scale = {1.0f, 1.0f},
                    .m_refresh_rate_hz = 60.0f,
                    .m_is_primary = (idx == 0u),
                };
                add_listener(*d.m_api_p, out, k_output_listener, &(*it));
            }
        }
    } else if (iface == "zwp_relative_pointer_manager_v1" and not d.m_relative_pointer_manager) {
        d.m_relative_pointer_manager = reinterpret_cast<zwp_relative_pointer_manager_v1 *>(registry_bind(*d.m_api_p, reg, name, d.m_api_p->iface_rel_pointer_mgr, 1u));
    } else if (iface == "zwp_pointer_constraints_v1" and not d.m_pointer_constraints) {
        d.m_pointer_constraints = reinterpret_cast<zwp_pointer_constraints_v1 *>(registry_bind(*d.m_api_p, reg, name, d.m_api_p->iface_pointer_constraints, 1u));
    } else if (iface == "zxdg_decoration_manager_v1" and not d.m_decoration_manager) {
        d.m_decoration_manager = reinterpret_cast<zxdg_decoration_manager_v1 *>(registry_bind(*d.m_api_p, reg, name, d.m_api_p->iface_decoration_mgr, 1u));
    }
}

void on_registry_global_remove(void * data, wl_registry *, std::uint32_t name) noexcept
{
    auto & d = *static_cast<WaylandDisplayData *>(data);
    for (auto & entry : d.m_outputs) {
        if (entry.m_active and entry.m_global_name == name) {
            if (entry.m_output) {
                if (d.m_api_p->proxy_get_version(as_proxy(entry.m_output)) >= 3u) { destroy_proxy_opcode0(*d.m_api_p, entry.m_output); }
                else { d.m_api_p->proxy_destroy(as_proxy(entry.m_output)); }
            }
            entry = {};
            break;
        }
    }
}

const wl_registry_listener k_registry_listener {on_registry_global, on_registry_global_remove};

void on_surface_enter(void * data, wl_surface *, wl_output * output) noexcept
{
    auto & win = *static_cast<WaylandWindowData *>(data);
    if (stdr::contains(win.m_entered_outputs, output)) { return; }
    if (const auto it = stdr::find(win.m_entered_outputs, nullptr); it != win.m_entered_outputs.end()) { *it = output; }
    refresh_window_scale(win);
}

void on_surface_leave(void * data, wl_surface *, wl_output * output) noexcept
{
    auto & win = *static_cast<WaylandWindowData *>(data);
    if (const auto it = stdr::find(win.m_entered_outputs, output); it != win.m_entered_outputs.end()) { *it = nullptr; }
    refresh_window_scale(win);
}

const wl_surface_listener k_surface_listener {on_surface_enter, on_surface_leave};

void on_xdg_toplevel_configure(void * data, xdg_toplevel *, std::int32_t width, std::int32_t height, wl_array * states) noexcept
{
    auto & win = *static_cast<WaylandWindowData *>(data);
    win.m_pending_width = width;
    win.m_pending_height = height;
    win.m_pending_maximized = false;
    win.m_pending_fullscreen = false;
    win.m_pending_resizing = false;
    win.m_pending_activated = false;
    if (states and states->data and states->size >= sizeof(std::uint32_t)) {
        const std::span<const std::uint32_t> state_span {
            static_cast<const std::uint32_t *>(states->data), states->size / sizeof(std::uint32_t)};
        for (const std::uint32_t st : state_span) {
            switch (st) {
                case k_xdg_toplevel_state_maximized: { win.m_pending_maximized = true; } break;
                case k_xdg_toplevel_state_fullscreen: { win.m_pending_fullscreen = true; } break;
                case k_xdg_toplevel_state_resizing: { win.m_pending_resizing = true; } break;
                case k_xdg_toplevel_state_activated: { win.m_pending_activated = true; } break;
                default: break;
            }
        }
    }
}

void on_xdg_toplevel_close(void * data, xdg_toplevel *) noexcept
{
    auto & win = *static_cast<WaylandWindowData *>(data);
    win.m_state.m_close_requested = true;
    publish_state(win);
    emit_event(win, CloseRequestedEvent {});
}

const xdg_toplevel_listener k_xdg_toplevel_listener {on_xdg_toplevel_configure, on_xdg_toplevel_close};

void on_xdg_surface_configure(void * data, xdg_surface * xdg_surf, std::uint32_t serial) noexcept
{
    auto & win = *static_cast<WaylandWindowData *>(data);
    auto & d = *win.m_display_p;
    (void)d.m_api_p->proxy_marshal_flags(as_proxy(xdg_surf), 4u, nullptr, d.m_api_p->proxy_get_version(as_proxy(xdg_surf)), 0u, serial);

    const bool first_configure = not win.m_configured;
    win.m_configured = true;

    const bool prev_max = win.m_state.m_maximized;
    const LogicalSize next_logical = (win.m_pending_width > 0 and win.m_pending_height > 0)
        ? LogicalSize {static_cast<std::uint32_t>(win.m_pending_width), static_cast<std::uint32_t>(win.m_pending_height)}
        : win.m_state.m_logical_size;
    const PixelSize next_pixel {
        scale_logical_to_pixel(next_logical.m_width, win.m_state.m_scale.m_x),
        scale_logical_to_pixel(next_logical.m_height, win.m_state.m_scale.m_y),
    };
    const bool size_changed = (next_pixel != win.m_state.m_pixel_size) or (next_logical != win.m_state.m_logical_size);

    win.m_state.m_maximized = win.m_pending_maximized;
    win.m_state.m_fullscreen = win.m_pending_fullscreen;
    if (size_changed) {
        win.m_state.m_logical_size = next_logical;
        win.m_state.m_pixel_size = next_pixel;
        ++win.m_state.m_resize_epoch;
    }
    publish_state(win);

    if (not first_configure) {
        if (win.m_state.m_maximized and not prev_max) { emit_event(win, MaximizedEvent {}); }
        else if (not win.m_state.m_maximized and prev_max) { emit_event(win, RestoredEvent {}); }
        if (size_changed) {
            const ResizeEvent rev {.m_pixel_size = next_pixel, .m_logical_size = next_logical, .m_epoch = win.m_state.m_resize_epoch};
            emit_event(win, rev);
            if (win.m_pending_resizing) { win.m_host.notifyLiveResize(win.m_id, rev); }
        }
    }
}

const xdg_surface_listener k_xdg_surface_listener {on_xdg_surface_configure};

void on_decoration_configure(void *, zxdg_toplevel_decoration_v1 *, std::uint32_t) noexcept {}
const zxdg_toplevel_decoration_v1_listener k_decoration_listener {on_decoration_configure};

void apply_min_max_sizes(const WaylandDisplayData & d, const WaylandWindowData & win) noexcept
{
    if (not win.m_xdg_toplevel) { return; }
    const auto ver = d.m_api_p->proxy_get_version(as_proxy(win.m_xdg_toplevel));
    std::int32_t min_w = static_cast<std::int32_t>(win.m_min_size.m_width);
    std::int32_t min_h = static_cast<std::int32_t>(win.m_min_size.m_height);
    std::int32_t max_w = static_cast<std::int32_t>(win.m_max_size.m_width);
    std::int32_t max_h = static_cast<std::int32_t>(win.m_max_size.m_height);
    if (not win.m_resizable) {
        min_w = max_w = static_cast<std::int32_t>(win.m_state.m_logical_size.m_width);
        min_h = max_h = static_cast<std::int32_t>(win.m_state.m_logical_size.m_height);
    }
    (void)d.m_api_p->proxy_marshal_flags(as_proxy(win.m_xdg_toplevel), 8u, nullptr, ver, 0u, min_w, min_h);
    (void)d.m_api_p->proxy_marshal_flags(as_proxy(win.m_xdg_toplevel), 7u, nullptr, ver, 0u, max_w, max_h);
}

void flush_display(const WaylandDisplayData & d) noexcept
{
    if (not d.m_wl_display) { return; }
    while (d.m_api_p->display_flush(d.m_wl_display) < 0 and errno == EAGAIN) {
        pollfd pfd {.fd = d.m_api_p->display_get_fd(d.m_wl_display), .events = POLLOUT, .revents = 0};
        if (::poll(&pfd, 1u, 10) <= 0) { break; }
    }
}

std::uint64_t pump_key_repeat(WaylandDisplayData & d) noexcept
{
    if (not d.m_has_repeat or d.m_repeat_rate <= 0) { return 0u; }
    const auto now = clock_t::now();
    if (now < d.m_repeat_next_time) { return 0u; }
    auto * win = find_window_by_slot(d, d.m_keyboard_slot_index, d.m_keyboard_window_id);
    if (not win) { d.m_has_repeat = false; return 0u; }
    const auto interval = std::chrono::microseconds(1000000 / std::max<std::int32_t>(1, d.m_repeat_rate));
    d.m_repeat_next_time = now + interval;
    emit_event(*win, KeyRepeatEvent {.m_native_scancode = d.m_repeat_scancode, .m_key = d.m_repeat_key, .m_mods = d.m_mods});
    if (const char ch = linux_detail::key_code_to_ascii(d.m_repeat_key, d.m_mods); ch != '\0') {
        TextInputEvent tev {};
        tev.m_utf8[0] = ch;
        tev.m_length = 1u;
        emit_event(*win, tev);
    }
    return 1u;
}

} // namespace

std::error_code display_init(LinuxDisplayStorage & storage, DisplayHost host) noexcept
{
    const auto & api = load_wayland_api();
    if (not api.m_loaded) { return make_error_code(errc::platform_init_failed); }

    auto * d = ::new (storage.m_backend_storage) WaylandDisplayData {};
    d->m_api_p = &api;
    d->m_host = host;
    if (not d->m_wake_event_fd.open()) {
        d->~WaylandDisplayData();
        return make_error_code(errc::platform_init_failed);
    }

    d->m_wl_display = api.display_connect(nullptr);
    if (not d->m_wl_display) {
        d->m_wake_event_fd.close();
        d->~WaylandDisplayData();
        return make_error_code(errc::platform_init_failed);
    }

    d->m_registry = reinterpret_cast<wl_registry *>(api.proxy_marshal_flags(
        as_proxy(d->m_wl_display), 1u, api.iface_registry, 1u, 0u, nullptr));
    if (not d->m_registry) {
        display_shutdown(storage, host);
        return make_error_code(errc::platform_init_failed);
    }
    add_listener(api, d->m_registry, k_registry_listener, d);

    // Two roundtrips: first discovers globals, second receives initial wl_output & wl_seat events.
    if (api.display_roundtrip(d->m_wl_display) < 0 or api.display_roundtrip(d->m_wl_display) < 0) {
        display_shutdown(storage, host);
        return make_error_code(errc::platform_init_failed);
    }
    if (not d->m_compositor or not d->m_xdg_wm_base) {
        display_shutdown(storage, host);
        return make_error_code(errc::platform_init_failed);
    }

    if (api.m_has_cursor and d->m_shm) {
        d->m_cursor_theme = api.cursor_theme_load(nullptr, 24, d->m_shm);
        if (d->m_cursor_theme) {
            d->m_default_cursor = api.cursor_theme_get_cursor(d->m_cursor_theme, "left_ptr");
            if (not d->m_default_cursor) { d->m_default_cursor = api.cursor_theme_get_cursor(d->m_cursor_theme, "default"); }
        }
        d->m_cursor_surface = reinterpret_cast<wl_surface *>(api.proxy_marshal_flags(
            as_proxy(d->m_compositor), 0u, api.iface_surface, d->m_compositor_version, 0u, nullptr));
    }

    flush_display(*d);
    return {};
}

void display_shutdown(LinuxDisplayStorage & storage, DisplayHost) noexcept
{
    auto & d = as_disp(storage);
    const auto & api = *d.m_api_p;
    if (d.m_cursor_surface) { destroy_proxy_opcode0(api, d.m_cursor_surface); d.m_cursor_surface = nullptr; }
    if (d.m_cursor_theme and api.m_has_cursor) { api.cursor_theme_destroy(d.m_cursor_theme); d.m_cursor_theme = nullptr; }
    if (d.m_pointer) {
        if (api.proxy_get_version(as_proxy(d.m_pointer)) >= 3u) {
            (void)api.proxy_marshal_flags(as_proxy(d.m_pointer), 1u, nullptr, api.proxy_get_version(as_proxy(d.m_pointer)), k_wl_marshal_flag_destroy);
        } else { api.proxy_destroy(as_proxy(d.m_pointer)); }
        d.m_pointer = nullptr;
    }
    if (d.m_keyboard) {
        if (api.proxy_get_version(as_proxy(d.m_keyboard)) >= 3u) { destroy_proxy_opcode0(api, d.m_keyboard); }
        else { api.proxy_destroy(as_proxy(d.m_keyboard)); }
        d.m_keyboard = nullptr;
    }
    if (d.m_seat) {
        if (api.proxy_get_version(as_proxy(d.m_seat)) >= 5u) {
            (void)api.proxy_marshal_flags(as_proxy(d.m_seat), 3u, nullptr, api.proxy_get_version(as_proxy(d.m_seat)), k_wl_marshal_flag_destroy);
        } else { api.proxy_destroy(as_proxy(d.m_seat)); }
        d.m_seat = nullptr;
    }
    for (auto & entry : d.m_outputs) {
        if (entry.m_active and entry.m_output) {
            if (api.proxy_get_version(as_proxy(entry.m_output)) >= 3u) { destroy_proxy_opcode0(api, entry.m_output); }
            else { api.proxy_destroy(as_proxy(entry.m_output)); }
        }
        entry = {};
    }
    if (d.m_decoration_manager) { destroy_proxy_opcode0(api, d.m_decoration_manager); d.m_decoration_manager = nullptr; }
    if (d.m_pointer_constraints) { destroy_proxy_opcode0(api, d.m_pointer_constraints); d.m_pointer_constraints = nullptr; }
    if (d.m_relative_pointer_manager) { destroy_proxy_opcode0(api, d.m_relative_pointer_manager); d.m_relative_pointer_manager = nullptr; }
    if (d.m_xdg_wm_base) { destroy_proxy_opcode0(api, d.m_xdg_wm_base); d.m_xdg_wm_base = nullptr; }
    if (d.m_shm) { api.proxy_destroy(as_proxy(d.m_shm)); d.m_shm = nullptr; }
    if (d.m_compositor) { api.proxy_destroy(as_proxy(d.m_compositor)); d.m_compositor = nullptr; }
    if (d.m_registry) { api.proxy_destroy(as_proxy(d.m_registry)); d.m_registry = nullptr; }
    if (d.m_wl_display) { api.display_disconnect(d.m_wl_display); d.m_wl_display = nullptr; }
    d.m_wake_event_fd.close();
    d.~WaylandDisplayData();
}

std::expected<DisplayInfo, std::error_code> get_primary_display(const LinuxDisplayStorage & storage) noexcept
{
    const auto & d = as_disp(storage);
    const auto it = stdr::find_if(d.m_outputs, [](const auto & e) noexcept { return e.m_active; });
    return it != d.m_outputs.end() ? it->m_info : make_fallback_display_info();
}

std::size_t get_display_count(const LinuxDisplayStorage & storage) noexcept
{
    const auto & d = as_disp(storage);
    const auto count = static_cast<std::size_t>(stdr::count_if(d.m_outputs, [](const auto & e) noexcept { return e.m_active; }));
    return count > 0u ? count : 1u;
}

std::expected<DisplayInfo, std::error_code> get_display(const LinuxDisplayStorage & storage, std::size_t index) noexcept
{
    const auto & d = as_disp(storage);
    std::size_t seen = 0u;
    for (const auto & e : d.m_outputs) {
        if (not e.m_active) { continue; }
        if (seen == index) { return e.m_info; }
        ++seen;
    }
    if (seen == 0u and index == 0u) { return make_fallback_display_info(); }
    return std::unexpected(make_error_code(errc::invalid_argument));
}

std::span<DisplayInfo> query_displays(const LinuxDisplayStorage & storage, std::span<DisplayInfo> out) noexcept
{
    const auto & d = as_disp(storage);
    std::size_t written = 0u;
    for (const auto & e : d.m_outputs) {
        if (not e.m_active) { continue; }
        if (written < out.size()) { out[written++] = e.m_info; }
    }
    if (written == 0u and not out.empty()) {
        out[0] = make_fallback_display_info();
        written = 1u;
    }
    return out.first(written);
}

StepReport pump_events(LinuxDisplayStorage & storage, DisplayHost host, std::size_t) noexcept
{
    auto & d = as_disp(storage);
    if (not d.m_wl_display or d.m_api_p->display_get_error(d.m_wl_display) != 0) {
        return StepReport::make_from_error_code(make_error_code(errc::platform_init_failed));
    }
    flush_display(d);
    std::uint64_t total = 0u;

    int dispatched = d.m_api_p->display_dispatch_pending(d.m_wl_display);
    if (dispatched < 0) { return StepReport::make_from_error_code(make_error_code(errc::platform_init_failed)); }
    total += static_cast<std::uint64_t>(dispatched);

    if (d.m_api_p->display_prepare_read(d.m_wl_display) == 0) {
        pollfd pfd {.fd = d.m_api_p->display_get_fd(d.m_wl_display), .events = POLLIN, .revents = 0};
        if (::poll(&pfd, 1u, 0) > 0 and (pfd.revents & POLLIN)) {
            if (d.m_api_p->display_read_events(d.m_wl_display) < 0) {
                return StepReport::make_from_error_code(make_error_code(errc::platform_init_failed));
            }
            dispatched = d.m_api_p->display_dispatch_pending(d.m_wl_display);
            if (dispatched < 0) { return StepReport::make_from_error_code(make_error_code(errc::platform_init_failed)); }
            total += static_cast<std::uint64_t>(dispatched);
        } else {
            d.m_api_p->display_cancel_read(d.m_wl_display);
        }
    } else {
        dispatched = d.m_api_p->display_dispatch_pending(d.m_wl_display);
        if (dispatched < 0) { return StepReport::make_from_error_code(make_error_code(errc::platform_init_failed)); }
        total += static_cast<std::uint64_t>(dispatched);
    }

    total += pump_key_repeat(d);
    if (host.consumeWakeFlag()) { d.m_wake_event_fd.drain(); }
    flush_display(d);
    return total > 0u ? StepReport::make_from_succeeded(total) : StepReport::make_from_idle();
}

StepReport drive_one(LinuxDisplayStorage & storage, DisplayHost host) noexcept
{
    return pump_events(storage, host, 1u);
}

std::error_code wait_until(LinuxDisplayStorage & storage, DisplayHost host, clock_t::time_point deadline) noexcept
{
    auto & d = as_disp(storage);
    if (not d.m_wl_display or d.m_api_p->display_get_error(d.m_wl_display) != 0) { return make_error_code(errc::platform_init_failed); }
    if (host.consumeWakeFlag()) { d.m_wake_event_fd.drain(); return {}; }
    if (d.m_has_repeat and d.m_repeat_next_time < deadline) { deadline = d.m_repeat_next_time; }

    // Non-zero means events are already queued in libwayland's client queue; return immediately.
    if (d.m_api_p->display_prepare_read(d.m_wl_display) != 0) { return {}; }
    flush_display(d);

    std::array<pollfd, 2> fds {{
        {.fd = d.m_api_p->display_get_fd(d.m_wl_display), .events = POLLIN, .revents = 0},
        {.fd = d.m_wake_event_fd.getFd(), .events = POLLIN, .revents = 0},
    }};
    const int timeout_ms = compute_poll_timeout_ms(deadline);
    int ret = 0;
    do { ret = ::poll(fds.data(), fds.size(), timeout_ms); } while (ret < 0 and errno == EINTR);
    if (ret > 0 and (fds[0].revents & POLLIN)) {
        if (d.m_api_p->display_read_events(d.m_wl_display) < 0) { return make_error_code(errc::platform_init_failed); }
    } else {
        d.m_api_p->display_cancel_read(d.m_wl_display);
    }
    if (ret > 0 and (fds[1].revents & POLLIN)) {
        d.m_wake_event_fd.drain();
        (void)host.consumeWakeFlag();
    }
    if (ret < 0) { return make_error_code(errc::platform_init_failed); }
    return {};
}

bool has_pending_os_events(const LinuxDisplayStorage & storage) noexcept
{
    const auto & d = as_disp(storage);
    if (not d.m_wl_display) { return false; }
    if (d.m_has_repeat and clock_t::now() >= d.m_repeat_next_time) { return true; }
    pollfd pfd {.fd = d.m_api_p->display_get_fd(d.m_wl_display), .events = POLLIN, .revents = 0};
    return ::poll(&pfd, 1u, 0) > 0;
}

void wake(LinuxDisplayStorage & storage) noexcept
{
    as_disp(storage).m_wake_event_fd.signal();
}

std::error_code window_create(
    LinuxDisplayStorage & display, PlatformWindowStorage & win_storage, DisplayHost host,
    std::uint32_t slot_index, WindowId id, const WindowOptions & options,
    win::platform::WaylandWindowHandle & out_handle, WindowStateSnapshot & out_initial_state) noexcept
{
    auto & d = as_disp(display);
    if (not d.m_wl_display or not d.m_compositor or not d.m_xdg_wm_base) { return make_error_code(errc::platform_init_failed); }

    const DisplayInfo primary = get_primary_display(display).value_or(make_fallback_display_info());
    const LogicalSize logical_size = resolve_initial_logical_size(options, primary);
    const float scale = primary.m_scale.m_x > 0.0f ? primary.m_scale.m_x : 1.0f;
    const PixelSize pixel_size {scale_logical_to_pixel(logical_size.m_width, scale), scale_logical_to_pixel(logical_size.m_height, scale)};

    auto * surface = reinterpret_cast<wl_surface *>(d.m_api_p->proxy_marshal_flags(
        as_proxy(d.m_compositor), 0u, d.m_api_p->iface_surface, d.m_compositor_version, 0u, nullptr));
    if (not surface) { return make_error_code(errc::window_creation_failed); }

    auto * xdg_surf = reinterpret_cast<xdg_surface *>(d.m_api_p->proxy_marshal_flags(
        as_proxy(d.m_xdg_wm_base), 2u, d.m_api_p->iface_xdg_surface,
        d.m_api_p->proxy_get_version(as_proxy(d.m_xdg_wm_base)), 0u, nullptr, surface));
    if (not xdg_surf) {
        destroy_proxy_opcode0(*d.m_api_p, surface);
        return make_error_code(errc::window_creation_failed);
    }

    auto * toplevel = reinterpret_cast<xdg_toplevel *>(d.m_api_p->proxy_marshal_flags(
        as_proxy(xdg_surf), 1u, d.m_api_p->iface_xdg_toplevel,
        d.m_api_p->proxy_get_version(as_proxy(xdg_surf)), 0u, nullptr));
    if (not toplevel) {
        destroy_proxy_opcode0(*d.m_api_p, xdg_surf);
        destroy_proxy_opcode0(*d.m_api_p, surface);
        return make_error_code(errc::window_creation_failed);
    }

    auto * win = ::new (win_storage.m_bytes) WaylandWindowData {};
    win->m_display_p = &d;
    win->m_surface = surface;
    win->m_xdg_surface = xdg_surf;
    win->m_xdg_toplevel = toplevel;
    win->m_host = host;
    win->m_slot_index = slot_index;
    win->m_id = id;
    win->m_min_size = options.getMinSize().value_or(LogicalSize {});
    win->m_max_size = options.getMaxSize().value_or(LogicalSize {});
    win->m_resizable = has_flags(options.getFlags(), WindowFlags::eResizable);
    win->m_borderless = has_flags(options.getFlags(), WindowFlags::eBorderless);

    const bool hidden = has_flags(options.getFlags(), WindowFlags::eHidden);
    const bool fullscreen = has_flags(options.getFlags(), WindowFlags::eFullscreen);
    const bool maximized = has_flags(options.getFlags(), WindowFlags::eMaximized);
    win->m_state = WindowStateSnapshot {
        .m_pixel_size = pixel_size,
        .m_logical_size = logical_size,
        .m_position = {0, 0},
        .m_scale = {scale, scale},
        .m_resize_epoch = 1u,
        .m_cursor_mode = options.getCursorMode(),
        .m_visible = not hidden,
        .m_focused = false,
        .m_minimized = has_flags(options.getFlags(), WindowFlags::eMinimized),
        .m_maximized = maximized,
        .m_fullscreen = fullscreen,
        .m_close_requested = false,
    };

    add_listener(*d.m_api_p, surface, k_surface_listener, win);
    add_listener(*d.m_api_p, xdg_surf, k_xdg_surface_listener, win);
    add_listener(*d.m_api_p, toplevel, k_xdg_toplevel_listener, win);

    (void)window_set_title(display, win_storage, options.getTitle());
    {
        const std::string_view app_id = options.getPlatformOptions().getAppId().empty() ? config::k_default_app_id : options.getPlatformOptions().getAppId();
        const auto ver = d.m_api_p->proxy_get_version(as_proxy(toplevel));
        if (app_id.size() < 256u) {
            std::array<char, 256> app_buf {};
            std::memcpy(app_buf.data(), app_id.data(), app_id.size());
            (void)d.m_api_p->proxy_marshal_flags(as_proxy(toplevel), 3u, nullptr, ver, 0u, app_buf.data());
        } else {
            std::string tmp {app_id};
            (void)d.m_api_p->proxy_marshal_flags(as_proxy(toplevel), 3u, nullptr, ver, 0u, tmp.c_str());
        }
    }
    apply_min_max_sizes(d, *win);

    if (d.m_decoration_manager) {
        win->m_decoration = reinterpret_cast<zxdg_toplevel_decoration_v1 *>(d.m_api_p->proxy_marshal_flags(
            as_proxy(d.m_decoration_manager), 1u, d.m_api_p->iface_toplevel_decoration, 1u, 0u, nullptr, toplevel));
        if (win->m_decoration) {
            add_listener(*d.m_api_p, win->m_decoration, k_decoration_listener, win);
            const std::uint32_t deco_mode = win->m_borderless ? k_zxdg_decoration_mode_client_side : k_zxdg_decoration_mode_server_side;
            (void)d.m_api_p->proxy_marshal_flags(as_proxy(win->m_decoration), 2u, nullptr, 1u, 0u, deco_mode);
        }
    }

    if (fullscreen) {
        (void)d.m_api_p->proxy_marshal_flags(as_proxy(toplevel), 11u, nullptr, d.m_api_p->proxy_get_version(as_proxy(toplevel)), 0u, nullptr);
    } else if (maximized) {
        (void)d.m_api_p->proxy_marshal_flags(as_proxy(toplevel), 9u, nullptr, d.m_api_p->proxy_get_version(as_proxy(toplevel)), 0u);
    }

    wl_surface_set_buffer_scale(*d.m_api_p, surface, static_cast<std::int32_t>(scale));
    wl_surface_commit(*d.m_api_p, surface);
    (void)d.m_api_p->display_roundtrip(d.m_wl_display);

    out_handle = win::platform::WaylandWindowHandle {.m_display = d.m_wl_display, .m_surface = surface};
    out_initial_state = win->m_state;
    return {};
}

void window_destroy(LinuxDisplayStorage & display, PlatformWindowStorage & win_storage, DisplayHost) noexcept
{
    auto & d = as_disp(display);
    auto & win = as_win(win_storage);
    if (d.m_keyboard_window_id == win.m_id) { d.m_keyboard_window_id = WindowId::eInvalid; d.m_has_repeat = false; }
    if (d.m_pointer_window_id == win.m_id) { d.m_pointer_window_id = WindowId::eInvalid; }
    destroy_pointer_constraints(d, win);
    if (win.m_decoration) { destroy_proxy_opcode0(*d.m_api_p, win.m_decoration); win.m_decoration = nullptr; }
    if (win.m_xdg_toplevel) { destroy_proxy_opcode0(*d.m_api_p, win.m_xdg_toplevel); win.m_xdg_toplevel = nullptr; }
    if (win.m_xdg_surface) { destroy_proxy_opcode0(*d.m_api_p, win.m_xdg_surface); win.m_xdg_surface = nullptr; }
    if (win.m_surface) { destroy_proxy_opcode0(*d.m_api_p, win.m_surface); win.m_surface = nullptr; }
    flush_display(d);
    win.~WaylandWindowData();
}

std::error_code window_show(LinuxDisplayStorage & display, PlatformWindowStorage & win_storage) noexcept
{
    auto & d = as_disp(display);
    auto & win = as_win(win_storage);
    if (not win.m_surface) { return make_error_code(errc::window_not_created); }
    win.m_state.m_visible = true;
    publish_state(win);
    wl_surface_commit(*d.m_api_p, win.m_surface);
    flush_display(d);
    return {};
}

std::error_code window_hide(LinuxDisplayStorage & display, PlatformWindowStorage & win_storage) noexcept
{
    auto & d = as_disp(display);
    auto & win = as_win(win_storage);
    if (not win.m_surface) { return make_error_code(errc::window_not_created); }
    wl_surface_attach_null(*d.m_api_p, win.m_surface);
    wl_surface_commit(*d.m_api_p, win.m_surface);
    flush_display(d);
    win.m_state.m_visible = false;
    publish_state(win);
    sync_cursor_capture(d, win);
    return {};
}

std::error_code window_focus(LinuxDisplayStorage &, PlatformWindowStorage & win_storage) noexcept
{
    // Wayland intentionally disallows arbitrary client-initiated focus stealing without an activation token.
    auto & win = as_win(win_storage);
    return win.m_surface ? std::error_code {} : make_error_code(errc::window_not_created);
}

std::error_code window_set_title(LinuxDisplayStorage & display, PlatformWindowStorage & win_storage, std::string_view utf8_title) noexcept
{
    auto & d = as_disp(display);
    auto & win = as_win(win_storage);
    if (not win.m_xdg_toplevel) { return make_error_code(errc::window_not_created); }
    const auto ver = d.m_api_p->proxy_get_version(as_proxy(win.m_xdg_toplevel));
    if (utf8_title.size() < 512u) {
        std::array<char, 512> buf {};
        if (not utf8_title.empty()) { std::memcpy(buf.data(), utf8_title.data(), utf8_title.size()); }
        (void)d.m_api_p->proxy_marshal_flags(as_proxy(win.m_xdg_toplevel), 2u, nullptr, ver, 0u, buf.data());
    } else {
        std::string tmp {utf8_title};
        (void)d.m_api_p->proxy_marshal_flags(as_proxy(win.m_xdg_toplevel), 2u, nullptr, ver, 0u, tmp.c_str());
    }
    flush_display(d);
    return {};
}

std::error_code window_set_logical_size(LinuxDisplayStorage & display, PlatformWindowStorage & win_storage, LogicalSize size) noexcept
{
    auto & d = as_disp(display);
    auto & win = as_win(win_storage);
    if (not win.m_xdg_surface) { return make_error_code(errc::window_not_created); }
    const PixelSize px {scale_logical_to_pixel(size.m_width, win.m_state.m_scale.m_x), scale_logical_to_pixel(size.m_height, win.m_state.m_scale.m_y)};
    const bool changed = (size != win.m_state.m_logical_size) or (px != win.m_state.m_pixel_size);
    win.m_state.m_logical_size = size;
    win.m_state.m_pixel_size = px;
    if (changed) { ++win.m_state.m_resize_epoch; }
    apply_min_max_sizes(d, win);
    (void)d.m_api_p->proxy_marshal_flags(
        as_proxy(win.m_xdg_surface), 3u, nullptr, d.m_api_p->proxy_get_version(as_proxy(win.m_xdg_surface)), 0u,
        std::int32_t {0}, std::int32_t {0}, static_cast<std::int32_t>(size.m_width), static_cast<std::int32_t>(size.m_height));
    wl_surface_commit(*d.m_api_p, win.m_surface);
    flush_display(d);
    publish_state(win);
    if (changed) {
        const ResizeEvent rev {.m_pixel_size = px, .m_logical_size = size, .m_epoch = win.m_state.m_resize_epoch};
        emit_event(win, rev);
        win.m_host.notifyLiveResize(win.m_id, rev);
    }
    return {};
}

std::error_code window_set_position(LinuxDisplayStorage &, PlatformWindowStorage & win_storage, Position) noexcept
{
    // Wayland protocol does not expose global window positioning to clients.
    auto & win = as_win(win_storage);
    return win.m_surface ? std::error_code {} : make_error_code(errc::window_not_created);
}

std::error_code window_set_mode(LinuxDisplayStorage & display, PlatformWindowStorage & win_storage, WindowMode mode) noexcept
{
    auto & d = as_disp(display);
    auto & win = as_win(win_storage);
    if (not win.m_xdg_toplevel) { return make_error_code(errc::window_not_created); }
    const bool want_fs = (mode == WindowMode::eBorderlessFullscreen);
    if (want_fs == win.m_state.m_fullscreen) { return {}; }
    const auto ver = d.m_api_p->proxy_get_version(as_proxy(win.m_xdg_toplevel));
    if (want_fs) {
        (void)d.m_api_p->proxy_marshal_flags(as_proxy(win.m_xdg_toplevel), 11u, nullptr, ver, 0u, nullptr);
    } else {
        (void)d.m_api_p->proxy_marshal_flags(as_proxy(win.m_xdg_toplevel), 12u, nullptr, ver, 0u);
    }
    flush_display(d);
    win.m_state.m_fullscreen = want_fs;
    publish_state(win);
    return {};
}

std::error_code window_set_resizable(LinuxDisplayStorage & display, PlatformWindowStorage & win_storage, bool resizable) noexcept
{
    auto & d = as_disp(display);
    auto & win = as_win(win_storage);
    if (not win.m_xdg_toplevel) { return make_error_code(errc::window_not_created); }
    win.m_resizable = resizable;
    apply_min_max_sizes(d, win);
    wl_surface_commit(*d.m_api_p, win.m_surface);
    flush_display(d);
    return {};
}

std::error_code window_set_borderless(LinuxDisplayStorage & display, PlatformWindowStorage & win_storage, bool borderless) noexcept
{
    auto & d = as_disp(display);
    auto & win = as_win(win_storage);
    if (not win.m_xdg_toplevel) { return make_error_code(errc::window_not_created); }
    win.m_borderless = borderless;
    if (win.m_decoration) {
        const std::uint32_t mode = borderless ? k_zxdg_decoration_mode_client_side : k_zxdg_decoration_mode_server_side;
        (void)d.m_api_p->proxy_marshal_flags(as_proxy(win.m_decoration), 2u, nullptr, 1u, 0u, mode);
        wl_surface_commit(*d.m_api_p, win.m_surface);
        flush_display(d);
    }
    return {};
}

std::error_code window_set_cursor_mode(LinuxDisplayStorage & display, PlatformWindowStorage & win_storage, CursorMode mode) noexcept
{
    auto & d = as_disp(display);
    auto & win = as_win(win_storage);
    if (not win.m_surface) { return make_error_code(errc::window_not_created); }
    if (win.m_state.m_cursor_mode == mode) { return {}; }
    win.m_state.m_cursor_mode = mode;
    publish_state(win);
    sync_cursor_capture(d, win);
    flush_display(d);
    emit_event(win, CursorModeChangedEvent {.m_mode = mode});
    return {};
}

} // namespace lcf::win::details::platform::linux_wayland

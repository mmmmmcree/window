#include "platform/linux/wayland_backend.h"

#include "platform/linux/linux_keycodes.h"
#include "platform/linux/wayland_abi.h"

#include <window/error.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <memory>
#include <new>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>

#include <cerrno>
#include <linux/input-event-codes.h>
#include <poll.h>
#include <unistd.h>

namespace lcf::win::details::platform::linux_wayland {

namespace stdr = std::ranges;
namespace stdv = std::views;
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
    MonitorInfo m_info {};
    bool m_active = false;
};

struct WaylandDisplayData
{
    explicit WaylandDisplayData(DisplayHost host) noexcept : m_host(host) {}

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
    libdecor * m_libdecor = nullptr;
    wl_cursor_theme * m_cursor_theme = nullptr;
    wl_surface * m_cursor_surface = nullptr;
    wl_cursor * m_default_cursor = nullptr;

    DisplayHost m_host;
    WakeEventFd m_wake_event_fd {};
    std::uint32_t m_compositor_version = 1u;

    std::array<WaylandOutputEntry, k_max_outputs> m_outputs {};

    WindowSlotIndex m_keyboard_slot_index {};
    WindowId m_keyboard_window_id = WindowId::Invalid;
    WindowSlotIndex m_pointer_slot_index {};
    WindowId m_pointer_window_id = WindowId::Invalid;
    std::uint32_t m_pointer_enter_serial = 0u;
    EKeyModifierFlags m_modifiers = EKeyModifierFlags::None;

    bool m_has_scroll = false;
    float m_scroll_dx = 0.0f;
    float m_scroll_dy = 0.0f;
    EScrollMode m_scroll_mode = EScrollMode::Pixels;

    std::int32_t m_repeat_rate = 25;
    std::int32_t m_repeat_delay_ms = 600;
    bool m_has_repeat = false;
    std::uint32_t m_repeat_scancode = 0u;
    EKeyCode m_repeat_key = EKeyCode::Unknown;
    clock_t::time_point m_repeat_next_time {};
};

struct WaylandWindowData
{
    explicit WaylandWindowData(DisplayHost host) noexcept : m_host(host) {}

    WaylandDisplayData * m_display_p = nullptr;
    wl_surface * m_surface = nullptr;
    xdg_surface * m_xdg_surface = nullptr;
    xdg_toplevel * m_xdg_toplevel = nullptr;
    zxdg_toplevel_decoration_v1 * m_decoration = nullptr;
    libdecor_frame * m_decor_frame = nullptr;
    zwp_locked_pointer_v1 * m_locked_pointer = nullptr;
    zwp_confined_pointer_v1 * m_confined_pointer = nullptr;
    zwp_relative_pointer_v1 * m_relative_pointer = nullptr;
    wl_callback * m_mode_sync_callback = nullptr;

    DisplayHost m_host;
    WindowSlotIndex m_slot_index {};
    WindowId m_id = WindowId::Invalid;
    WindowStateSnapshot m_state {};
    LogicalSize m_min_size {};
    LogicalSize m_max_size {};
    LogicalSize m_floating_size {};
    std::array<wl_output *, k_max_win_outputs> m_entered_outputs {};

    EMouseButtonFlags m_mouse_buttons = EMouseButtonFlags::None;
    float m_last_mouse_x = 0.0f;
    float m_last_mouse_y = 0.0f;
    bool m_has_last_mouse = false;
    bool m_resizable = true;
    bool m_borderless = false;
    bool m_configured = false;
    bool m_was_floating = true;

    std::int32_t m_pending_width = 0;
    std::int32_t m_pending_height = 0;
    bool m_pending_maximized = false;
    bool m_pending_fullscreen = false;
    bool m_pending_resizing = false;
    bool m_pending_activated = false;
};

static_assert(sizeof(WaylandDisplayData) <= linux_detail::k_linux_backend_storage_bytes);
static_assert(alignof(WaylandDisplayData) <= alignof(LinuxDisplayStorage));
static_assert(sizeof(WaylandWindowData) <= sizeof(PlatformWindowStorage));
static_assert(alignof(WaylandWindowData) <= alignof(PlatformWindowStorage));

WaylandDisplayData & as_disp(LinuxDisplayStorage & storage) noexcept { return *std::launder(reinterpret_cast<WaylandDisplayData *>(storage.m_backend_storage)); }
const WaylandDisplayData & as_disp(const LinuxDisplayStorage & storage) noexcept { return *std::launder(reinterpret_cast<const WaylandDisplayData *>(storage.m_backend_storage)); }
WaylandWindowData & as_win(PlatformWindowStorage & storage) noexcept { return *std::launder(reinterpret_cast<WaylandWindowData *>(storage.m_bytes)); }

template <typename Proxy>
wl_proxy * as_proxy(Proxy * proxy_p) noexcept { return reinterpret_cast<wl_proxy *>(proxy_p); }

template <typename Listener>
void add_listener(const WaylandApi & api, void * proxy, const Listener & listener, void * data) noexcept
{
    api.proxy_add_listener(
        reinterpret_cast<wl_proxy *>(proxy),
        reinterpret_cast<void (**)(void)>(const_cast<Listener *>(&listener)),
        data);
}

template <typename Proxy>
void destroy_proxy_opcode0(const WaylandApi & api, Proxy * & proxy) noexcept
{
    if (not proxy) { return; }
    auto * proxy_p = as_proxy(proxy);
    (void)api.proxy_marshal_flags(proxy_p, 0u, nullptr, api.proxy_get_version(proxy_p), k_wl_marshal_flag_destroy);
    proxy = nullptr;
}

template <typename Proxy>
void destroy_versioned_proxy(const WaylandApi & api, Proxy * & proxy, std::uint32_t min_ver, std::uint32_t opcode = 0u) noexcept
{
    if (not proxy) { return; }
    auto * proxy_p = as_proxy(proxy);
    if (const auto version = api.proxy_get_version(proxy_p); version >= min_ver) {
        (void)api.proxy_marshal_flags(proxy_p, opcode, nullptr, version, k_wl_marshal_flag_destroy);
    } else {
        api.proxy_destroy(proxy_p);
    }
    proxy = nullptr;
}

WaylandWindowData * find_window_by_slot(WaylandDisplayData & display, WindowSlotIndex slot, WindowId id) noexcept
{
    auto * storage = display.m_host.findLiveWindowStorage(slot, id);
    if (not storage) { return nullptr; }
    return &as_win(*storage);
}

WaylandWindowData * find_window_by_surface(WaylandDisplayData & display, wl_surface * surface) noexcept
{
    if (not surface) { return nullptr; }
    for (const WindowSlotIndex slot_idx : display.m_host.slotIndices()) {
        if (auto * storage = display.m_host.getActiveWindowStorage(slot_idx); storage and as_win(*storage).m_surface == surface) {
            return &as_win(*storage);
        }
    }
    return nullptr;
}

void publish_state(WaylandWindowData & win) noexcept
{
    win.m_host.storeWindowState(win.m_slot_index, win.m_state);
}

void emit_event(WaylandWindowData & win, EventPayload payload) noexcept
{
    win.m_host.pushEvent(Event {.m_window_id = win.m_id, .m_payload = payload});
}

void wl_surface_commit(const WaylandApi & api, wl_surface & surface) noexcept
{
    (void)api.proxy_marshal_flags(as_proxy(&surface), 6u, nullptr, api.proxy_get_version(as_proxy(&surface)), 0u);
}

void wl_surface_attach_null(const WaylandApi & api, wl_surface & surface) noexcept
{
    (void)api.proxy_marshal_flags(as_proxy(&surface), 1u, nullptr, api.proxy_get_version(as_proxy(&surface)), 0u, nullptr, std::int32_t {0}, std::int32_t {0});
}

void wl_surface_set_buffer_scale(const WaylandApi & api, wl_surface & surface, std::int32_t scale) noexcept
{
    const auto version = api.proxy_get_version(as_proxy(&surface));
    if (version >= 3u) {
        (void)api.proxy_marshal_flags(as_proxy(&surface), 8u, nullptr, version, 0u, scale);
    }
}

void update_pointer_cursor(WaylandDisplayData & display, const WaylandWindowData & win) noexcept
{
    if (not display.m_pointer or display.m_pointer_enter_serial == 0u) { return; }
    const bool hide = win.m_state.m_cursor_mode == ECursorMode::Hidden or win.m_state.m_cursor_mode == ECursorMode::Locked;
    if (hide) {
        (void)display.m_api_p->proxy_marshal_flags(as_proxy(display.m_pointer), 0u, nullptr, display.m_api_p->proxy_get_version(as_proxy(display.m_pointer)), 0u, display.m_pointer_enter_serial, nullptr, std::int32_t {0}, std::int32_t {0});
        return;
    }
    if (not display.m_api_p->m_has_cursor or not display.m_default_cursor or display.m_default_cursor->image_count == 0u or not display.m_cursor_surface) { return; }
    auto * cursor_image_p = display.m_default_cursor->images[0];
    auto * cursor_buffer_p = display.m_api_p->cursor_image_get_buffer(cursor_image_p);
    if (not cursor_buffer_p) { return; }
    (void)display.m_api_p->proxy_marshal_flags(as_proxy(display.m_pointer), 0u, nullptr, display.m_api_p->proxy_get_version(as_proxy(display.m_pointer)), 0u, display.m_pointer_enter_serial, display.m_cursor_surface, static_cast<std::int32_t>(cursor_image_p->hotspot_x), static_cast<std::int32_t>(cursor_image_p->hotspot_y));
    (void)display.m_api_p->proxy_marshal_flags(as_proxy(display.m_cursor_surface), 1u, nullptr, display.m_api_p->proxy_get_version(as_proxy(display.m_cursor_surface)), 0u, cursor_buffer_p, std::int32_t {0}, std::int32_t {0});
    (void)display.m_api_p->proxy_marshal_flags(as_proxy(display.m_cursor_surface), 2u, nullptr, display.m_api_p->proxy_get_version(as_proxy(display.m_cursor_surface)), 0u, std::int32_t {0}, std::int32_t {0}, static_cast<std::int32_t>(cursor_image_p->width), static_cast<std::int32_t>(cursor_image_p->height));
    wl_surface_commit(*display.m_api_p, *display.m_cursor_surface);
}

void on_rel_motion(void * data, zwp_relative_pointer_v1 *, std::uint32_t, std::uint32_t, wl_fixed_t, wl_fixed_t, wl_fixed_t dx_unaccel, wl_fixed_t dy_unaccel) noexcept
{
    auto & win = *static_cast<WaylandWindowData *>(data);
    if (win.m_state.m_cursor_mode != ECursorMode::Locked) { return; }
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

void destroy_pointer_constraints(WaylandDisplayData & display, WaylandWindowData & win) noexcept
{
    destroy_proxy_opcode0(*display.m_api_p, win.m_relative_pointer);
    destroy_proxy_opcode0(*display.m_api_p, win.m_locked_pointer);
    destroy_proxy_opcode0(*display.m_api_p, win.m_confined_pointer);
}

void sync_cursor_capture(WaylandDisplayData & display, WaylandWindowData & win) noexcept
{
    destroy_pointer_constraints(display, win);
    if (display.m_pointer_window_id == win.m_id) { update_pointer_cursor(display, win); }
    const bool active = win.m_state.m_focused and display.m_pointer;
    if (not active) { return; }
    if (win.m_state.m_cursor_mode == ECursorMode::Locked) {
        if (display.m_pointer_constraints) {
            win.m_locked_pointer = reinterpret_cast<zwp_locked_pointer_v1 *>(display.m_api_p->proxy_marshal_flags(
                as_proxy(display.m_pointer_constraints), 1u, display.m_api_p->iface_locked_pointer,
                display.m_api_p->proxy_get_version(as_proxy(display.m_pointer_constraints)), 0u,
                nullptr, win.m_surface, display.m_pointer, nullptr, k_zwp_pointer_constraints_lifetime_persistent));
            if (win.m_locked_pointer) { add_listener(*display.m_api_p, win.m_locked_pointer, k_locked_ptr_listener, &win); }
        }
        if (display.m_relative_pointer_manager) {
            win.m_relative_pointer = reinterpret_cast<zwp_relative_pointer_v1 *>(display.m_api_p->proxy_marshal_flags(
                as_proxy(display.m_relative_pointer_manager), 1u, display.m_api_p->iface_rel_pointer,
                display.m_api_p->proxy_get_version(as_proxy(display.m_relative_pointer_manager)), 0u, nullptr, display.m_pointer));
            if (win.m_relative_pointer) { add_listener(*display.m_api_p, win.m_relative_pointer, k_rel_ptr_listener, &win); }
        }
    } else if (win.m_state.m_cursor_mode == ECursorMode::Confined and display.m_pointer_constraints) {
        win.m_confined_pointer = reinterpret_cast<zwp_confined_pointer_v1 *>(display.m_api_p->proxy_marshal_flags(
            as_proxy(display.m_pointer_constraints), 2u, display.m_api_p->iface_confined_pointer,
            display.m_api_p->proxy_get_version(as_proxy(display.m_pointer_constraints)), 0u,
            nullptr, win.m_surface, display.m_pointer, nullptr, k_zwp_pointer_constraints_lifetime_persistent));
        if (win.m_confined_pointer) { add_listener(*display.m_api_p, win.m_confined_pointer, k_confined_ptr_listener, &win); }
    }
}

void refresh_window_scale(WaylandWindowData & win) noexcept
{
    auto & display = *win.m_display_p;
    std::int32_t max_scale = 1;
    for (wl_output * output_p : win.m_entered_outputs) {
        if (not output_p) { continue; }
        const auto it = stdr::find_if(display.m_outputs, [&](const auto & entry) noexcept { return entry.m_active and entry.m_output == output_p; });
        if (it != display.m_outputs.end()) {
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
    wl_surface_set_buffer_scale(*display.m_api_p, *win.m_surface, max_scale);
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
    if (not (flags & k_wl_output_mode_current) or width <= 0 or height <= 0) { return; }
    auto & entry = *static_cast<WaylandOutputEntry *>(data);
    entry.m_info.m_pixel_size = {static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)};
    entry.m_info.m_work_size = entry.m_info.m_pixel_size;
    if (refresh_mhz > 0) { entry.m_info.m_refresh_rate_hz = static_cast<float>(refresh_mhz) / 1000.0f; }
}

void on_output_done(void *, wl_output *) noexcept {}

void on_output_scale(void * data, wl_output *, std::int32_t factor) noexcept
{
    auto & entry = *static_cast<WaylandOutputEntry *>(data);
    const float scale = static_cast<float>(std::max<std::int32_t>(1, factor));
    entry.m_info.m_scale = {scale, scale};
}

const wl_output_listener k_output_listener {on_output_geometry, on_output_mode, on_output_done, on_output_scale};

void on_pointer_enter(void * data, wl_pointer *, std::uint32_t serial, wl_surface * surface, wl_fixed_t sx, wl_fixed_t sy) noexcept
{
    auto & display = *static_cast<WaylandDisplayData *>(data);
    display.m_pointer_enter_serial = serial;
    auto * win = find_window_by_surface(display, surface);
    if (not win) { display.m_pointer_window_id = WindowId::Invalid; return; }
    display.m_pointer_slot_index = win->m_slot_index;
    display.m_pointer_window_id = win->m_id;
    win->m_last_mouse_x = wl_fixed_to_float(sx);
    win->m_last_mouse_y = wl_fixed_to_float(sy);
    win->m_has_last_mouse = true;
    update_pointer_cursor(display, *win);
    emit_event(*win, CursorEnterEvent {});
}

void on_pointer_leave(void * data, wl_pointer *, std::uint32_t, wl_surface * surface) noexcept
{
    auto & display = *static_cast<WaylandDisplayData *>(data);
    if (auto * win = find_window_by_surface(display, surface)) {
        win->m_has_last_mouse = false;
        if (display.m_pointer_window_id == win->m_id) { display.m_pointer_window_id = WindowId::Invalid; }
        emit_event(*win, CursorLeaveEvent {});
    }
}

void on_pointer_motion(void * data, wl_pointer *, std::uint32_t, wl_fixed_t sx, wl_fixed_t sy) noexcept
{
    auto & display = *static_cast<WaylandDisplayData *>(data);
    auto * win = find_window_by_slot(display, display.m_pointer_slot_index, display.m_pointer_window_id);
    if (not win or (win->m_state.m_cursor_mode == ECursorMode::Locked and win->m_relative_pointer)) { return; }
    const float x = wl_fixed_to_float(sx);
    const float y = wl_fixed_to_float(sy);
    float dx = 0.0f;
    float dy = 0.0f;
    if (win->m_has_last_mouse) { dx = x - win->m_last_mouse_x; dy = y - win->m_last_mouse_y; }
    win->m_last_mouse_x = x;
    win->m_last_mouse_y = y;
    win->m_has_last_mouse = true;
    emit_event(*win, CursorMoveEvent {.m_x = x, .m_y = y, .m_delta_x = dx, .m_delta_y = dy, .m_buttons = win->m_mouse_buttons});
}

void on_pointer_button(void * data, wl_pointer *, std::uint32_t, std::uint32_t, std::uint32_t button, std::uint32_t state) noexcept
{
    auto & display = *static_cast<WaylandDisplayData *>(data);
    auto * win = find_window_by_slot(display, display.m_pointer_slot_index, display.m_pointer_window_id);
    if (not win) { return; }
    EMouseButton btn = EMouseButton::Left;
    switch (button) {
        case BTN_LEFT: { btn = EMouseButton::Left; } break;
        case BTN_RIGHT: { btn = EMouseButton::Right; } break;
        case BTN_MIDDLE: { btn = EMouseButton::Middle; } break;
        case BTN_SIDE: { btn = EMouseButton::X1; } break;
        case BTN_EXTRA: { btn = EMouseButton::X2; } break;
        default: { return; }
    }
    const bool pressed = (state != 0u);
    const EMouseButtonFlags bit = to_mouse_button_flag(btn);
    if (pressed) { win->m_mouse_buttons |= bit; }
    else { win->m_mouse_buttons &= ~bit; }
    if (pressed) {
        emit_event(*win, MouseButtonPressedEvent {.m_x = win->m_last_mouse_x, .m_y = win->m_last_mouse_y, .m_modifiers = display.m_modifiers, .m_button = btn, .m_buttons = win->m_mouse_buttons});
    } else {
        emit_event(*win, MouseButtonReleasedEvent {.m_x = win->m_last_mouse_x, .m_y = win->m_last_mouse_y, .m_modifiers = display.m_modifiers, .m_button = btn, .m_buttons = win->m_mouse_buttons});
    }
}

void on_pointer_axis(void * data, wl_pointer *, std::uint32_t, std::uint32_t axis, wl_fixed_t value) noexcept
{
    auto & display = *static_cast<WaylandDisplayData *>(data);
    const float axis_value = wl_fixed_to_float(value);
    display.m_has_scroll = true;
    // Wayland vertical axis is +down; invert to match +Y = up/forward.
    if (axis == k_wl_pointer_axis_vertical) { display.m_scroll_dy -= axis_value / 10.0f; }
    else if (axis == k_wl_pointer_axis_horizontal) { display.m_scroll_dx += axis_value / 10.0f; }
}

void on_pointer_frame(void * data, wl_pointer *) noexcept
{
    auto & display = *static_cast<WaylandDisplayData *>(data);
    if (not display.m_has_scroll) { return; }
    if (auto * win = find_window_by_slot(display, display.m_pointer_slot_index, display.m_pointer_window_id)) {
        emit_event(*win, MouseScrollEvent {.m_delta_x = display.m_scroll_dx, .m_delta_y = display.m_scroll_dy, .m_modifiers = display.m_modifiers, .m_mode = display.m_scroll_mode});
    }
    display.m_has_scroll = false;
    display.m_scroll_dx = 0.0f;
    display.m_scroll_dy = 0.0f;
    display.m_scroll_mode = EScrollMode::Pixels;
}

void on_pointer_axis_source(void * data, wl_pointer *, std::uint32_t source) noexcept
{
    auto & display = *static_cast<WaylandDisplayData *>(data);
    if (source == k_wl_pointer_axis_source_wheel) { display.m_scroll_mode = EScrollMode::Lines; }
    else { display.m_scroll_mode = EScrollMode::Pixels; }
}

void on_pointer_axis_stop(void *, wl_pointer *, std::uint32_t, std::uint32_t) noexcept {}

void on_pointer_axis_discrete(void * data, wl_pointer *, std::uint32_t axis, std::int32_t discrete) noexcept
{
    auto & display = *static_cast<WaylandDisplayData *>(data);
    display.m_has_scroll = true;
    display.m_scroll_mode = EScrollMode::Lines;
    if (axis == k_wl_pointer_axis_vertical) { display.m_scroll_dy = -static_cast<float>(discrete); }
    else if (axis == k_wl_pointer_axis_horizontal) { display.m_scroll_dx = static_cast<float>(discrete); }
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
    auto & display = *static_cast<WaylandDisplayData *>(data);
    auto * win = find_window_by_surface(display, surface);
    if (not win) { display.m_keyboard_window_id = WindowId::Invalid; return; }
    display.m_keyboard_slot_index = win->m_slot_index;
    display.m_keyboard_window_id = win->m_id;
    if (not win->m_state.m_focused) {
        win->m_state.m_focused = true;
        publish_state(*win);
        emit_event(*win, FocusGainedEvent {});
        sync_cursor_capture(display, *win);
    }
}

void on_keyboard_leave(void * data, wl_keyboard *, std::uint32_t, wl_surface * surface) noexcept
{
    auto & display = *static_cast<WaylandDisplayData *>(data);
    display.m_has_repeat = false;
    display.m_modifiers = EKeyModifierFlags::None;
    if (auto * win = find_window_by_surface(display, surface)) {
        if (display.m_keyboard_window_id == win->m_id) { display.m_keyboard_window_id = WindowId::Invalid; }
        win->m_mouse_buttons = EMouseButtonFlags::None;
        if (win->m_state.m_focused) {
            win->m_state.m_focused = false;
            publish_state(*win);
            sync_cursor_capture(display, *win);
            emit_event(*win, FocusLostEvent {});
        }
    }
}

void on_keyboard_key(void * data, wl_keyboard *, std::uint32_t, std::uint32_t, std::uint32_t key, std::uint32_t state) noexcept
{
    auto & display = *static_cast<WaylandDisplayData *>(data);
    const EKeyCode code = evdev_to_key_code(key);
    const bool pressed = (state != 0u);
    if (const EKeyModifierFlags mod = key_code_to_mod_flag(code); mod != EKeyModifierFlags::None) {
        if (pressed) { display.m_modifiers |= mod; }
        else { display.m_modifiers &= ~mod; }
    }
    auto * win = find_window_by_slot(display, display.m_keyboard_slot_index, display.m_keyboard_window_id);
    if (not win) { return; }
    if (pressed) {
        emit_event(*win, KeyPressedEvent {.m_native_scancode = key, .m_key = code, .m_modifiers = display.m_modifiers});
        linux_detail::emit_ascii_text(win->m_host, win->m_id, code, display.m_modifiers);
        if (display.m_repeat_rate > 0 and key_code_to_mod_flag(code) == EKeyModifierFlags::None) {
            display.m_has_repeat = true;
            display.m_repeat_scancode = key;
            display.m_repeat_key = code;
            display.m_repeat_next_time = clock_t::now() + std::chrono::milliseconds(std::max<std::int32_t>(50, display.m_repeat_delay_ms));
        }
    } else {
        if (display.m_has_repeat and display.m_repeat_scancode == key) { display.m_has_repeat = false; }
        emit_event(*win, KeyReleasedEvent {.m_native_scancode = key, .m_key = code, .m_modifiers = display.m_modifiers});
    }
}

void on_keyboard_modifiers(void * data, wl_keyboard *, std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t mods_locked, std::uint32_t) noexcept
{
    auto & display = *static_cast<WaylandDisplayData *>(data);
    if (mods_locked & (1u << 1)) { display.m_modifiers |= EKeyModifierFlags::CapsLock; }
    else { display.m_modifiers &= ~EKeyModifierFlags::CapsLock; }
    if (mods_locked & (1u << 4)) { display.m_modifiers |= EKeyModifierFlags::NumLock; }
    else { display.m_modifiers &= ~EKeyModifierFlags::NumLock; }
}

void on_keyboard_repeat_info(void * data, wl_keyboard *, std::int32_t rate, std::int32_t delay) noexcept
{
    auto & display = *static_cast<WaylandDisplayData *>(data);
    display.m_repeat_rate = rate;
    display.m_repeat_delay_ms = delay;
}

const wl_keyboard_listener k_keyboard_listener {
    on_keyboard_keymap, on_keyboard_enter, on_keyboard_leave, on_keyboard_key, on_keyboard_modifiers, on_keyboard_repeat_info,
};

void on_seat_capabilities(void * data, wl_seat * seat, std::uint32_t caps) noexcept
{
    auto & display = *static_cast<WaylandDisplayData *>(data);
    const bool has_ptr = (caps & k_wl_seat_capability_pointer) != 0u;
    const bool has_kbd = (caps & k_wl_seat_capability_keyboard) != 0u;

    if (has_ptr and not display.m_pointer) {
        display.m_pointer = reinterpret_cast<wl_pointer *>(display.m_api_p->proxy_marshal_flags(
            as_proxy(seat), 0u, display.m_api_p->iface_pointer, display.m_api_p->proxy_get_version(as_proxy(seat)), 0u, nullptr));
        if (display.m_pointer) { add_listener(*display.m_api_p, display.m_pointer, k_pointer_listener, &display); }
    } else if (not has_ptr) {
        destroy_versioned_proxy(*display.m_api_p, display.m_pointer, 3u, 1u);
    }

    if (has_kbd and not display.m_keyboard) {
        display.m_keyboard = reinterpret_cast<wl_keyboard *>(display.m_api_p->proxy_marshal_flags(
            as_proxy(seat), 1u, display.m_api_p->iface_keyboard, display.m_api_p->proxy_get_version(as_proxy(seat)), 0u, nullptr));
        if (display.m_keyboard) { add_listener(*display.m_api_p, display.m_keyboard, k_keyboard_listener, &display); }
    } else if (not has_kbd) {
        destroy_versioned_proxy(*display.m_api_p, display.m_keyboard, 3u, 0u);
    }
}

void on_seat_name(void *, wl_seat *, const char *) noexcept {}
const wl_seat_listener k_seat_listener {on_seat_capabilities, on_seat_name};

void on_xdg_wm_base_ping(void * data, xdg_wm_base * base, std::uint32_t serial) noexcept
{
    auto & display = *static_cast<WaylandDisplayData *>(data);
    (void)display.m_api_p->proxy_marshal_flags(as_proxy(base), 3u, nullptr, display.m_api_p->proxy_get_version(as_proxy(base)), 0u, serial);
}

const xdg_wm_base_listener k_xdg_wm_base_listener {on_xdg_wm_base_ping};

wl_proxy * registry_bind(const WaylandApi & api, wl_registry * registry_p, std::uint32_t name, const wl_interface * iface, std::uint32_t version) noexcept
{
    return api.proxy_marshal_flags(as_proxy(registry_p), 0u, iface, version, 0u, name, iface->name, version, nullptr);
}

void bind_output_global(WaylandDisplayData & display, wl_registry * registry_p, std::uint32_t name, std::uint32_t version) noexcept
{
    const auto it = stdr::find_if(display.m_outputs, [](const auto & entry) noexcept { return not entry.m_active; });
    if (it == display.m_outputs.end()) { return; }
    auto * output_p = reinterpret_cast<wl_output *>(registry_bind(*display.m_api_p, registry_p, name, display.m_api_p->iface_output, std::min<std::uint32_t>(version, 3u)));
    if (not output_p) { return; }
    const auto output_index = static_cast<std::uint32_t>(stdr::distance(display.m_outputs.begin(), it));
    it->m_display_p = &display;
    it->m_output = output_p;
    it->m_global_name = name;
    it->m_active = true;
    it->m_info = make_fallback_display_info();
    it->m_info.m_id = output_index;
    it->m_info.m_is_primary = (output_index == 0u);
    add_listener(*display.m_api_p, output_p, k_output_listener, &(*it));
}

void on_registry_global(void * data, wl_registry * registry_p, std::uint32_t name, const char * iface_str, std::uint32_t version) noexcept
{
    auto & display = *static_cast<WaylandDisplayData *>(data);
    std::string_view iface {};
    if (iface_str) { iface = iface_str; }

    if (iface == "wl_compositor" and not display.m_compositor) {
        display.m_compositor_version = std::min<std::uint32_t>(version, 4u);
        display.m_compositor = reinterpret_cast<wl_compositor *>(registry_bind(*display.m_api_p, registry_p, name, display.m_api_p->iface_compositor, display.m_compositor_version));
    } else if (iface == "wl_shm" and not display.m_shm) {
        display.m_shm = reinterpret_cast<wl_shm *>(registry_bind(*display.m_api_p, registry_p, name, display.m_api_p->iface_shm, 1u));
    } else if (iface == "xdg_wm_base" and not display.m_xdg_wm_base) {
        const auto bound_version = std::min<std::uint32_t>(version, 2u);
        display.m_xdg_wm_base = reinterpret_cast<xdg_wm_base *>(registry_bind(*display.m_api_p, registry_p, name, display.m_api_p->iface_xdg_wm_base, bound_version));
        if (display.m_xdg_wm_base) { add_listener(*display.m_api_p, display.m_xdg_wm_base, k_xdg_wm_base_listener, &display); }
    } else if (iface == "wl_seat" and not display.m_seat) {
        const auto bound_version = std::min<std::uint32_t>(version, 5u);
        display.m_seat = reinterpret_cast<wl_seat *>(registry_bind(*display.m_api_p, registry_p, name, display.m_api_p->iface_seat, bound_version));
        if (display.m_seat) { add_listener(*display.m_api_p, display.m_seat, k_seat_listener, &display); }
    } else if (iface == "wl_output") {
        bind_output_global(display, registry_p, name, version);
    } else if (iface == "zwp_relative_pointer_manager_v1" and not display.m_relative_pointer_manager) {
        display.m_relative_pointer_manager = reinterpret_cast<zwp_relative_pointer_manager_v1 *>(registry_bind(*display.m_api_p, registry_p, name, display.m_api_p->iface_rel_pointer_mgr, 1u));
    } else if (iface == "zwp_pointer_constraints_v1" and not display.m_pointer_constraints) {
        display.m_pointer_constraints = reinterpret_cast<zwp_pointer_constraints_v1 *>(registry_bind(*display.m_api_p, registry_p, name, display.m_api_p->iface_pointer_constraints, 1u));
    } else if (iface == "zxdg_decoration_manager_v1" and not display.m_decoration_manager) {
        display.m_decoration_manager = reinterpret_cast<zxdg_decoration_manager_v1 *>(registry_bind(*display.m_api_p, registry_p, name, display.m_api_p->iface_decoration_mgr, 1u));
    }
}

void on_registry_global_remove(void * data, wl_registry *, std::uint32_t name) noexcept
{
    auto & display = *static_cast<WaylandDisplayData *>(data);
    const auto it = stdr::find_if(display.m_outputs, [name](const auto & entry) noexcept { return entry.m_active and entry.m_global_name == name; });
    if (it != display.m_outputs.end()) {
        destroy_versioned_proxy(*display.m_api_p, it->m_output, 3u, 0u);
        *it = {};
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
        for (const std::uint32_t toplevel_state : state_span) {
            switch (toplevel_state) {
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
    auto & display = *win.m_display_p;
    (void)display.m_api_p->proxy_marshal_flags(as_proxy(xdg_surf), 4u, nullptr, display.m_api_p->proxy_get_version(as_proxy(xdg_surf)), 0u, serial);

    const bool first_configure = not win.m_configured;
    win.m_configured = true;

    const EWindowMode prev_mode = win.m_state.m_window_mode;
    EWindowMode next_mode = prev_mode;
    if (not win.m_mode_sync_callback) {
        next_mode = EWindowMode::Windowed;
        if (win.m_pending_fullscreen) { next_mode = EWindowMode::Fullscreen; }
        else if (win.m_pending_maximized) { next_mode = EWindowMode::Maximized; }
        else if (prev_mode == EWindowMode::Minimized and not win.m_pending_activated) { next_mode = EWindowMode::Minimized; }
        win.m_state.m_window_mode = next_mode;
    }
    const bool is_floating = not win.m_pending_fullscreen and not win.m_pending_maximized;
    LogicalSize next_logical = win.m_state.m_logical_size;
    if (win.m_pending_width > 0 and win.m_pending_height > 0) {
        next_logical = {static_cast<std::uint32_t>(win.m_pending_width), static_cast<std::uint32_t>(win.m_pending_height)};
    } else if (is_floating and not win.m_was_floating and not win.m_floating_size.isEmpty()) {
        next_logical = win.m_floating_size;
    }
    if (is_floating) { win.m_floating_size = next_logical; }
    win.m_was_floating = is_floating;
    const PixelSize next_pixel {
        scale_logical_to_pixel(next_logical.m_width, win.m_state.m_scale.m_x),
        scale_logical_to_pixel(next_logical.m_height, win.m_state.m_scale.m_y),
    };
    const bool size_changed = (next_pixel != win.m_state.m_pixel_size) or (next_logical != win.m_state.m_logical_size);

    if (size_changed) {
        win.m_state.m_logical_size = next_logical;
        win.m_state.m_pixel_size = next_pixel;
        ++win.m_state.m_resize_epoch;
    }
    publish_state(win);

    if (not first_configure) {
        if (next_mode != prev_mode) { emit_event(win, WindowModeChangedEvent {.m_mode = next_mode}); }
        if (size_changed) {
            const ResizeEvent resize_event {.m_pixel_size = next_pixel, .m_logical_size = next_logical, .m_resize_epoch = win.m_state.m_resize_epoch};
            emit_event(win, resize_event);
            if (win.m_pending_resizing) { win.m_host.notifyLiveResize(win.m_id, resize_event); }
        }
    }
}

const xdg_surface_listener k_xdg_surface_listener {on_xdg_surface_configure};

void on_decoration_configure(void *, zxdg_toplevel_decoration_v1 *, std::uint32_t) noexcept {}
const zxdg_toplevel_decoration_v1_listener k_decoration_listener {on_decoration_configure};

void on_libdecor_error(libdecor *, int, const char *) noexcept {}

libdecor_interface k_libdecor_interface {
    on_libdecor_error,
    nullptr, nullptr, nullptr, nullptr, nullptr,
    nullptr, nullptr, nullptr, nullptr, nullptr,
};

void on_libdecor_frame_configure(libdecor_frame * frame, libdecor_configuration * configuration, void * user_data) noexcept
{
    auto & win = *static_cast<WaylandWindowData *>(user_data);
    const auto & api = *win.m_display_p->m_api_p;

    const bool first_configure = not win.m_configured;
    win.m_configured = true;

    std::uint32_t window_state = 0u;
    (void)api.libdecor_configuration_get_window_state(configuration, &window_state);
    const bool is_fullscreen = (window_state & k_libdecor_window_state_fullscreen) != 0u;
    const bool is_maximized = (window_state & k_libdecor_window_state_maximized) != 0u;
    const bool is_activated = (window_state & k_libdecor_window_state_active) != 0u;

    const EWindowMode prev_mode = win.m_state.m_window_mode;
    EWindowMode next_mode = prev_mode;
    if (not win.m_mode_sync_callback) {
        next_mode = EWindowMode::Windowed;
        if (is_fullscreen) { next_mode = EWindowMode::Fullscreen; }
        else if (is_maximized) { next_mode = EWindowMode::Maximized; }
        else if (prev_mode == EWindowMode::Minimized and not is_activated) { next_mode = EWindowMode::Minimized; }
        win.m_state.m_window_mode = next_mode;
    }

    const bool is_floating = not is_fullscreen and not is_maximized;
    LogicalSize next_logical = win.m_state.m_logical_size;
    int content_width = 0;
    int content_height = 0;
    if (api.libdecor_configuration_get_content_size(configuration, frame, &content_width, &content_height)
        and content_width > 0 and content_height > 0) {
        next_logical = {static_cast<std::uint32_t>(content_width), static_cast<std::uint32_t>(content_height)};
    } else if (is_floating and not win.m_was_floating and not win.m_floating_size.isEmpty()) {
        next_logical = win.m_floating_size;
    }
    if (is_floating) { win.m_floating_size = next_logical; }
    win.m_was_floating = is_floating;

    if (auto * state = api.libdecor_state_new(static_cast<int>(next_logical.m_width), static_cast<int>(next_logical.m_height))) {
        api.libdecor_frame_commit(frame, state, configuration);
        api.libdecor_state_free(state);
    }

    const PixelSize next_pixel {
        scale_logical_to_pixel(next_logical.m_width, win.m_state.m_scale.m_x),
        scale_logical_to_pixel(next_logical.m_height, win.m_state.m_scale.m_y),
    };
    const bool size_changed = (next_pixel != win.m_state.m_pixel_size) or (next_logical != win.m_state.m_logical_size);
    if (size_changed) {
        win.m_state.m_logical_size = next_logical;
        win.m_state.m_pixel_size = next_pixel;
        ++win.m_state.m_resize_epoch;
    }
    publish_state(win);

    if (not first_configure) {
        if (next_mode != prev_mode) { emit_event(win, WindowModeChangedEvent {.m_mode = next_mode}); }
        if (size_changed) {
            const ResizeEvent resize_event {.m_pixel_size = next_pixel, .m_logical_size = next_logical, .m_resize_epoch = win.m_state.m_resize_epoch};
            emit_event(win, resize_event);
            if (next_mode == prev_mode) { win.m_host.notifyLiveResize(win.m_id, resize_event); }
        }
    }
}

void on_libdecor_frame_close(libdecor_frame *, void * user_data) noexcept
{
    auto & win = *static_cast<WaylandWindowData *>(user_data);
    win.m_state.m_close_requested = true;
    publish_state(win);
    emit_event(win, CloseRequestedEvent {});
}

void on_libdecor_frame_commit(libdecor_frame *, void * user_data) noexcept
{
    auto & win = *static_cast<WaylandWindowData *>(user_data);
    if (win.m_surface and win.m_configured and win.m_state.m_visible) {
        wl_surface_commit(*win.m_display_p->m_api_p, *win.m_surface);
    }
}

void on_libdecor_frame_dismiss_popup(libdecor_frame *, const char *, void *) noexcept {}

libdecor_frame_interface k_libdecor_frame_interface {
    on_libdecor_frame_configure,
    on_libdecor_frame_close,
    on_libdecor_frame_commit,
    on_libdecor_frame_dismiss_popup,
    nullptr, nullptr, nullptr, nullptr, nullptr,
    nullptr, nullptr, nullptr, nullptr, nullptr,
};

void on_mode_sync_done(void * data, wl_callback * callback_p, std::uint32_t) noexcept
{
    auto & win = *static_cast<WaylandWindowData *>(data);
    if (win.m_mode_sync_callback == callback_p) { win.m_mode_sync_callback = nullptr; }
    win.m_display_p->m_api_p->proxy_destroy(as_proxy(callback_p));
}
const wl_callback_listener k_mode_sync_listener {on_mode_sync_done};

void apply_min_max_sizes(const WaylandDisplayData & display, const WaylandWindowData & win) noexcept
{
    const auto & api = *display.m_api_p;
    std::int32_t min_w = static_cast<std::int32_t>(win.m_min_size.m_width);
    std::int32_t min_h = static_cast<std::int32_t>(win.m_min_size.m_height);
    std::int32_t max_w = static_cast<std::int32_t>(win.m_max_size.m_width);
    std::int32_t max_h = static_cast<std::int32_t>(win.m_max_size.m_height);
    if (not win.m_resizable) {
        min_w = max_w = static_cast<std::int32_t>(win.m_state.m_logical_size.m_width);
        min_h = max_h = static_cast<std::int32_t>(win.m_state.m_logical_size.m_height);
    }
    if (win.m_decor_frame) {
        if (win.m_resizable) { api.libdecor_frame_set_capabilities(win.m_decor_frame, k_libdecor_action_resize); }
        else { api.libdecor_frame_unset_capabilities(win.m_decor_frame, k_libdecor_action_resize); }
        api.libdecor_frame_set_min_content_size(win.m_decor_frame, min_w, min_h);
        api.libdecor_frame_set_max_content_size(win.m_decor_frame, max_w, max_h);
        return;
    }
    const auto version = api.proxy_get_version(as_proxy(win.m_xdg_toplevel));
    (void)api.proxy_marshal_flags(as_proxy(win.m_xdg_toplevel), 8u, nullptr, version, 0u, min_w, min_h);
    (void)api.proxy_marshal_flags(as_proxy(win.m_xdg_toplevel), 7u, nullptr, version, 0u, max_w, max_h);
}

void flush_display(const WaylandDisplayData & display) noexcept
{
    while (display.m_api_p->display_flush(display.m_wl_display) < 0 and errno == EAGAIN) {
        pollfd pfd {.fd = display.m_api_p->display_get_fd(display.m_wl_display), .events = POLLOUT, .revents = 0};
        if (::poll(&pfd, 1u, 10) <= 0) { break; }
    }
}

std::size_t pump_key_repeat(WaylandDisplayData & display) noexcept
{
    if (not display.m_has_repeat or display.m_repeat_rate <= 0) { return 0u; }
    const auto now = clock_t::now();
    if (now < display.m_repeat_next_time) { return 0u; }
    auto * win = find_window_by_slot(display, display.m_keyboard_slot_index, display.m_keyboard_window_id);
    if (not win) { display.m_has_repeat = false; return 0u; }
    const auto interval = std::chrono::microseconds(1000000 / std::max<std::int32_t>(1, display.m_repeat_rate));
    display.m_repeat_next_time = now + interval;
    emit_event(*win, KeyRepeatEvent {.m_native_scancode = display.m_repeat_scancode, .m_key = display.m_repeat_key, .m_modifiers = display.m_modifiers});
    linux_detail::emit_ascii_text(win->m_host, win->m_id, display.m_repeat_key, display.m_modifiers);
    return 1u;
}

} // namespace

std::error_code display_init(LinuxDisplayStorage & storage, DisplayHost host) noexcept
{
    const auto & api = load_wayland_api();
    if (not api.m_loaded) { return make_error_code(errc::platform_init_failed); }

    auto * d = std::construct_at(reinterpret_cast<WaylandDisplayData *>(storage.m_backend_storage), host);
    d->m_api_p = &api;
    const auto fail = [&]() noexcept {
        display_shutdown(storage, host);
        return make_error_code(errc::platform_init_failed);
    };
    if (not d->m_wake_event_fd.open()) { return fail(); }

    d->m_wl_display = api.display_connect(nullptr);
    if (not d->m_wl_display) { return fail(); }

    d->m_registry = reinterpret_cast<wl_registry *>(api.proxy_marshal_flags(
        as_proxy(d->m_wl_display), 1u, api.iface_registry, 1u, 0u, nullptr));
    if (not d->m_registry) { return fail(); }
    add_listener(api, d->m_registry, k_registry_listener, d);

    // Two roundtrips: first discovers globals, second receives initial wl_output & wl_seat events.
    if (api.display_roundtrip(d->m_wl_display) < 0 or api.display_roundtrip(d->m_wl_display) < 0) { return fail(); }
    if (not d->m_compositor or not d->m_xdg_wm_base) { return fail(); }

    if (api.m_has_cursor and d->m_shm) {
        d->m_cursor_theme = api.cursor_theme_load(nullptr, 24, d->m_shm);
        if (d->m_cursor_theme) {
            d->m_default_cursor = api.cursor_theme_get_cursor(d->m_cursor_theme, "left_ptr");
            if (not d->m_default_cursor) { d->m_default_cursor = api.cursor_theme_get_cursor(d->m_cursor_theme, "default"); }
        }
        d->m_cursor_surface = reinterpret_cast<wl_surface *>(api.proxy_marshal_flags(
            as_proxy(d->m_compositor), 0u, api.iface_surface, d->m_compositor_version, 0u, nullptr));
    }

    if (not d->m_decoration_manager and api.m_has_libdecor) {
        d->m_libdecor = api.libdecor_new(d->m_wl_display, &k_libdecor_interface);
        if (d->m_libdecor) {
            (void)api.display_roundtrip(d->m_wl_display);
            (void)api.libdecor_dispatch(d->m_libdecor, 0);
        }
    }

    flush_display(*d);
    return {};
}

void display_shutdown(LinuxDisplayStorage & storage, DisplayHost) noexcept
{
    auto & d = as_disp(storage);
    const auto & api = *d.m_api_p;
    if (d.m_libdecor) { api.libdecor_unref(d.m_libdecor); d.m_libdecor = nullptr; }
    destroy_proxy_opcode0(api, d.m_cursor_surface);
    if (d.m_cursor_theme and api.m_has_cursor) { api.cursor_theme_destroy(d.m_cursor_theme); d.m_cursor_theme = nullptr; }
    destroy_versioned_proxy(api, d.m_pointer, 3u, 1u);
    destroy_versioned_proxy(api, d.m_keyboard, 3u, 0u);
    destroy_versioned_proxy(api, d.m_seat, 5u, 3u);
    for (auto & entry : d.m_outputs) {
        if (entry.m_active) { destroy_versioned_proxy(api, entry.m_output, 3u, 0u); }
        entry = {};
    }
    destroy_proxy_opcode0(api, d.m_decoration_manager);
    destroy_proxy_opcode0(api, d.m_pointer_constraints);
    destroy_proxy_opcode0(api, d.m_relative_pointer_manager);
    destroy_proxy_opcode0(api, d.m_xdg_wm_base);
    if (d.m_shm) { api.proxy_destroy(as_proxy(d.m_shm)); d.m_shm = nullptr; }
    if (d.m_compositor) { api.proxy_destroy(as_proxy(d.m_compositor)); d.m_compositor = nullptr; }
    if (d.m_registry) { api.proxy_destroy(as_proxy(d.m_registry)); d.m_registry = nullptr; }
    if (d.m_wl_display) { api.display_disconnect(d.m_wl_display); d.m_wl_display = nullptr; }
    d.m_wake_event_fd.close();
    std::destroy_at(&d);
}

std::expected<MonitorInfo, std::error_code> get_primary_monitor(const LinuxDisplayStorage & storage) noexcept
{
    const auto & d = as_disp(storage);
    const auto it = stdr::find_if(d.m_outputs, [](const auto & e) noexcept { return e.m_active; });
    if (it != d.m_outputs.end()) { return it->m_info; }
    return make_fallback_display_info();
}

std::size_t get_monitor_count(const LinuxDisplayStorage & storage) noexcept
{
    const auto & d = as_disp(storage);
    const auto count = static_cast<std::size_t>(stdr::count_if(d.m_outputs, [](const auto & e) noexcept { return e.m_active; }));
    if (count > 0u) { return count; }
    return 1u;
}

std::expected<MonitorInfo, std::error_code> get_monitor(const LinuxDisplayStorage & storage, std::size_t index) noexcept
{
    const auto & d = as_disp(storage);
    std::size_t seen = 0u;
    for (const auto & e : d.m_outputs | stdv::filter(&WaylandOutputEntry::m_active)) {
        if (seen == index) { return e.m_info; }
        ++seen;
    }
    if (seen == 0u and index == 0u) { return make_fallback_display_info(); }
    return std::unexpected(make_error_code(errc::invalid_argument));
}

std::span<MonitorInfo> query_monitors(const LinuxDisplayStorage & storage, std::span<MonitorInfo> out) noexcept
{
    const auto & d = as_disp(storage);
    std::size_t written = 0u;
    for (const auto & e : d.m_outputs | stdv::filter(&WaylandOutputEntry::m_active)) {
        if (written >= out.size()) { break; }
        out[written++] = e.m_info;
    }
    if (written == 0u and not out.empty()) {
        out[0] = make_fallback_display_info();
        written = 1u;
    }
    return out.first(written);
}

std::expected<std::size_t, std::error_code> dispatch_os_events(LinuxDisplayStorage & storage, DisplayHost host) noexcept
{
    auto & display = as_disp(storage);
    if (display.m_api_p->display_get_error(display.m_wl_display)) {
        return std::unexpected(make_error_code(errc::platform_init_failed));
    }
    flush_display(display);
    std::size_t total = 0u;

    if (display.m_libdecor) {
        const int ld_dispatched = display.m_api_p->libdecor_dispatch(display.m_libdecor, 0);
        if (ld_dispatched < 0 and display.m_api_p->display_get_error(display.m_wl_display)) {
            return std::unexpected(make_error_code(errc::platform_init_failed));
        }
        if (ld_dispatched > 0) { total += static_cast<std::size_t>(ld_dispatched); }
    }

    int dispatched = display.m_api_p->display_dispatch_pending(display.m_wl_display);
    if (dispatched < 0) { return std::unexpected(make_error_code(errc::platform_init_failed)); }
    total += static_cast<std::size_t>(dispatched);

    if (display.m_api_p->display_prepare_read(display.m_wl_display) == 0) {
        pollfd pfd {.fd = display.m_api_p->display_get_fd(display.m_wl_display), .events = POLLIN, .revents = 0};
        if (::poll(&pfd, 1u, 0) > 0 and (pfd.revents & POLLIN)) {
            if (display.m_api_p->display_read_events(display.m_wl_display) < 0) {
                return std::unexpected(make_error_code(errc::platform_init_failed));
            }
            dispatched = display.m_api_p->display_dispatch_pending(display.m_wl_display);
            if (dispatched < 0) { return std::unexpected(make_error_code(errc::platform_init_failed)); }
            total += static_cast<std::size_t>(dispatched);
        } else {
            display.m_api_p->display_cancel_read(display.m_wl_display);
        }
    } else {
        dispatched = display.m_api_p->display_dispatch_pending(display.m_wl_display);
        if (dispatched < 0) { return std::unexpected(make_error_code(errc::platform_init_failed)); }
        total += static_cast<std::size_t>(dispatched);
    }

    total += pump_key_repeat(display);
    if (host.takeWakePending()) { display.m_wake_event_fd.drain(); }
    flush_display(display);
    return total;
}

std::error_code wait_until(LinuxDisplayStorage & storage, DisplayHost host, std::optional<clock_t::time_point> deadline) noexcept
{
    auto & display = as_disp(storage);
    if (display.m_api_p->display_get_error(display.m_wl_display)) { return make_error_code(errc::platform_init_failed); }
    if (host.takeWakePending()) { display.m_wake_event_fd.drain(); return {}; }
    if (display.m_has_repeat and (not deadline or display.m_repeat_next_time < *deadline)) { deadline = display.m_repeat_next_time; }

    // Non-zero means events are already queued in libwayland's client queue; return immediately.
    if (display.m_api_p->display_prepare_read(display.m_wl_display) != 0) { return {}; }
    flush_display(display);

    const int wl_fd = display.m_api_p->display_get_fd(display.m_wl_display);
    std::array<pollfd, 3> fds {{
        {.fd = wl_fd, .events = POLLIN, .revents = 0},
        {.fd = display.m_wake_event_fd.getFd(), .events = POLLIN, .revents = 0},
        {.fd = -1, .events = POLLIN, .revents = 0},
    }};
    nfds_t nfds = 2u;
    if (display.m_libdecor) {
        const int decor_fd = display.m_api_p->libdecor_get_fd(display.m_libdecor);
        if (decor_fd >= 0 and decor_fd != wl_fd) {
            fds[nfds++] = {.fd = decor_fd, .events = POLLIN, .revents = 0};
        }
    }
    int poll_result = 0;
    do {
        const int timeout_ms = compute_poll_timeout_ms(deadline);
        poll_result = ::poll(fds.data(), nfds, timeout_ms);
    } while (poll_result < 0 and errno == EINTR);
    if (poll_result > 0 and (fds[0].revents & POLLIN)) {
        if (display.m_api_p->display_read_events(display.m_wl_display) < 0) { return make_error_code(errc::platform_init_failed); }
    } else {
        display.m_api_p->display_cancel_read(display.m_wl_display);
    }
    if (poll_result > 0 and (fds[1].revents & POLLIN)) {
        display.m_wake_event_fd.drain();
        host.clearWakePending();
    }
    if (poll_result < 0) { return make_error_code(errc::platform_init_failed); }
    return {};
}

bool has_pending_os_events(const LinuxDisplayStorage & storage) noexcept
{
    const auto & display = as_disp(storage);
    if (display.m_has_repeat and clock_t::now() >= display.m_repeat_next_time) { return true; }
    const int wl_fd = display.m_api_p->display_get_fd(display.m_wl_display);
    pollfd pfd {.fd = wl_fd, .events = POLLIN, .revents = 0};
    if (::poll(&pfd, 1u, 0) > 0) { return true; }
    if (display.m_libdecor) {
        const int decor_fd = display.m_api_p->libdecor_get_fd(display.m_libdecor);
        if (decor_fd >= 0 and decor_fd != wl_fd) {
            pollfd decor_pfd {.fd = decor_fd, .events = POLLIN, .revents = 0};
            return ::poll(&decor_pfd, 1u, 0) > 0;
        }
    }
    return false;
}

void wake(LinuxDisplayStorage & storage) noexcept
{
    as_disp(storage).m_wake_event_fd.signal();
}

std::error_code window_create(
    LinuxDisplayStorage & display_storage, PlatformWindowStorage & win_storage, DisplayHost host,
    WindowSlotIndex slot_index, WindowId id, const WindowOptions & options,
    win::platform::WaylandWindowHandle & out_handle, WindowStateSnapshot & out_initial_state) noexcept
{
    auto & display = as_disp(display_storage);

    const MonitorInfo primary = get_primary_monitor(display_storage).value_or(make_fallback_display_info());
    const LogicalSize logical_size = resolve_initial_logical_size(options, primary);
    const float scale = primary.m_scale.m_x;
    const PixelSize pixel_size {scale_logical_to_pixel(logical_size.m_width, scale), scale_logical_to_pixel(logical_size.m_height, scale)};

    auto * surface = reinterpret_cast<wl_surface *>(display.m_api_p->proxy_marshal_flags(
        as_proxy(display.m_compositor), 0u, display.m_api_p->iface_surface, display.m_compositor_version, 0u, nullptr));
    if (not surface) { return make_error_code(errc::window_creation_failed); }

    auto * win = std::construct_at(reinterpret_cast<WaylandWindowData *>(win_storage.m_bytes), host);
    win->m_display_p = &display;
    win->m_surface = surface;
    win->m_slot_index = slot_index;
    win->m_id = id;
    win->m_min_size = options.getMinSize().value_or(LogicalSize {});
    win->m_max_size = options.getMaxSize().value_or(LogicalSize {});
    win->m_floating_size = logical_size;
    win->m_resizable = utils::has_flags(options.getFlags(), EWindowFlags::Resizable);
    win->m_borderless = utils::has_flags(options.getFlags(), EWindowFlags::Borderless);

    const bool hidden = utils::has_flags(options.getFlags(), EWindowFlags::Hidden);
    const EWindowMode initial_mode = options.getMode();
    win->m_was_floating = (initial_mode == EWindowMode::Windowed);
    win->m_state = WindowStateSnapshot {
        .m_pixel_size = pixel_size,
        .m_logical_size = logical_size,
        .m_position = {0, 0},
        .m_scale = {scale, scale},
        .m_resize_epoch = 1u,
        .m_window_mode = initial_mode,
        .m_cursor_mode = options.getCursorMode(),
        .m_visible = not hidden,
        .m_focused = false,
        .m_close_requested = false,
    };

    add_listener(*display.m_api_p, surface, k_surface_listener, win);

    std::string_view app_id = options.getPlatformOptions().getAppId();
    if (app_id.empty()) { app_id = config::k_default_app_id; }
    std::array<char, 256> app_buf {};
    linux_detail::copy_utf8_truncated(app_id, app_buf);

    if (display.m_libdecor) {
        const auto & api = *display.m_api_p;
        win->m_decor_frame = api.libdecor_decorate(display.m_libdecor, surface, &k_libdecor_frame_interface, win);
        if (not win->m_decor_frame) {
            destroy_proxy_opcode0(api, surface);
            std::destroy_at(win);
            return make_error_code(errc::window_creation_failed);
        }
        window_set_title(display_storage, win_storage, options.getTitle());
        api.libdecor_frame_set_app_id(win->m_decor_frame, app_buf.data());
        apply_min_max_sizes(display, *win);
        api.libdecor_frame_set_visibility(win->m_decor_frame, not win->m_borderless);
        switch (initial_mode) {
            case EWindowMode::Fullscreen: { api.libdecor_frame_set_fullscreen(win->m_decor_frame, nullptr); } break;
            case EWindowMode::Maximized: { api.libdecor_frame_set_maximized(win->m_decor_frame); } break;
            case EWindowMode::Minimized: { api.libdecor_frame_set_minimized(win->m_decor_frame); } break;
            case EWindowMode::Windowed: break;
        }
        wl_surface_set_buffer_scale(api, *surface, static_cast<std::int32_t>(scale));
        api.libdecor_frame_map(win->m_decor_frame);
        for (int attempt = 0; attempt < 16 and not win->m_configured; ++attempt) {
            if (api.display_roundtrip(display.m_wl_display) < 0) { break; }
            (void)api.libdecor_dispatch(display.m_libdecor, 0);
        }
    } else {
        auto * xdg_surf = reinterpret_cast<xdg_surface *>(display.m_api_p->proxy_marshal_flags(
            as_proxy(display.m_xdg_wm_base), 2u, display.m_api_p->iface_xdg_surface,
            display.m_api_p->proxy_get_version(as_proxy(display.m_xdg_wm_base)), 0u, nullptr, surface));
        if (not xdg_surf) {
            destroy_proxy_opcode0(*display.m_api_p, surface);
            std::destroy_at(win);
            return make_error_code(errc::window_creation_failed);
        }

        auto * toplevel = reinterpret_cast<xdg_toplevel *>(display.m_api_p->proxy_marshal_flags(
            as_proxy(xdg_surf), 1u, display.m_api_p->iface_xdg_toplevel,
            display.m_api_p->proxy_get_version(as_proxy(xdg_surf)), 0u, nullptr));
        if (not toplevel) {
            destroy_proxy_opcode0(*display.m_api_p, xdg_surf);
            destroy_proxy_opcode0(*display.m_api_p, surface);
            std::destroy_at(win);
            return make_error_code(errc::window_creation_failed);
        }

        win->m_xdg_surface = xdg_surf;
        win->m_xdg_toplevel = toplevel;
        add_listener(*display.m_api_p, xdg_surf, k_xdg_surface_listener, win);
        add_listener(*display.m_api_p, toplevel, k_xdg_toplevel_listener, win);

        window_set_title(display_storage, win_storage, options.getTitle());
        const auto toplevel_version = display.m_api_p->proxy_get_version(as_proxy(toplevel));
        (void)display.m_api_p->proxy_marshal_flags(as_proxy(toplevel), 3u, nullptr, toplevel_version, 0u, app_buf.data());
        apply_min_max_sizes(display, *win);

        if (display.m_decoration_manager) {
            win->m_decoration = reinterpret_cast<zxdg_toplevel_decoration_v1 *>(display.m_api_p->proxy_marshal_flags(
                as_proxy(display.m_decoration_manager), 1u, display.m_api_p->iface_toplevel_decoration, 1u, 0u, nullptr, toplevel));
            if (win->m_decoration) {
                add_listener(*display.m_api_p, win->m_decoration, k_decoration_listener, win);
                std::uint32_t deco_mode = k_zxdg_decoration_mode_server_side;
                if (win->m_borderless) { deco_mode = k_zxdg_decoration_mode_client_side; }
                (void)display.m_api_p->proxy_marshal_flags(as_proxy(win->m_decoration), 2u, nullptr, 1u, 0u, deco_mode);
            }
        }

        switch (initial_mode) {
            case EWindowMode::Fullscreen: {
                (void)display.m_api_p->proxy_marshal_flags(as_proxy(toplevel), 11u, nullptr, toplevel_version, 0u, nullptr);
            } break;
            case EWindowMode::Maximized: {
                (void)display.m_api_p->proxy_marshal_flags(as_proxy(toplevel), 9u, nullptr, toplevel_version, 0u);
            } break;
            case EWindowMode::Minimized: {
                (void)display.m_api_p->proxy_marshal_flags(as_proxy(toplevel), 13u, nullptr, toplevel_version, 0u);
            } break;
            case EWindowMode::Windowed: break;
        }

        wl_surface_set_buffer_scale(*display.m_api_p, *surface, static_cast<std::int32_t>(scale));
        wl_surface_commit(*display.m_api_p, *surface);
        (void)display.m_api_p->display_roundtrip(display.m_wl_display);
    }

    out_handle = win::platform::WaylandWindowHandle {.m_display = display.m_wl_display, .m_surface = surface};
    out_initial_state = win->m_state;
    return {};
}

void window_destroy(LinuxDisplayStorage & display_storage, PlatformWindowStorage & win_storage, DisplayHost) noexcept
{
    auto & display = as_disp(display_storage);
    auto & win = as_win(win_storage);
    if (display.m_keyboard_window_id == win.m_id) { display.m_keyboard_window_id = WindowId::Invalid; display.m_has_repeat = false; }
    if (display.m_pointer_window_id == win.m_id) { display.m_pointer_window_id = WindowId::Invalid; }
    destroy_pointer_constraints(display, win);
    if (win.m_mode_sync_callback) {
        display.m_api_p->proxy_destroy(as_proxy(win.m_mode_sync_callback));
        win.m_mode_sync_callback = nullptr;
    }
    if (win.m_decor_frame) {
        display.m_api_p->libdecor_frame_unref(win.m_decor_frame);
        win.m_decor_frame = nullptr;
    }
    destroy_proxy_opcode0(*display.m_api_p, win.m_decoration);
    destroy_proxy_opcode0(*display.m_api_p, win.m_xdg_toplevel);
    destroy_proxy_opcode0(*display.m_api_p, win.m_xdg_surface);
    destroy_proxy_opcode0(*display.m_api_p, win.m_surface);
    flush_display(display);
    std::destroy_at(&win);
}

std::error_code window_show(LinuxDisplayStorage & display_storage, PlatformWindowStorage & win_storage) noexcept
{
    auto & display = as_disp(display_storage);
    auto & win = as_win(win_storage);
    win.m_state.m_visible = true;
    publish_state(win);
    wl_surface_commit(*display.m_api_p, *win.m_surface);
    flush_display(display);
    return {};
}

std::error_code window_hide(LinuxDisplayStorage & display_storage, PlatformWindowStorage & win_storage) noexcept
{
    auto & display = as_disp(display_storage);
    auto & win = as_win(win_storage);
    wl_surface_attach_null(*display.m_api_p, *win.m_surface);
    wl_surface_commit(*display.m_api_p, *win.m_surface);
    flush_display(display);
    win.m_state.m_visible = false;
    publish_state(win);
    sync_cursor_capture(display, win);
    return {};
}

std::error_code window_focus(LinuxDisplayStorage &, PlatformWindowStorage &) noexcept
{
    // Wayland intentionally disallows arbitrary client-initiated focus stealing without an activation token.
    return {};
}

std::error_code window_set_title(LinuxDisplayStorage & display_storage, PlatformWindowStorage & win_storage, std::string_view utf8_title) noexcept
{
    auto & display = as_disp(display_storage);
    auto & win = as_win(win_storage);
    std::array<char, 512> title_buffer {};
    linux_detail::copy_utf8_truncated(utf8_title, title_buffer);
    if (win.m_decor_frame) {
        display.m_api_p->libdecor_frame_set_title(win.m_decor_frame, title_buffer.data());
    } else {
        const auto version = display.m_api_p->proxy_get_version(as_proxy(win.m_xdg_toplevel));
        (void)display.m_api_p->proxy_marshal_flags(as_proxy(win.m_xdg_toplevel), 2u, nullptr, version, 0u, title_buffer.data());
    }
    flush_display(display);
    return {};
}

std::error_code window_set_logical_size(LinuxDisplayStorage & display_storage, PlatformWindowStorage & win_storage, LogicalSize size) noexcept
{
    auto & display = as_disp(display_storage);
    auto & win = as_win(win_storage);
    const PixelSize pixel_size {scale_logical_to_pixel(size.m_width, win.m_state.m_scale.m_x), scale_logical_to_pixel(size.m_height, win.m_state.m_scale.m_y)};
    const bool changed = (size != win.m_state.m_logical_size) or (pixel_size != win.m_state.m_pixel_size);
    win.m_state.m_logical_size = size;
    win.m_state.m_pixel_size = pixel_size;
    if (win.m_state.m_window_mode == EWindowMode::Windowed) { win.m_floating_size = size; }
    if (changed) { ++win.m_state.m_resize_epoch; }
    apply_min_max_sizes(display, win);
    if (win.m_decor_frame) {
        if (win.m_configured) {
            const auto & api = *display.m_api_p;
            if (auto * state = api.libdecor_state_new(static_cast<int>(size.m_width), static_cast<int>(size.m_height))) {
                api.libdecor_frame_commit(win.m_decor_frame, state, nullptr);
                api.libdecor_state_free(state);
            }
        }
    } else {
        (void)display.m_api_p->proxy_marshal_flags(
            as_proxy(win.m_xdg_surface), 3u, nullptr, display.m_api_p->proxy_get_version(as_proxy(win.m_xdg_surface)), 0u,
            std::int32_t {0}, std::int32_t {0}, static_cast<std::int32_t>(size.m_width), static_cast<std::int32_t>(size.m_height));
        wl_surface_commit(*display.m_api_p, *win.m_surface);
    }
    flush_display(display);
    publish_state(win);
    if (changed) {
        emit_event(win, ResizeEvent {.m_pixel_size = pixel_size, .m_logical_size = size, .m_resize_epoch = win.m_state.m_resize_epoch});
    }
    return {};
}

std::error_code window_set_position(LinuxDisplayStorage &, PlatformWindowStorage &, Position) noexcept
{
    // Wayland protocol does not expose global window positioning to clients.
    return {};
}

std::error_code window_set_mode(LinuxDisplayStorage & display_storage, PlatformWindowStorage & win_storage, EWindowMode mode) noexcept
{
    auto & display = as_disp(display_storage);
    auto & win = as_win(win_storage);
    if (mode == win.m_state.m_window_mode) { return {}; }
    if (win.m_decor_frame) {
        const auto & api = *display.m_api_p;
        switch (mode) {
            case EWindowMode::Windowed: {
                api.libdecor_frame_unset_fullscreen(win.m_decor_frame);
                api.libdecor_frame_unset_maximized(win.m_decor_frame);
            } break;
            case EWindowMode::Minimized: {
                api.libdecor_frame_set_minimized(win.m_decor_frame);
            } break;
            case EWindowMode::Maximized: {
                api.libdecor_frame_unset_fullscreen(win.m_decor_frame);
                api.libdecor_frame_set_maximized(win.m_decor_frame);
            } break;
            case EWindowMode::Fullscreen: {
                api.libdecor_frame_unset_maximized(win.m_decor_frame);
                api.libdecor_frame_set_fullscreen(win.m_decor_frame, nullptr);
            } break;
        }
    } else {
        const auto version = display.m_api_p->proxy_get_version(as_proxy(win.m_xdg_toplevel));
        switch (mode) {
            case EWindowMode::Windowed: {
                (void)display.m_api_p->proxy_marshal_flags(as_proxy(win.m_xdg_toplevel), 12u, nullptr, version, 0u);
                (void)display.m_api_p->proxy_marshal_flags(as_proxy(win.m_xdg_toplevel), 10u, nullptr, version, 0u);
            } break;
            case EWindowMode::Minimized: {
                (void)display.m_api_p->proxy_marshal_flags(as_proxy(win.m_xdg_toplevel), 13u, nullptr, version, 0u);
            } break;
            case EWindowMode::Maximized: {
                (void)display.m_api_p->proxy_marshal_flags(as_proxy(win.m_xdg_toplevel), 12u, nullptr, version, 0u);
                (void)display.m_api_p->proxy_marshal_flags(as_proxy(win.m_xdg_toplevel), 9u, nullptr, version, 0u);
            } break;
            case EWindowMode::Fullscreen: {
                (void)display.m_api_p->proxy_marshal_flags(as_proxy(win.m_xdg_toplevel), 10u, nullptr, version, 0u);
                (void)display.m_api_p->proxy_marshal_flags(as_proxy(win.m_xdg_toplevel), 11u, nullptr, version, 0u, nullptr);
            } break;
        }
    }
    if (win.m_mode_sync_callback) {
        display.m_api_p->proxy_destroy(as_proxy(win.m_mode_sync_callback));
        win.m_mode_sync_callback = nullptr;
    }
    win.m_mode_sync_callback = reinterpret_cast<wl_callback *>(display.m_api_p->proxy_marshal_flags(
        as_proxy(display.m_wl_display), 0u, display.m_api_p->iface_callback, 1u, 0u, nullptr));
    if (win.m_mode_sync_callback) { add_listener(*display.m_api_p, win.m_mode_sync_callback, k_mode_sync_listener, &win); }
    flush_display(display);
    win.m_state.m_window_mode = mode;
    publish_state(win);
    emit_event(win, WindowModeChangedEvent {.m_mode = mode});
    return {};
}

std::error_code window_set_resizable(LinuxDisplayStorage & display_storage, PlatformWindowStorage & win_storage, bool resizable) noexcept
{
    auto & display = as_disp(display_storage);
    auto & win = as_win(win_storage);
    win.m_resizable = resizable;
    apply_min_max_sizes(display, win);
    if (not win.m_decor_frame or (win.m_configured and win.m_state.m_visible)) {
        wl_surface_commit(*display.m_api_p, *win.m_surface);
    }
    flush_display(display);
    return {};
}

std::error_code window_set_borderless(LinuxDisplayStorage & display_storage, PlatformWindowStorage & win_storage, bool borderless) noexcept
{
    auto & display = as_disp(display_storage);
    auto & win = as_win(win_storage);
    win.m_borderless = borderless;
    if (win.m_decor_frame) {
        display.m_api_p->libdecor_frame_set_visibility(win.m_decor_frame, not borderless);
        flush_display(display);
    } else if (win.m_decoration) {
        std::uint32_t mode = k_zxdg_decoration_mode_server_side;
        if (borderless) { mode = k_zxdg_decoration_mode_client_side; }
        (void)display.m_api_p->proxy_marshal_flags(as_proxy(win.m_decoration), 2u, nullptr, 1u, 0u, mode);
        wl_surface_commit(*display.m_api_p, *win.m_surface);
        flush_display(display);
    }
    return {};
}

std::error_code window_set_cursor_mode(LinuxDisplayStorage & display_storage, PlatformWindowStorage & win_storage, ECursorMode mode) noexcept
{
    auto & display = as_disp(display_storage);
    auto & win = as_win(win_storage);
    if (win.m_state.m_cursor_mode == mode) { return {}; }
    win.m_state.m_cursor_mode = mode;
    publish_state(win);
    sync_cursor_capture(display, win);
    flush_display(display);
    emit_event(win, CursorModeChangedEvent {.m_mode = mode});
    return {};
}

} // namespace lcf::win::details::platform::linux_wayland

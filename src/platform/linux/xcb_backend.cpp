#include "platform/linux/xcb_backend.h"

#include "platform/linux/linux_keycodes.h"
#include "platform/linux/xcb_abi.h"

#include <window/core/error.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <ranges>
#include <string_view>

#include <cerrno>
#include <poll.h>

namespace lcf::win::details::platform::linux_xcb {

namespace stdr = std::ranges;
using namespace abi;
using linux_detail::WakeEventFd;
using linux_detail::compute_poll_timeout_ms;
using linux_detail::evdev_to_key_code;
using linux_detail::make_fallback_display_info;
using linux_detail::resolve_initial_logical_size;
using linux_detail::scale_logical_to_pixel;
using linux_detail::scale_pixel_to_logical;

namespace {

struct FreeDeleter { void operator()(void * p) const noexcept { std::free(p); } };
template <typename T>
using XcbPtr = std::unique_ptr<T, FreeDeleter>;

struct MotifWmHints
{
    std::uint32_t m_flags = 2u; // MWM_HINTS_DECORATIONS
    std::uint32_t m_functions = 0u;
    std::uint32_t m_decorations = 1u;
    std::int32_t m_input_mode = 0;
    std::uint32_t m_status = 0u;
};

struct XcbDisplayData
{
    const XcbApi * m_api_p = nullptr;
    xcb_connection_t * m_connection = nullptr;
    xcb_screen_t * m_screen = nullptr;
    DisplayHost m_host {};
    WakeEventFd m_wake_event_fd {};
    xcb_cursor_t m_blank_cursor = 0u;
    xcb_generic_event_t * m_peeked_event = nullptr;
    float m_dpi_scale = 1.0f;

    xcb_atom_t m_atom_utf8_string = k_xcb_none;
    xcb_atom_t m_atom_wm_protocols = k_xcb_none;
    xcb_atom_t m_atom_wm_delete_window = k_xcb_none;
    xcb_atom_t m_atom_net_wm_name = k_xcb_none;
    xcb_atom_t m_atom_net_wm_state = k_xcb_none;
    xcb_atom_t m_atom_net_wm_state_fullscreen = k_xcb_none;
    xcb_atom_t m_atom_net_wm_state_maximized_vert = k_xcb_none;
    xcb_atom_t m_atom_net_wm_state_maximized_horz = k_xcb_none;
    xcb_atom_t m_atom_net_wm_state_hidden = k_xcb_none;
    xcb_atom_t m_atom_net_active_window = k_xcb_none;
    xcb_atom_t m_atom_net_workarea = k_xcb_none;
    xcb_atom_t m_atom_motif_wm_hints = k_xcb_none;
    xcb_atom_t m_atom_resource_manager = k_xcb_none;

    bool m_xfixes_ready = false;
    bool m_xinput_ready = false;
    std::uint8_t m_xinput_opcode = 0u;
    std::uint32_t m_focused_slot_index = 0u;
    WindowId m_focused_window_id = WindowId::eInvalid;
};

struct XcbWindowData
{
    xcb_window_t m_native_window = 0u;
    DisplayHost m_host {};
    std::uint32_t m_slot_index = 0u;
    WindowId m_id = WindowId::eInvalid;
    WindowStateSnapshot m_state {};
    LogicalSize m_min_size {};
    LogicalSize m_max_size {};
    MouseButtonFlags m_mouse_buttons = MouseButtonFlags::eNone;
    float m_last_mouse_x = 0.0f;
    float m_last_mouse_y = 0.0f;
    bool m_has_last_mouse = false;
    bool m_resizable = true;
    bool m_borderless = false;
    bool m_cursor_hidden = false;
    bool m_pointer_grabbed = false;
    bool m_suppress_warp = false;
    std::int16_t m_warp_x = 0;
    std::int16_t m_warp_y = 0;
};

static_assert(sizeof(XcbDisplayData) <= linux_detail::k_linux_backend_storage_bytes);
static_assert(sizeof(XcbWindowData) <= sizeof(PlatformWindowStorage));

XcbDisplayData & as_disp(LinuxDisplayStorage & s) noexcept { return *std::launder(reinterpret_cast<XcbDisplayData *>(s.m_backend_storage)); }
const XcbDisplayData & as_disp(const LinuxDisplayStorage & s) noexcept { return *std::launder(reinterpret_cast<const XcbDisplayData *>(s.m_backend_storage)); }
XcbWindowData & as_win(PlatformWindowStorage & s) noexcept { return *std::launder(reinterpret_cast<XcbWindowData *>(s.m_bytes)); }

xcb_atom_t intern_atom(const XcbApi & api, xcb_connection_t * conn, std::string_view name) noexcept
{
    const auto cookie = api.intern_atom(conn, 0u, static_cast<std::uint16_t>(name.size()), name.data());
    const XcbPtr<xcb_intern_atom_reply_t> reply {api.intern_atom_reply(conn, cookie, nullptr)};
    return reply ? reply->atom : k_xcb_none;
}

float query_xft_dpi_scale(const XcbDisplayData & d) noexcept
{
    if (d.m_atom_resource_manager == k_xcb_none) { return 1.0f; }
    const auto cookie = d.m_api_p->get_property(d.m_connection, 0u, d.m_screen->root, d.m_atom_resource_manager, k_xcb_atom_string, 0u, 16384u);
    const XcbPtr<xcb_get_property_reply_t> reply {d.m_api_p->get_property_reply(d.m_connection, cookie, nullptr)};
    if (not reply or reply->format != 8u) { return 1.0f; }
    const auto * data = static_cast<const char *>(d.m_api_p->get_property_value(reply.get()));
    const int len = d.m_api_p->get_property_value_length(reply.get());
    if (not data or len <= 0) { return 1.0f; }
    const std::string_view text {data, static_cast<std::size_t>(len)};
    constexpr std::string_view k_key = "Xft.dpi:";
    const std::size_t pos = text.find(k_key);
    if (pos == std::string_view::npos) { return 1.0f; }
    std::string_view val = text.substr(pos + k_key.size());
    while (not val.empty() and (val.front() == ' ' or val.front() == '\t')) { val.remove_prefix(1u); }
    double dpi = 96.0;
    const auto res = std::from_chars(val.data(), val.data() + val.size(), dpi);
    if (res.ec != std::errc {} or dpi < 48.0 or dpi > 960.0) { return 1.0f; }
    return static_cast<float>(dpi / 96.0);
}

bool query_net_workarea(const XcbDisplayData & d, Position & out_origin, PixelSize & out_size) noexcept
{
    if (d.m_atom_net_workarea == k_xcb_none) { return false; }
    const auto cookie = d.m_api_p->get_property(d.m_connection, 0u, d.m_screen->root, d.m_atom_net_workarea, k_xcb_atom_cardinal, 0u, 4u);
    const XcbPtr<xcb_get_property_reply_t> reply {d.m_api_p->get_property_reply(d.m_connection, cookie, nullptr)};
    if (not reply or reply->format != 32u or d.m_api_p->get_property_value_length(reply.get()) < 16) { return false; }
    const auto * vals = static_cast<const std::uint32_t *>(d.m_api_p->get_property_value(reply.get()));
    if (vals[2] == 0u or vals[3] == 0u) { return false; }
    out_origin = {static_cast<std::int32_t>(vals[0]), static_cast<std::int32_t>(vals[1])};
    out_size = {vals[2], vals[3]};
    return true;
}

float mode_refresh_hz(const xcb_randr_mode_info_t & mode) noexcept
{
    const double denom = static_cast<double>(mode.htotal) * static_cast<double>(mode.vtotal);
    if (denom <= 0.0 or mode.dot_clock == 0u) { return 60.0f; }
    return static_cast<float>(static_cast<double>(mode.dot_clock) / denom);
}

std::size_t enumerate_displays(const XcbDisplayData & d, std::span<DisplayInfo> out) noexcept
{
    if (not d.m_connection or not d.m_screen) { return 0u; }
    Position work_origin {0, 0};
    PixelSize work_size {d.m_screen->width_in_pixels, d.m_screen->height_in_pixels};
    const bool has_workarea = query_net_workarea(d, work_origin, work_size);
    const ContentScale scale {d.m_dpi_scale, d.m_dpi_scale};

    if (d.m_api_p->m_has_randr) {
        const auto res_cookie = d.m_api_p->randr_get_screen_resources_current(d.m_connection, d.m_screen->root);
        const XcbPtr<xcb_randr_get_screen_resources_current_reply_t> res {
            d.m_api_p->randr_get_screen_resources_current_reply(d.m_connection, res_cookie, nullptr)};
        if (res) {
            const auto prim_cookie = d.m_api_p->randr_get_output_primary(d.m_connection, d.m_screen->root);
            const XcbPtr<xcb_randr_get_output_primary_reply_t> prim {
                d.m_api_p->randr_get_output_primary_reply(d.m_connection, prim_cookie, nullptr)};
            const xcb_randr_output_t primary_output = prim ? prim->output : k_xcb_none;

            const auto * outputs = d.m_api_p->randr_get_screen_resources_current_outputs(res.get());
            const int output_count = d.m_api_p->randr_get_screen_resources_current_outputs_length(res.get());
            const auto * modes = d.m_api_p->randr_get_screen_resources_current_modes(res.get());
            const int mode_count = d.m_api_p->randr_get_screen_resources_current_modes_length(res.get());
            const std::span<const xcb_randr_mode_info_t> mode_span {modes, mode_count > 0 ? static_cast<std::size_t>(mode_count) : 0u};

            std::size_t total = 0u;
            for (int i = 0; i < output_count; ++i) {
                const auto oinfo_cookie = d.m_api_p->randr_get_output_info(d.m_connection, outputs[i], res->config_timestamp);
                const XcbPtr<xcb_randr_get_output_info_reply_t> oinfo {
                    d.m_api_p->randr_get_output_info_reply(d.m_connection, oinfo_cookie, nullptr)};
                if (not oinfo or oinfo->connection != k_xcb_randr_connection_connected or oinfo->crtc == k_xcb_none) { continue; }
                const auto crtc_cookie = d.m_api_p->randr_get_crtc_info(d.m_connection, oinfo->crtc, res->config_timestamp);
                const XcbPtr<xcb_randr_get_crtc_info_reply_t> crtc {
                    d.m_api_p->randr_get_crtc_info_reply(d.m_connection, crtc_cookie, nullptr)};
                if (not crtc or crtc->width == 0u or crtc->height == 0u) { continue; }

                if (total < out.size()) {
                    float hz = 60.0f;
                    if (const auto it = stdr::find_if(mode_span, [&](const auto & m) noexcept { return m.id == crtc->mode; }); it != mode_span.end()) {
                        hz = mode_refresh_hz(*it);
                    }
                    const bool is_prim = (primary_output != k_xcb_none) ? (outputs[i] == primary_output) : (total == 0u);
                    const Position origin {crtc->x, crtc->y};
                    const PixelSize px {crtc->width, crtc->height};
                    out[total] = DisplayInfo {
                        .m_id = static_cast<std::uint32_t>(total),
                        .m_origin = origin,
                        .m_pixel_size = px,
                        .m_work_origin = (is_prim and has_workarea) ? work_origin : origin,
                        .m_work_size = (is_prim and has_workarea) ? work_size : px,
                        .m_scale = scale,
                        .m_refresh_rate_hz = hz,
                        .m_is_primary = is_prim,
                    };
                }
                ++total;
            }
            if (total > 0u) { return total; }
        }
    }

    if (not out.empty()) {
        const PixelSize px {d.m_screen->width_in_pixels, d.m_screen->height_in_pixels};
        out[0] = DisplayInfo {
            .m_id = 0u,
            .m_origin = {0, 0},
            .m_pixel_size = px,
            .m_work_origin = has_workarea ? work_origin : Position {0, 0},
            .m_work_size = has_workarea ? work_size : px,
            .m_scale = scale,
            .m_refresh_rate_hz = 60.0f,
            .m_is_primary = true,
        };
    }
    return 1u;
}

XcbWindowData * find_window_by_xid(XcbDisplayData & d, xcb_window_t xwin) noexcept
{
    const std::size_t max_slots = d.m_host.getMaxWindowCount();
    for (std::size_t i = 0; i < max_slots; ++i) {
        const auto slot_idx = static_cast<std::uint32_t>(i);
        if (not is_valid(d.m_host.getSlotWindowId(slot_idx))) { continue; }
        if (auto * storage = d.m_host.getWindowStorage(slot_idx)) {
            auto & win = as_win(*storage);
            if (win.m_native_window == xwin) { return &win; }
        }
    }
    return nullptr;
}

XcbWindowData * find_focused_window(XcbDisplayData & d) noexcept
{
    if (not is_valid(d.m_focused_window_id)) { return nullptr; }
    if (d.m_host.getSlotWindowId(d.m_focused_slot_index) != d.m_focused_window_id) { return nullptr; }
    auto * storage = d.m_host.getWindowStorage(d.m_focused_slot_index);
    return storage ? &as_win(*storage) : nullptr;
}

void publish_state(XcbWindowData & win) noexcept
{
    if (win.m_host) { win.m_host.storeWindowState(win.m_slot_index, win.m_state); }
}

void emit_event(XcbWindowData & win, EventPayload payload) noexcept
{
    if (win.m_host) { win.m_host.pushEvent(Event {.m_window_id = win.m_id, .m_payload = payload}); }
}

constexpr KeyModFlags translate_xcb_mods(std::uint16_t state) noexcept
{
    KeyModFlags mods = KeyModFlags::eNone;
    if (state & k_xcb_mod_mask_shift) { mods |= KeyModFlags::eShift; }
    if (state & k_xcb_mod_mask_control) { mods |= KeyModFlags::eControl; }
    if (state & k_xcb_mod_mask_1) { mods |= KeyModFlags::eAlt; }
    if (state & k_xcb_mod_mask_4) { mods |= KeyModFlags::eSuper; }
    if (state & k_xcb_mod_mask_lock) { mods |= KeyModFlags::eCapsLock; }
    if (state & k_xcb_mod_mask_2) { mods |= KeyModFlags::eNumLock; }
    return mods;
}

void apply_size_hints(const XcbDisplayData & d, const XcbWindowData & win) noexcept
{
    std::array<std::uint32_t, 18> hints {};
    std::uint32_t flags = 0u;
    if (not win.m_resizable) {
        flags |= (1u << 4) | (1u << 5); // PMinSize | PMaxSize
        hints[5] = win.m_state.m_pixel_size.m_width;
        hints[6] = win.m_state.m_pixel_size.m_height;
        hints[7] = win.m_state.m_pixel_size.m_width;
        hints[8] = win.m_state.m_pixel_size.m_height;
    } else {
        const float scale = d.m_dpi_scale;
        if (not win.m_min_size.isEmpty()) {
            flags |= (1u << 4);
            hints[5] = scale_logical_to_pixel(win.m_min_size.m_width, scale);
            hints[6] = scale_logical_to_pixel(win.m_min_size.m_height, scale);
        }
        if (not win.m_max_size.isEmpty()) {
            flags |= (1u << 5);
            hints[7] = scale_logical_to_pixel(win.m_max_size.m_width, scale);
            hints[8] = scale_logical_to_pixel(win.m_max_size.m_height, scale);
        }
    }
    hints[0] = flags;
    d.m_api_p->change_property(d.m_connection, k_xcb_prop_mode_replace, win.m_native_window, k_xcb_atom_wm_normal_hints, k_xcb_atom_wm_size_hints, 32u, static_cast<std::uint32_t>(hints.size()), hints.data());
}

void apply_borderless_hint(const XcbDisplayData & d, const XcbWindowData & win) noexcept
{
    if (d.m_atom_motif_wm_hints == k_xcb_none) { return; }
    const MotifWmHints hints {.m_flags = 2u, .m_decorations = win.m_borderless ? 0u : 1u};
    d.m_api_p->change_property(d.m_connection, k_xcb_prop_mode_replace, win.m_native_window, d.m_atom_motif_wm_hints, d.m_atom_motif_wm_hints, 32u, 5u, &hints);
}

void send_net_wm_state(const XcbDisplayData & d, xcb_window_t xwin, std::uint32_t action, xcb_atom_t prop1, xcb_atom_t prop2 = k_xcb_none) noexcept
{
    if (d.m_atom_net_wm_state == k_xcb_none or prop1 == k_xcb_none) { return; }
    xcb_client_message_event_t msg {};
    msg.response_type = k_xcb_client_message;
    msg.format = 32u;
    msg.window = xwin;
    msg.type = d.m_atom_net_wm_state;
    msg.data.data32[0] = action;
    msg.data.data32[1] = prop1;
    msg.data.data32[2] = prop2;
    msg.data.data32[3] = 1u; // Source indication: normal application
    d.m_api_p->send_event(d.m_connection, 0u, d.m_screen->root, k_xcb_event_mask_substructure_redirect | k_xcb_event_mask_substructure_notify, reinterpret_cast<const char *>(&msg));
}

void set_cursor_visible(XcbDisplayData & d, XcbWindowData & win, bool visible) noexcept
{
    const bool want_hidden = not visible;
    if (want_hidden == win.m_cursor_hidden) { return; }
    if (d.m_xfixes_ready) {
        if (want_hidden) { d.m_api_p->xfixes_hide_cursor(d.m_connection, win.m_native_window); }
        else { d.m_api_p->xfixes_show_cursor(d.m_connection, win.m_native_window); }
    } else if (d.m_blank_cursor != k_xcb_none) {
        const std::uint32_t cursor_val = want_hidden ? d.m_blank_cursor : k_xcb_none;
        d.m_api_p->change_window_attributes(d.m_connection, win.m_native_window, k_xcb_cw_cursor, &cursor_val);
    }
    win.m_cursor_hidden = want_hidden;
}

void warp_pointer_to_center(XcbDisplayData & d, XcbWindowData & win) noexcept
{
    const auto cx = static_cast<std::int16_t>(std::max<std::uint32_t>(1u, win.m_state.m_pixel_size.m_width / 2u));
    const auto cy = static_cast<std::int16_t>(std::max<std::uint32_t>(1u, win.m_state.m_pixel_size.m_height / 2u));
    win.m_warp_x = cx;
    win.m_warp_y = cy;
    win.m_suppress_warp = true;
    d.m_api_p->warp_pointer(d.m_connection, k_xcb_none, win.m_native_window, 0, 0, 0u, 0u, cx, cy);
}

void sync_cursor_capture(XcbDisplayData & d, XcbWindowData & win) noexcept
{
    const bool active = win.m_state.m_focused and win.m_state.m_visible and not win.m_state.m_minimized;
    const CursorMode mode = win.m_state.m_cursor_mode;
    const bool need_hide = active and (mode == CursorMode::eHidden or mode == CursorMode::eLocked);
    const bool need_grab = active and (mode == CursorMode::eConfined or mode == CursorMode::eLocked);

    set_cursor_visible(d, win, not need_hide);

    if (need_grab and not win.m_pointer_grabbed) {
        const std::uint16_t mask = static_cast<std::uint16_t>(
            k_xcb_event_mask_button_press | k_xcb_event_mask_button_release | k_xcb_event_mask_pointer_motion);
        const auto cookie = d.m_api_p->grab_pointer(
            d.m_connection, 1u, win.m_native_window, mask, k_xcb_grab_mode_async, k_xcb_grab_mode_async,
            win.m_native_window, need_hide ? d.m_blank_cursor : k_xcb_none, k_xcb_current_time);
        const XcbPtr<xcb_grab_pointer_reply_t> reply {d.m_api_p->grab_pointer_reply(d.m_connection, cookie, nullptr)};
        if (reply and reply->status == k_xcb_grab_status_success) {
            win.m_pointer_grabbed = true;
            if (mode == CursorMode::eLocked and not d.m_xinput_ready) { warp_pointer_to_center(d, win); }
        }
    } else if (not need_grab and win.m_pointer_grabbed) {
        d.m_api_p->ungrab_pointer(d.m_connection, k_xcb_current_time);
        win.m_pointer_grabbed = false;
        win.m_suppress_warp = false;
    }
    d.m_api_p->flush(d.m_connection);
}

void sync_net_wm_state(XcbDisplayData & d, XcbWindowData & win) noexcept
{
    if (d.m_atom_net_wm_state == k_xcb_none) { return; }
    const auto cookie = d.m_api_p->get_property(d.m_connection, 0u, win.m_native_window, d.m_atom_net_wm_state, k_xcb_atom_atom, 0u, 32u);
    const XcbPtr<xcb_get_property_reply_t> reply {d.m_api_p->get_property_reply(d.m_connection, cookie, nullptr)};
    if (not reply or reply->format != 32u) { return; }
    const auto * atoms = static_cast<const xcb_atom_t *>(d.m_api_p->get_property_value(reply.get()));
    const int byte_len = d.m_api_p->get_property_value_length(reply.get());
    const std::span<const xcb_atom_t> atom_span {atoms, byte_len > 0 ? static_cast<std::size_t>(byte_len) / sizeof(xcb_atom_t) : 0u};

    const bool has_hidden = stdr::contains(atom_span, d.m_atom_net_wm_state_hidden);
    const bool has_max_v = stdr::contains(atom_span, d.m_atom_net_wm_state_maximized_vert);
    const bool has_max_h = stdr::contains(atom_span, d.m_atom_net_wm_state_maximized_horz);
    const bool has_full = stdr::contains(atom_span, d.m_atom_net_wm_state_fullscreen);

    const bool prev_min = win.m_state.m_minimized;
    const bool prev_max = win.m_state.m_maximized;
    const bool now_min = has_hidden;
    const bool now_max = has_max_v and has_max_h;

    win.m_state.m_minimized = now_min;
    win.m_state.m_maximized = now_max;
    win.m_state.m_fullscreen = has_full;
    publish_state(win);

    if (now_min and not prev_min) {
        emit_event(win, MinimizedEvent {});
        sync_cursor_capture(d, win);
    } else if (now_max and not prev_max) {
        emit_event(win, MaximizedEvent {});
        if (prev_min) { sync_cursor_capture(d, win); }
    } else if (not now_min and not now_max and (prev_min or prev_max)) {
        emit_event(win, RestoredEvent {});
        if (prev_min) { sync_cursor_capture(d, win); }
    }
}

xcb_generic_event_t * pop_next_xcb_event(XcbDisplayData & d) noexcept
{
    if (d.m_peeked_event) {
        auto * ev = d.m_peeked_event;
        d.m_peeked_event = nullptr;
        return ev;
    }
    return d.m_api_p->poll_for_event(d.m_connection);
}

void handle_xinput_raw_motion(XcbDisplayData & d, const xcb_input_raw_motion_event_t & raw) noexcept
{
    auto * win = find_focused_window(d);
    if (not win or win->m_state.m_cursor_mode != CursorMode::eLocked) { return; }
    const auto * mask = d.m_api_p->input_raw_motion_valuator_mask(&raw);
    const int mask_len = d.m_api_p->input_raw_motion_valuator_mask_length(&raw);
    const auto * vals = d.m_api_p->input_raw_motion_axisvalues_raw(&raw);
    const int val_len = d.m_api_p->input_raw_motion_axisvalues_raw_length(&raw);
    if (not mask or mask_len <= 0 or not vals or val_len <= 0) { return; }

    float dx = 0.0f;
    float dy = 0.0f;
    int val_idx = 0;
    const std::uint32_t m0 = mask[0];
    if (m0 & (1u << 0)) {
        if (val_idx < val_len) {
            dx = static_cast<float>(vals[val_idx].integral) + static_cast<float>(vals[val_idx].frac) / 4294967296.0f;
        }
        ++val_idx;
    }
    if (m0 & (1u << 1)) {
        if (val_idx < val_len) {
            dy = static_cast<float>(vals[val_idx].integral) + static_cast<float>(vals[val_idx].frac) / 4294967296.0f;
        }
    }
    if (dx != 0.0f or dy != 0.0f) {
        emit_event(*win, RawMouseDeltaEvent {.m_delta_x = dx, .m_delta_y = dy, .m_buttons = win->m_mouse_buttons});
    }
}

void dispatch_xcb_event(XcbDisplayData & d, XcbPtr<xcb_generic_event_t> ev) noexcept
{
    const std::uint8_t type = ev->response_type & 0x7Fu;
    switch (type) {
        case k_xcb_key_press: {
            const auto & kp = *reinterpret_cast<const xcb_key_press_event_t *>(ev.get());
            if (auto * win = find_window_by_xid(d, kp.event)) {
                const std::uint32_t sc = kp.detail >= 8u ? static_cast<std::uint32_t>(kp.detail - 8u) : 0u;
                const KeyCode code = evdev_to_key_code(sc);
                const KeyModFlags mods = translate_xcb_mods(kp.state);
                emit_event(*win, KeyPressedEvent {.m_native_scancode = sc, .m_key = code, .m_mods = mods});
                if (const char ch = linux_detail::key_code_to_ascii(code, mods); ch != '\0') {
                    TextInputEvent tev {};
                    tev.m_utf8[0] = ch;
                    tev.m_length = 1u;
                    emit_event(*win, tev);
                }
            }
        } break;
        case k_xcb_key_release: {
            const auto & kr = *reinterpret_cast<const xcb_key_release_event_t *>(ev.get());
            auto * win = find_window_by_xid(d, kr.event);
            // X11 signals auto-repeat via KeyRelease + immediate KeyPress sharing identical detail and timestamp.
            if (auto * next_ev = d.m_api_p->poll_for_queued_event(d.m_connection)) {
                const std::uint8_t next_type = next_ev->response_type & 0x7Fu;
                const auto & next_kp = *reinterpret_cast<const xcb_key_press_event_t *>(next_ev);
                if (next_type == k_xcb_key_press and next_kp.detail == kr.detail and next_kp.time == kr.time and next_kp.event == kr.event) {
                    std::free(next_ev);
                    if (win) {
                        const std::uint32_t sc = kr.detail >= 8u ? static_cast<std::uint32_t>(kr.detail - 8u) : 0u;
                        const KeyCode code = evdev_to_key_code(sc);
                        const KeyModFlags mods = translate_xcb_mods(kr.state);
                        emit_event(*win, KeyRepeatEvent {.m_native_scancode = sc, .m_key = code, .m_mods = mods});
                        if (const char ch = linux_detail::key_code_to_ascii(code, mods); ch != '\0') {
                            TextInputEvent tev {};
                            tev.m_utf8[0] = ch;
                            tev.m_length = 1u;
                            emit_event(*win, tev);
                        }
                    }
                    break;
                }
                d.m_peeked_event = next_ev;
            }
            if (win) {
                const std::uint32_t sc = kr.detail >= 8u ? static_cast<std::uint32_t>(kr.detail - 8u) : 0u;
                emit_event(*win, KeyReleasedEvent {.m_native_scancode = sc, .m_key = evdev_to_key_code(sc), .m_mods = translate_xcb_mods(kr.state)});
            }
        } break;
        case k_xcb_button_press:
        case k_xcb_button_release: {
            const bool pressed = (type == k_xcb_button_press);
            const auto & bp = *reinterpret_cast<const xcb_button_press_event_t *>(ev.get());
            auto * win = find_window_by_xid(d, bp.event);
            if (not win) { break; }
            const KeyModFlags mods = translate_xcb_mods(bp.state);
            // X11 encodes wheel scrolling as buttons 4 (up), 5 (down), 6 (left), 7 (right).
            if (bp.detail >= 4u and bp.detail <= 7u) {
                if (not pressed) { break; }
                float dx = 0.0f;
                float dy = 0.0f;
                switch (bp.detail) {
                    case 4u: { dy = 1.0f; } break;
                    case 5u: { dy = -1.0f; } break;
                    case 6u: { dx = -1.0f; } break;
                    case 7u: { dx = 1.0f; } break;
                    default: break;
                }
                emit_event(*win, MouseScrollEvent {.m_delta_x = dx, .m_delta_y = dy, .m_mods = mods, .m_mode = ScrollMode::eLines});
                break;
            }
            MouseButton btn = MouseButton::eLeft;
            switch (bp.detail) {
                case 1u: { btn = MouseButton::eLeft; } break;
                case 2u: { btn = MouseButton::eMiddle; } break;
                case 3u: { btn = MouseButton::eRight; } break;
                case 8u: { btn = MouseButton::eX1; } break;
                case 9u: { btn = MouseButton::eX2; } break;
                default: { return; }
            }
            const MouseButtonFlags bit = to_mouse_button_flag(btn);
            if (pressed) { win->m_mouse_buttons |= bit; }
            else { win->m_mouse_buttons &= ~bit; }
            const float x = static_cast<float>(bp.event_x);
            const float y = static_cast<float>(bp.event_y);
            if (pressed) {
                emit_event(*win, MouseButtonPressedEvent {.m_x = x, .m_y = y, .m_mods = mods, .m_button = btn, .m_buttons = win->m_mouse_buttons});
            } else {
                emit_event(*win, MouseButtonReleasedEvent {.m_x = x, .m_y = y, .m_mods = mods, .m_button = btn, .m_buttons = win->m_mouse_buttons});
            }
        } break;
        case k_xcb_motion_notify: {
            const auto & mn = *reinterpret_cast<const xcb_motion_notify_event_t *>(ev.get());
            auto * win = find_window_by_xid(d, mn.event);
            if (not win) { break; }
            if (win->m_state.m_cursor_mode == CursorMode::eLocked and win->m_state.m_focused) {
                if (d.m_xinput_ready) { break; } // XI_RawMotion delivers raw relative deltas.
                if (win->m_suppress_warp and mn.event_x == win->m_warp_x and mn.event_y == win->m_warp_y) {
                    win->m_suppress_warp = false;
                    break;
                }
                const float dx = static_cast<float>(mn.event_x - win->m_warp_x);
                const float dy = static_cast<float>(mn.event_y - win->m_warp_y);
                if (dx != 0.0f or dy != 0.0f) {
                    emit_event(*win, RawMouseDeltaEvent {.m_delta_x = dx, .m_delta_y = dy, .m_buttons = win->m_mouse_buttons});
                    warp_pointer_to_center(d, *win);
                    d.m_api_p->flush(d.m_connection);
                }
                break;
            }
            const float x = static_cast<float>(mn.event_x);
            const float y = static_cast<float>(mn.event_y);
            const float dx = win->m_has_last_mouse ? (x - win->m_last_mouse_x) : 0.0f;
            const float dy = win->m_has_last_mouse ? (y - win->m_last_mouse_y) : 0.0f;
            win->m_last_mouse_x = x;
            win->m_last_mouse_y = y;
            win->m_has_last_mouse = true;
            emit_event(*win, PointerMoveEvent {.m_x = x, .m_y = y, .m_delta_x = dx, .m_delta_y = dy, .m_buttons = win->m_mouse_buttons});
        } break;
        case k_xcb_enter_notify: {
            const auto & en = *reinterpret_cast<const xcb_enter_notify_event_t *>(ev.get());
            if (en.mode == k_xcb_notify_mode_normal) {
                if (auto * win = find_window_by_xid(d, en.event)) {
                    win->m_has_last_mouse = false;
                    emit_event(*win, PointerEnterEvent {});
                }
            }
        } break;
        case k_xcb_leave_notify: {
            const auto & ln = *reinterpret_cast<const xcb_leave_notify_event_t *>(ev.get());
            if (ln.mode == k_xcb_notify_mode_normal) {
                if (auto * win = find_window_by_xid(d, ln.event)) {
                    win->m_has_last_mouse = false;
                    emit_event(*win, PointerLeaveEvent {});
                }
            }
        } break;
        case k_xcb_focus_in: {
            const auto & fi = *reinterpret_cast<const xcb_focus_in_event_t *>(ev.get());
            if (fi.mode != k_xcb_notify_mode_normal or fi.detail == k_xcb_notify_detail_inferior) { break; }
            if (auto * win = find_window_by_xid(d, fi.event)) {
                d.m_focused_slot_index = win->m_slot_index;
                d.m_focused_window_id = win->m_id;
                if (not win->m_state.m_focused) {
                    win->m_state.m_focused = true;
                    publish_state(*win);
                    emit_event(*win, FocusGainedEvent {});
                }
                sync_cursor_capture(d, *win);
            }
        } break;
        case k_xcb_focus_out: {
            const auto & fo = *reinterpret_cast<const xcb_focus_out_event_t *>(ev.get());
            if (fo.mode != k_xcb_notify_mode_normal or fo.detail == k_xcb_notify_detail_inferior) { break; }
            if (auto * win = find_window_by_xid(d, fo.event)) {
                if (d.m_focused_window_id == win->m_id) { d.m_focused_window_id = WindowId::eInvalid; }
                win->m_mouse_buttons = MouseButtonFlags::eNone;
                if (win->m_state.m_focused) {
                    win->m_state.m_focused = false;
                    publish_state(*win);
                    sync_cursor_capture(d, *win);
                    emit_event(*win, FocusLostEvent {});
                }
            }
        } break;
        case k_xcb_configure_notify: {
            const auto & cn = *reinterpret_cast<const xcb_configure_notify_event_t *>(ev.get());
            auto * win = find_window_by_xid(d, cn.window);
            if (not win) { break; }
            Position pos {cn.x, cn.y};
            const bool synthetic = (ev->response_type & 0x80u) != 0u;
            if (not synthetic) {
                const auto tc_cookie = d.m_api_p->translate_coordinates(d.m_connection, win->m_native_window, d.m_screen->root, 0, 0);
                const XcbPtr<xcb_translate_coordinates_reply_t> tc {
                    d.m_api_p->translate_coordinates_reply(d.m_connection, tc_cookie, nullptr)};
                if (tc) { pos = {tc->dst_x, tc->dst_y}; }
            }
            const bool pos_changed = (pos != win->m_state.m_position);
            const PixelSize new_px {cn.width, cn.height};
            const bool size_changed = (new_px != win->m_state.m_pixel_size) and not new_px.isEmpty();
            if (pos_changed) { win->m_state.m_position = pos; }
            if (size_changed) {
                win->m_state.m_pixel_size = new_px;
                win->m_state.m_logical_size = {
                    scale_pixel_to_logical(new_px.m_width, d.m_dpi_scale),
                    scale_pixel_to_logical(new_px.m_height, d.m_dpi_scale),
                };
                ++win->m_state.m_resize_epoch;
            }
            if (pos_changed or size_changed) { publish_state(*win); }
            if (pos_changed) { emit_event(*win, MoveEvent {.m_position = pos}); }
            if (size_changed) {
                const ResizeEvent rev {
                    .m_pixel_size = win->m_state.m_pixel_size,
                    .m_logical_size = win->m_state.m_logical_size,
                    .m_epoch = win->m_state.m_resize_epoch,
                };
                emit_event(*win, rev);
                win->m_host.notifyLiveResize(win->m_id, rev);
            }
        } break;
        case k_xcb_map_notify: {
            const auto & mn = *reinterpret_cast<const xcb_map_notify_event_t *>(ev.get());
            if (auto * win = find_window_by_xid(d, mn.window)) {
                win->m_state.m_visible = true;
                publish_state(*win);
            }
        } break;
        case k_xcb_unmap_notify: {
            const auto & un = *reinterpret_cast<const xcb_unmap_notify_event_t *>(ev.get());
            if (auto * win = find_window_by_xid(d, un.window)) {
                win->m_state.m_visible = false;
                publish_state(*win);
                sync_cursor_capture(d, *win);
            }
        } break;
        case k_xcb_property_notify: {
            const auto & pn = *reinterpret_cast<const xcb_property_notify_event_t *>(ev.get());
            if (pn.atom == d.m_atom_net_wm_state) {
                if (auto * win = find_window_by_xid(d, pn.window)) { sync_net_wm_state(d, *win); }
            }
        } break;
        case k_xcb_client_message: {
            const auto & cm = *reinterpret_cast<const xcb_client_message_event_t *>(ev.get());
            if (cm.type == d.m_atom_wm_protocols and cm.data.data32[0] == d.m_atom_wm_delete_window) {
                if (auto * win = find_window_by_xid(d, cm.window)) {
                    win->m_state.m_close_requested = true;
                    publish_state(*win);
                    emit_event(*win, CloseRequestedEvent {});
                }
            }
        } break;
        case k_xcb_ge_generic: {
            const auto & ge = *reinterpret_cast<const xcb_ge_generic_event_t *>(ev.get());
            if (d.m_xinput_ready and ge.extension == d.m_xinput_opcode and ge.event_type == k_xcb_xi_raw_motion) {
                handle_xinput_raw_motion(d, *reinterpret_cast<const xcb_input_raw_motion_event_t *>(ev.get()));
            }
        } break;
        default: break;
    }
}

} // namespace

std::error_code display_init(LinuxDisplayStorage & storage, DisplayHost host) noexcept
{
    const auto & api = load_xcb_api();
    if (not api.m_loaded) { return make_error_code(errc::platform_init_failed); }

    auto * d = ::new (storage.m_backend_storage) XcbDisplayData {};
    d->m_api_p = &api;
    d->m_host = host;
    if (not d->m_wake_event_fd.open()) {
        d->~XcbDisplayData();
        return make_error_code(errc::platform_init_failed);
    }

    int screen_idx = 0;
    d->m_connection = api.connect(nullptr, &screen_idx);
    if (not d->m_connection or api.connection_has_error(d->m_connection)) {
        if (d->m_connection) { api.disconnect(d->m_connection); }
        d->m_wake_event_fd.close();
        d->~XcbDisplayData();
        return make_error_code(errc::platform_init_failed);
    }

    auto iter = api.setup_roots_iterator(api.get_setup(d->m_connection));
    for (int i = 0; i < screen_idx and iter.rem > 0; ++i) { api.screen_next(&iter); }
    d->m_screen = iter.data;
    if (not d->m_screen) {
        api.disconnect(d->m_connection);
        d->m_wake_event_fd.close();
        d->~XcbDisplayData();
        return make_error_code(errc::platform_init_failed);
    }

    d->m_atom_utf8_string = intern_atom(api, d->m_connection, "UTF8_STRING");
    d->m_atom_wm_protocols = intern_atom(api, d->m_connection, "WM_PROTOCOLS");
    d->m_atom_wm_delete_window = intern_atom(api, d->m_connection, "WM_DELETE_WINDOW");
    d->m_atom_net_wm_name = intern_atom(api, d->m_connection, "_NET_WM_NAME");
    d->m_atom_net_wm_state = intern_atom(api, d->m_connection, "_NET_WM_STATE");
    d->m_atom_net_wm_state_fullscreen = intern_atom(api, d->m_connection, "_NET_WM_STATE_FULLSCREEN");
    d->m_atom_net_wm_state_maximized_vert = intern_atom(api, d->m_connection, "_NET_WM_STATE_MAXIMIZED_VERT");
    d->m_atom_net_wm_state_maximized_horz = intern_atom(api, d->m_connection, "_NET_WM_STATE_MAXIMIZED_HORZ");
    d->m_atom_net_wm_state_hidden = intern_atom(api, d->m_connection, "_NET_WM_STATE_HIDDEN");
    d->m_atom_net_active_window = intern_atom(api, d->m_connection, "_NET_ACTIVE_WINDOW");
    d->m_atom_net_workarea = intern_atom(api, d->m_connection, "_NET_WORKAREA");
    d->m_atom_motif_wm_hints = intern_atom(api, d->m_connection, "_MOTIF_WM_HINTS");
    d->m_atom_resource_manager = intern_atom(api, d->m_connection, "RESOURCE_MANAGER");
    d->m_dpi_scale = query_xft_dpi_scale(*d);

    // Build a 1x1 transparent cursor for fallback hiding & locked pointer grabs.
    const xcb_pixmap_t blank_pm = api.generate_id(d->m_connection);
    d->m_blank_cursor = api.generate_id(d->m_connection);
    api.create_pixmap(d->m_connection, 1u, blank_pm, d->m_screen->root, 1u, 1u);
    api.create_cursor(d->m_connection, d->m_blank_cursor, blank_pm, blank_pm, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u);
    api.free_pixmap(d->m_connection, blank_pm);

    if (api.m_has_xfixes) {
        const auto c = api.xfixes_query_version(d->m_connection, 4u, 0u);
        const XcbPtr<xcb_xfixes_query_version_reply_t> r {api.xfixes_query_version_reply(d->m_connection, c, nullptr)};
        d->m_xfixes_ready = (r != nullptr);
    }

    if (api.m_has_xinput and api.xinput_id) {
        const auto * ext = api.get_extension_data(d->m_connection, api.xinput_id);
        if (ext and ext->present) {
            const auto c = api.input_xi_query_version(d->m_connection, 2u, 0u);
            const XcbPtr<xcb_input_xi_query_version_reply_t> r {api.input_xi_query_version_reply(d->m_connection, c, nullptr)};
            if (r and r->major_version >= 2u) {
                d->m_xinput_ready = true;
                d->m_xinput_opcode = ext->major_opcode;
                struct {
                    xcb_input_event_mask_t head;
                    std::uint32_t mask;
                } xi_mask {{k_xcb_xi_all_master_devices, 1u}, 1u << k_xcb_xi_raw_motion};
                api.input_xi_select_events(d->m_connection, d->m_screen->root, 1u, &xi_mask.head);
            }
        }
    }

    api.flush(d->m_connection);
    return {};
}

void display_shutdown(LinuxDisplayStorage & storage, DisplayHost) noexcept
{
    auto & d = as_disp(storage);
    if (d.m_peeked_event) {
        std::free(d.m_peeked_event);
        d.m_peeked_event = nullptr;
    }
    if (d.m_connection) {
        if (d.m_blank_cursor != k_xcb_none) { d.m_api_p->free_cursor(d.m_connection, d.m_blank_cursor); }
        d.m_api_p->disconnect(d.m_connection);
        d.m_connection = nullptr;
    }
    d.m_wake_event_fd.close();
    d.~XcbDisplayData();
}

std::expected<DisplayInfo, std::error_code> get_primary_display(const LinuxDisplayStorage & storage) noexcept
{
    std::array<DisplayInfo, 16> displays {};
    const std::size_t total = enumerate_displays(as_disp(storage), displays);
    const std::size_t filled = std::min(total, displays.size());
    if (filled == 0u) { return make_fallback_display_info(); }
    const auto span = std::span<const DisplayInfo> {displays.data(), filled};
    const auto it = stdr::find_if(span, &DisplayInfo::isPrimary);
    return it != span.end() ? *it : span.front();
}

std::size_t get_display_count(const LinuxDisplayStorage & storage) noexcept
{
    return enumerate_displays(as_disp(storage), {});
}

std::expected<DisplayInfo, std::error_code> get_display(const LinuxDisplayStorage & storage, std::size_t index) noexcept
{
    std::array<DisplayInfo, 16> displays {};
    const std::size_t total = enumerate_displays(as_disp(storage), displays);
    const std::size_t filled = std::min(total, displays.size());
    if (index >= filled) { return std::unexpected(make_error_code(errc::invalid_argument)); }
    return displays[index];
}

std::span<DisplayInfo> query_displays(const LinuxDisplayStorage & storage, std::span<DisplayInfo> out) noexcept
{
    const std::size_t total = enumerate_displays(as_disp(storage), out);
    return out.first(std::min(total, out.size()));
}

StepReport drive_one(LinuxDisplayStorage & storage, DisplayHost host) noexcept
{
    auto & d = as_disp(storage);
    if (not d.m_connection or d.m_api_p->connection_has_error(d.m_connection)) {
        return StepReport::make_from_error_code(make_error_code(errc::platform_init_failed));
    }
    d.m_api_p->flush(d.m_connection);
    if (XcbPtr<xcb_generic_event_t> ev {pop_next_xcb_event(d)}) {
        dispatch_xcb_event(d, std::move(ev));
        return StepReport::make_from_succeeded(1u);
    }
    if (host.consumeWakeFlag()) { d.m_wake_event_fd.drain(); }
    return StepReport::make_from_idle();
}

StepReport pump_events(LinuxDisplayStorage & storage, DisplayHost host, std::size_t max_count) noexcept
{
    auto & d = as_disp(storage);
    if (not d.m_connection or d.m_api_p->connection_has_error(d.m_connection)) {
        return StepReport::make_from_error_code(make_error_code(errc::platform_init_failed));
    }
    d.m_api_p->flush(d.m_connection);
    std::uint64_t processed = 0u;
    while (max_count == 0u or processed < max_count) {
        XcbPtr<xcb_generic_event_t> ev {pop_next_xcb_event(d)};
        if (not ev) { break; }
        dispatch_xcb_event(d, std::move(ev));
        ++processed;
    }
    if (host.consumeWakeFlag()) { d.m_wake_event_fd.drain(); }
    return processed > 0u ? StepReport::make_from_succeeded(processed) : StepReport::make_from_idle();
}

std::error_code wait_until(LinuxDisplayStorage & storage, DisplayHost host, clock_t::time_point deadline) noexcept
{
    auto & d = as_disp(storage);
    if (not d.m_connection or d.m_api_p->connection_has_error(d.m_connection)) { return make_error_code(errc::platform_init_failed); }
    if (host.consumeWakeFlag()) { d.m_wake_event_fd.drain(); return {}; }
    if (d.m_peeked_event) { return {}; }
    if (auto * queued = d.m_api_p->poll_for_queued_event(d.m_connection)) {
        d.m_peeked_event = queued;
        return {};
    }
    d.m_api_p->flush(d.m_connection);

    std::array<pollfd, 2> fds {{
        {.fd = d.m_api_p->get_file_descriptor(d.m_connection), .events = POLLIN, .revents = 0},
        {.fd = d.m_wake_event_fd.getFd(), .events = POLLIN, .revents = 0},
    }};
    const int timeout_ms = compute_poll_timeout_ms(deadline);
    int ret = 0;
    do { ret = ::poll(fds.data(), fds.size(), timeout_ms); } while (ret < 0 and errno == EINTR);
    if (ret < 0) { return make_error_code(errc::platform_init_failed); }
    if (fds[1].revents & POLLIN) {
        d.m_wake_event_fd.drain();
        (void)host.consumeWakeFlag();
    }
    return {};
}

bool has_pending_os_events(const LinuxDisplayStorage & storage) noexcept
{
    const auto & d = as_disp(storage);
    if (not d.m_connection) { return false; }
    if (d.m_peeked_event != nullptr) { return true; }
    pollfd pfd {.fd = d.m_api_p->get_file_descriptor(d.m_connection), .events = POLLIN, .revents = 0};
    return ::poll(&pfd, 1u, 0) > 0;
}

void wake(LinuxDisplayStorage & storage) noexcept
{
    as_disp(storage).m_wake_event_fd.signal();
}

std::error_code window_create(
    LinuxDisplayStorage & display, PlatformWindowStorage & win_storage, DisplayHost host,
    std::uint32_t slot_index, WindowId id, const WindowOptions & options,
    win::platform::XcbWindowHandle & out_handle, WindowStateSnapshot & out_initial_state) noexcept
{
    auto & d = as_disp(display);
    if (not d.m_connection or not d.m_screen) { return make_error_code(errc::platform_init_failed); }

    const DisplayInfo primary = get_primary_display(display).value_or(make_fallback_display_info());
    const LogicalSize logical_size = resolve_initial_logical_size(options, primary);
    const PixelSize pixel_size {
        scale_logical_to_pixel(logical_size.m_width, d.m_dpi_scale),
        scale_logical_to_pixel(logical_size.m_height, d.m_dpi_scale),
    };
    const Position pos = options.getPosition().value_or(Position {
        primary.m_work_origin.m_x + static_cast<std::int32_t>(std::max<std::int64_t>(0, (static_cast<std::int64_t>(primary.m_work_size.m_width) - pixel_size.m_width) / 2)),
        primary.m_work_origin.m_y + static_cast<std::int32_t>(std::max<std::int64_t>(0, (static_cast<std::int64_t>(primary.m_work_size.m_height) - pixel_size.m_height) / 2)),
    });

    const xcb_window_t xwin = d.m_api_p->generate_id(d.m_connection);
    const std::uint32_t value_mask = k_xcb_cw_back_pixel | k_xcb_cw_event_mask;
    const std::array<std::uint32_t, 2> value_list {
        d.m_screen->black_pixel,
        k_xcb_event_mask_key_press | k_xcb_event_mask_key_release |
        k_xcb_event_mask_button_press | k_xcb_event_mask_button_release |
        k_xcb_event_mask_enter_window | k_xcb_event_mask_leave_window |
        k_xcb_event_mask_pointer_motion | k_xcb_event_mask_structure_notify |
        k_xcb_event_mask_focus_change | k_xcb_event_mask_property_change,
    };
    d.m_api_p->create_window(
        d.m_connection, k_xcb_copy_from_parent, xwin, d.m_screen->root,
        static_cast<std::int16_t>(pos.m_x), static_cast<std::int16_t>(pos.m_y),
        static_cast<std::uint16_t>(pixel_size.m_width), static_cast<std::uint16_t>(pixel_size.m_height),
        0u, k_xcb_window_class_input_output, d.m_screen->root_visual, value_mask, value_list.data());

    auto * win = ::new (win_storage.m_bytes) XcbWindowData {};
    win->m_native_window = xwin;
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
        .m_position = pos,
        .m_scale = {d.m_dpi_scale, d.m_dpi_scale},
        .m_resize_epoch = 1u,
        .m_cursor_mode = options.getCursorMode(),
        .m_visible = not hidden,
        .m_focused = false,
        .m_minimized = has_flags(options.getFlags(), WindowFlags::eMinimized),
        .m_maximized = maximized,
        .m_fullscreen = fullscreen,
        .m_close_requested = false,
    };

    if (d.m_atom_wm_protocols != k_xcb_none and d.m_atom_wm_delete_window != k_xcb_none) {
        d.m_api_p->change_property(d.m_connection, k_xcb_prop_mode_replace, xwin, d.m_atom_wm_protocols, k_xcb_atom_atom, 32u, 1u, &d.m_atom_wm_delete_window);
    }
    (void)window_set_title(display, win_storage, options.getTitle());
    {
        const std::string_view app_id = options.getPlatformOptions().getAppId().empty() ? config::k_default_app_id : options.getPlatformOptions().getAppId();
        const std::size_t n = std::min<std::size_t>(app_id.size(), 120u);
        std::array<char, 256> wm_class {};
        std::memcpy(wm_class.data(), app_id.data(), n);
        std::memcpy(wm_class.data() + n + 1u, app_id.data(), n);
        d.m_api_p->change_property(d.m_connection, k_xcb_prop_mode_replace, xwin, k_xcb_atom_wm_class, k_xcb_atom_string, 8u, static_cast<std::uint32_t>((n + 1u) * 2u), wm_class.data());
    }
    apply_size_hints(d, *win);
    if (win->m_borderless) { apply_borderless_hint(d, *win); }

    std::array<xcb_atom_t, 3> init_states {};
    std::uint32_t init_state_count = 0u;
    if (fullscreen and d.m_atom_net_wm_state_fullscreen != k_xcb_none) { init_states[init_state_count++] = d.m_atom_net_wm_state_fullscreen; }
    if (maximized and d.m_atom_net_wm_state_maximized_vert != k_xcb_none and d.m_atom_net_wm_state_maximized_horz != k_xcb_none) {
        init_states[init_state_count++] = d.m_atom_net_wm_state_maximized_vert;
        init_states[init_state_count++] = d.m_atom_net_wm_state_maximized_horz;
    }
    if (init_state_count > 0u and d.m_atom_net_wm_state != k_xcb_none) {
        d.m_api_p->change_property(d.m_connection, k_xcb_prop_mode_replace, xwin, d.m_atom_net_wm_state, k_xcb_atom_atom, 32u, init_state_count, init_states.data());
    }

    if (not hidden) { d.m_api_p->map_window(d.m_connection, xwin); }
    d.m_api_p->flush(d.m_connection);

    out_handle = win::platform::XcbWindowHandle {.m_connection = d.m_connection, .m_window = xwin};
    out_initial_state = win->m_state;
    return {};
}

void window_destroy(LinuxDisplayStorage & display, PlatformWindowStorage & win_storage, DisplayHost) noexcept
{
    auto & d = as_disp(display);
    auto & win = as_win(win_storage);
    if (win.m_native_window != k_xcb_none and d.m_connection) {
        if (d.m_focused_window_id == win.m_id) { d.m_focused_window_id = WindowId::eInvalid; }
        if (win.m_pointer_grabbed) {
            d.m_api_p->ungrab_pointer(d.m_connection, k_xcb_current_time);
            win.m_pointer_grabbed = false;
        }
        set_cursor_visible(d, win, true);
        d.m_api_p->destroy_window(d.m_connection, win.m_native_window);
        d.m_api_p->flush(d.m_connection);
        win.m_native_window = k_xcb_none;
    }
    win.~XcbWindowData();
}

std::error_code window_show(LinuxDisplayStorage & display, PlatformWindowStorage & win_storage) noexcept
{
    auto & d = as_disp(display);
    auto & win = as_win(win_storage);
    if (not d.m_connection or win.m_native_window == k_xcb_none) { return make_error_code(errc::window_not_created); }
    d.m_api_p->map_window(d.m_connection, win.m_native_window);
    d.m_api_p->flush(d.m_connection);
    win.m_state.m_visible = true;
    publish_state(win);
    return {};
}

std::error_code window_hide(LinuxDisplayStorage & display, PlatformWindowStorage & win_storage) noexcept
{
    auto & d = as_disp(display);
    auto & win = as_win(win_storage);
    if (not d.m_connection or win.m_native_window == k_xcb_none) { return make_error_code(errc::window_not_created); }
    d.m_api_p->unmap_window(d.m_connection, win.m_native_window);
    d.m_api_p->flush(d.m_connection);
    win.m_state.m_visible = false;
    publish_state(win);
    sync_cursor_capture(d, win);
    return {};
}

std::error_code window_focus(LinuxDisplayStorage & display, PlatformWindowStorage & win_storage) noexcept
{
    auto & d = as_disp(display);
    auto & win = as_win(win_storage);
    if (not d.m_connection or win.m_native_window == k_xcb_none) { return make_error_code(errc::window_not_created); }
    if (d.m_atom_net_active_window != k_xcb_none) {
        xcb_client_message_event_t msg {};
        msg.response_type = k_xcb_client_message;
        msg.format = 32u;
        msg.window = win.m_native_window;
        msg.type = d.m_atom_net_active_window;
        msg.data.data32[0] = 1u;
        d.m_api_p->send_event(d.m_connection, 0u, d.m_screen->root, k_xcb_event_mask_substructure_redirect | k_xcb_event_mask_substructure_notify, reinterpret_cast<const char *>(&msg));
    }
    d.m_api_p->set_input_focus(d.m_connection, k_xcb_input_focus_parent, win.m_native_window, k_xcb_current_time);
    d.m_api_p->flush(d.m_connection);
    return {};
}

std::error_code window_set_title(LinuxDisplayStorage & display, PlatformWindowStorage & win_storage, std::string_view utf8_title) noexcept
{
    auto & d = as_disp(display);
    auto & win = as_win(win_storage);
    if (not d.m_connection or win.m_native_window == k_xcb_none) { return make_error_code(errc::window_not_created); }
    const char * data = utf8_title.empty() ? "" : utf8_title.data();
    const auto len = static_cast<std::uint32_t>(utf8_title.size());
    if (d.m_atom_net_wm_name != k_xcb_none and d.m_atom_utf8_string != k_xcb_none) {
        d.m_api_p->change_property(d.m_connection, k_xcb_prop_mode_replace, win.m_native_window, d.m_atom_net_wm_name, d.m_atom_utf8_string, 8u, len, data);
    }
    d.m_api_p->change_property(d.m_connection, k_xcb_prop_mode_replace, win.m_native_window, k_xcb_atom_wm_name, k_xcb_atom_string, 8u, len, data);
    d.m_api_p->flush(d.m_connection);
    return {};
}

std::error_code window_set_logical_size(LinuxDisplayStorage & display, PlatformWindowStorage & win_storage, LogicalSize size) noexcept
{
    auto & d = as_disp(display);
    auto & win = as_win(win_storage);
    if (not d.m_connection or win.m_native_window == k_xcb_none) { return make_error_code(errc::window_not_created); }
    const PixelSize px {scale_logical_to_pixel(size.m_width, d.m_dpi_scale), scale_logical_to_pixel(size.m_height, d.m_dpi_scale)};
    const std::array<std::uint32_t, 2> vals {px.m_width, px.m_height};
    d.m_api_p->configure_window(d.m_connection, win.m_native_window, k_xcb_config_window_width | k_xcb_config_window_height, vals.data());
    if (not win.m_resizable) {
        win.m_state.m_pixel_size = px;
        apply_size_hints(d, win);
    }
    d.m_api_p->flush(d.m_connection);
    if (px != win.m_state.m_pixel_size) {
        win.m_state.m_pixel_size = px;
        win.m_state.m_logical_size = size;
        ++win.m_state.m_resize_epoch;
        publish_state(win);
        const ResizeEvent rev {.m_pixel_size = px, .m_logical_size = size, .m_epoch = win.m_state.m_resize_epoch};
        emit_event(win, rev);
        win.m_host.notifyLiveResize(win.m_id, rev);
    }
    return {};
}

std::error_code window_set_position(LinuxDisplayStorage & display, PlatformWindowStorage & win_storage, Position position) noexcept
{
    auto & d = as_disp(display);
    auto & win = as_win(win_storage);
    if (not d.m_connection or win.m_native_window == k_xcb_none) { return make_error_code(errc::window_not_created); }
    const std::array<std::int32_t, 2> vals {position.m_x, position.m_y};
    d.m_api_p->configure_window(d.m_connection, win.m_native_window, k_xcb_config_window_x | k_xcb_config_window_y, vals.data());
    d.m_api_p->flush(d.m_connection);
    win.m_state.m_position = position;
    publish_state(win);
    return {};
}

std::error_code window_set_mode(LinuxDisplayStorage & display, PlatformWindowStorage & win_storage, WindowMode mode) noexcept
{
    auto & d = as_disp(display);
    auto & win = as_win(win_storage);
    if (not d.m_connection or win.m_native_window == k_xcb_none) { return make_error_code(errc::window_not_created); }
    const bool want_fs = (mode == WindowMode::eBorderlessFullscreen);
    if (want_fs == win.m_state.m_fullscreen) { return {}; }
    send_net_wm_state(d, win.m_native_window, want_fs ? 1u : 0u, d.m_atom_net_wm_state_fullscreen);
    d.m_api_p->flush(d.m_connection);
    win.m_state.m_fullscreen = want_fs;
    publish_state(win);
    return {};
}

std::error_code window_set_resizable(LinuxDisplayStorage & display, PlatformWindowStorage & win_storage, bool resizable) noexcept
{
    auto & d = as_disp(display);
    auto & win = as_win(win_storage);
    if (not d.m_connection or win.m_native_window == k_xcb_none) { return make_error_code(errc::window_not_created); }
    win.m_resizable = resizable;
    apply_size_hints(d, win);
    d.m_api_p->flush(d.m_connection);
    return {};
}

std::error_code window_set_borderless(LinuxDisplayStorage & display, PlatformWindowStorage & win_storage, bool borderless) noexcept
{
    auto & d = as_disp(display);
    auto & win = as_win(win_storage);
    if (not d.m_connection or win.m_native_window == k_xcb_none) { return make_error_code(errc::window_not_created); }
    win.m_borderless = borderless;
    apply_borderless_hint(d, win);
    d.m_api_p->flush(d.m_connection);
    return {};
}

std::error_code window_set_cursor_mode(LinuxDisplayStorage & display, PlatformWindowStorage & win_storage, CursorMode mode) noexcept
{
    auto & d = as_disp(display);
    auto & win = as_win(win_storage);
    if (not d.m_connection or win.m_native_window == k_xcb_none) { return make_error_code(errc::window_not_created); }
    if (win.m_state.m_cursor_mode == mode) { return {}; }
    win.m_state.m_cursor_mode = mode;
    publish_state(win);
    sync_cursor_capture(d, win);
    emit_event(win, CursorModeChangedEvent {.m_mode = mode});
    return {};
}

} // namespace lcf::win::details::platform::linux_xcb

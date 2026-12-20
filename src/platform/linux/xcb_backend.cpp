#include "platform/linux/xcb_backend.h"

#include "platform/linux/linux_keycodes.h"
#include "platform/linux/xcb_abi.h"

#include <window/error.h>
#include <window/utils/handle/UniqueHandle.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <new>
#include <optional>
#include <ranges>
#include <string_view>
#include <utility>

#include <cerrno>
#include <poll.h>

namespace lcf::win::details::platform::linux_xcb {

namespace stdr = std::ranges;
namespace stdv = std::views;
using namespace abi;
using linux_detail::WakeEventFd;
using linux_detail::compute_poll_timeout_ms;
using linux_detail::evdev_to_key_code;
using linux_detail::make_fallback_display_info;
using linux_detail::resolve_initial_logical_size;
using linux_detail::scale_logical_to_pixel;
using linux_detail::scale_pixel_to_logical;

namespace {

template <typename T>
struct free_handle_traits
{
    static void destroy(T * ptr) noexcept { std::free(ptr); }
};

template <typename T>
using XcbPtr = utils::UniqueHandle<T *, free_handle_traits<T>>;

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
    explicit XcbDisplayData(DisplayHost host) noexcept : m_host(host) {}

    const XcbApi * m_api_p = nullptr;
    xcb_connection_t * m_connection = nullptr;
    xcb_screen_t * m_screen = nullptr;
    DisplayHost m_host;
    WakeEventFd m_wake_event_fd {};
    xcb_cursor_t m_blank_cursor = 0u;
    XcbPtr<xcb_generic_event_t> m_peeked_event_uh {};
    float m_dpi_scale = 1.0f;

    xcb_atom_t m_atom_utf8_string = k_xcb_none;
    xcb_atom_t m_atom_wm_protocols = k_xcb_none;
    xcb_atom_t m_atom_wm_delete_window = k_xcb_none;
    xcb_atom_t m_atom_wm_change_state = k_xcb_none;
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
    WindowSlotIndex m_focused_slot_index {};
    WindowId m_focused_window_id = WindowId::Invalid;
};

struct XcbWindowData
{
    explicit XcbWindowData(DisplayHost host) noexcept : m_host(host) {}

    xcb_window_t m_native_window = 0u;
    DisplayHost m_host;
    WindowSlotIndex m_slot_index {};
    WindowId m_id = WindowId::Invalid;
    WindowStateSnapshot m_state {};
    LogicalSize m_min_size {};
    LogicalSize m_max_size {};
    EMouseButtonFlags m_mouse_buttons = EMouseButtonFlags::None;
    float m_last_mouse_x = 0.0f;
    float m_last_mouse_y = 0.0f;
    bool m_has_last_mouse = false;
    bool m_resizable = true;
    bool m_borderless = false;
    bool m_mapped_requested = false;
    bool m_cursor_hidden = false;
    bool m_pointer_grabbed = false;
    bool m_suppress_warp = false;
    std::int16_t m_warp_x = 0;
    std::int16_t m_warp_y = 0;
};

static_assert(sizeof(XcbDisplayData) <= linux_detail::k_linux_backend_storage_bytes);
static_assert(alignof(XcbDisplayData) <= alignof(LinuxDisplayStorage));
static_assert(sizeof(XcbWindowData) <= sizeof(PlatformWindowStorage));
static_assert(alignof(XcbWindowData) <= alignof(PlatformWindowStorage));

XcbDisplayData & as_disp(LinuxDisplayStorage & storage) noexcept { return *std::launder(reinterpret_cast<XcbDisplayData *>(storage.m_backend_storage)); }
const XcbDisplayData & as_disp(const LinuxDisplayStorage & storage) noexcept { return *std::launder(reinterpret_cast<const XcbDisplayData *>(storage.m_backend_storage)); }
XcbWindowData & as_win(PlatformWindowStorage & storage) noexcept { return *std::launder(reinterpret_cast<XcbWindowData *>(storage.m_bytes)); }

xcb_atom_t intern_atom(const XcbApi & api, xcb_connection_t * conn, std::string_view name) noexcept
{
    const auto cookie = api.intern_atom(conn, 0u, static_cast<std::uint16_t>(name.size()), name.data());
    const XcbPtr<xcb_intern_atom_reply_t> reply {api.intern_atom_reply(conn, cookie, nullptr)};
    if (reply) { return reply->atom; }
    return k_xcb_none;
}

float query_xft_dpi_scale(const XcbDisplayData & display) noexcept
{
    if (display.m_atom_resource_manager == k_xcb_none) { return 1.0f; }
    const auto cookie = display.m_api_p->get_property(display.m_connection, 0u, display.m_screen->root, display.m_atom_resource_manager, k_xcb_atom_string, 0u, 16384u);
    const XcbPtr<xcb_get_property_reply_t> reply {display.m_api_p->get_property_reply(display.m_connection, cookie, nullptr)};
    if (not reply or reply->format != 8u) { return 1.0f; }
    const auto * data = static_cast<const char *>(display.m_api_p->get_property_value(reply.get()));
    const int value_length = display.m_api_p->get_property_value_length(reply.get());
    if (not data or value_length <= 0) { return 1.0f; }
    const std::string_view text {data, static_cast<std::size_t>(value_length)};
    constexpr std::string_view k_key = "Xft.dpi:";
    const std::size_t key_offset = text.find(k_key);
    if (key_offset == std::string_view::npos) { return 1.0f; }
    std::string_view dpi_text = text.substr(key_offset + k_key.size());
    while (not dpi_text.empty() and (dpi_text.front() == ' ' or dpi_text.front() == '\t')) { dpi_text.remove_prefix(1u); }
    double dpi = 96.0;
    const auto parse_result = std::from_chars(dpi_text.data(), dpi_text.data() + dpi_text.size(), dpi);
    if (parse_result.ec != std::errc {} or dpi < 48.0 or dpi > 960.0) { return 1.0f; }
    return static_cast<float>(dpi / 96.0);
}

bool query_net_workarea(const XcbDisplayData & display, Position & out_origin, PixelSize & out_size) noexcept
{
    if (display.m_atom_net_workarea == k_xcb_none) { return false; }
    const auto cookie = display.m_api_p->get_property(display.m_connection, 0u, display.m_screen->root, display.m_atom_net_workarea, k_xcb_atom_cardinal, 0u, 4u);
    const XcbPtr<xcb_get_property_reply_t> reply {display.m_api_p->get_property_reply(display.m_connection, cookie, nullptr)};
    if (not reply or reply->format != 32u or display.m_api_p->get_property_value_length(reply.get()) < 16) { return false; }
    const auto * workarea_values = static_cast<const std::uint32_t *>(display.m_api_p->get_property_value(reply.get()));
    if (workarea_values[2] == 0u or workarea_values[3] == 0u) { return false; }
    out_origin = {static_cast<std::int32_t>(workarea_values[0]), static_cast<std::int32_t>(workarea_values[1])};
    out_size = {workarea_values[2], workarea_values[3]};
    return true;
}

float mode_refresh_hz(const xcb_randr_mode_info_t & mode) noexcept
{
    const double denom = static_cast<double>(mode.htotal) * static_cast<double>(mode.vtotal);
    if (denom <= 0.0 or mode.dot_clock == 0u) { return 60.0f; }
    return static_cast<float>(static_cast<double>(mode.dot_clock) / denom);
}

std::size_t enumerate_randr_displays(
    const XcbDisplayData & display, std::span<MonitorInfo> out,
    bool has_workarea, Position work_origin, PixelSize work_size, ContentScale scale) noexcept
{
    if (not display.m_api_p->m_has_randr) { return 0u; }
    const auto resources_cookie = display.m_api_p->randr_get_screen_resources_current(display.m_connection, display.m_screen->root);
    const XcbPtr<xcb_randr_get_screen_resources_current_reply_t> resources_reply {
        display.m_api_p->randr_get_screen_resources_current_reply(display.m_connection, resources_cookie, nullptr)};
    if (not resources_reply) { return 0u; }

    const auto primary_cookie = display.m_api_p->randr_get_output_primary(display.m_connection, display.m_screen->root);
    const XcbPtr<xcb_randr_get_output_primary_reply_t> primary_reply {
        display.m_api_p->randr_get_output_primary_reply(display.m_connection, primary_cookie, nullptr)};
    xcb_randr_output_t primary_output = k_xcb_none;
    if (primary_reply) { primary_output = primary_reply->output; }

    const auto * outputs = display.m_api_p->randr_get_screen_resources_current_outputs(resources_reply.get());
    const int output_count = display.m_api_p->randr_get_screen_resources_current_outputs_length(resources_reply.get());
    const std::span<const xcb_randr_output_t> output_span {outputs, static_cast<std::size_t>(std::max(output_count, 0))};
    const auto * modes = display.m_api_p->randr_get_screen_resources_current_modes(resources_reply.get());
    const int mode_count = display.m_api_p->randr_get_screen_resources_current_modes_length(resources_reply.get());
    const std::span<const xcb_randr_mode_info_t> mode_span {modes, static_cast<std::size_t>(std::max(mode_count, 0))};

    std::size_t total = 0u;
    for (const xcb_randr_output_t output : output_span) {
        const auto output_cookie = display.m_api_p->randr_get_output_info(display.m_connection, output, resources_reply->config_timestamp);
        const XcbPtr<xcb_randr_get_output_info_reply_t> output_info {
            display.m_api_p->randr_get_output_info_reply(display.m_connection, output_cookie, nullptr)};
        if (not output_info or output_info->connection != k_xcb_randr_connection_connected or output_info->crtc == k_xcb_none) { continue; }
        const auto crtc_cookie = display.m_api_p->randr_get_crtc_info(display.m_connection, output_info->crtc, resources_reply->config_timestamp);
        const XcbPtr<xcb_randr_get_crtc_info_reply_t> crtc_info {
            display.m_api_p->randr_get_crtc_info_reply(display.m_connection, crtc_cookie, nullptr)};
        if (not crtc_info or crtc_info->width == 0u or crtc_info->height == 0u) { continue; }

        if (total < out.size()) {
            const auto mode_it = stdr::find_if(mode_span, [&](const auto & mode) noexcept { return mode.id == crtc_info->mode; });
            float refresh_hz = 60.0f;
            if (mode_it != mode_span.end()) { refresh_hz = mode_refresh_hz(*mode_it); }
            bool is_primary = (total == 0u);
            if (primary_output != k_xcb_none) { is_primary = (output == primary_output); }
            const Position origin {crtc_info->x, crtc_info->y};
            const PixelSize pixel_size {crtc_info->width, crtc_info->height};
            Position info_work_origin = origin;
            PixelSize info_work_size = pixel_size;
            if (is_primary and has_workarea) { info_work_origin = work_origin; info_work_size = work_size; }
            out[total] = MonitorInfo {
                .m_id = static_cast<std::uint32_t>(total),
                .m_origin = origin,
                .m_pixel_size = pixel_size,
                .m_work_origin = info_work_origin,
                .m_work_size = info_work_size,
                .m_scale = scale,
                .m_refresh_rate_hz = refresh_hz,
                .m_is_primary = is_primary,
            };
        }
        ++total;
    }
    return total;
}

std::size_t enumerate_displays(const XcbDisplayData & display, std::span<MonitorInfo> out) noexcept
{
    Position work_origin {0, 0};
    PixelSize work_size {display.m_screen->width_in_pixels, display.m_screen->height_in_pixels};
    const bool has_workarea = query_net_workarea(display, work_origin, work_size);
    const ContentScale scale {display.m_dpi_scale, display.m_dpi_scale};

    if (const std::size_t total = enumerate_randr_displays(display, out, has_workarea, work_origin, work_size, scale); total > 0u) {
        return total;
    }

    if (not out.empty()) {
        const PixelSize pixel_size {display.m_screen->width_in_pixels, display.m_screen->height_in_pixels};
        out[0] = MonitorInfo {
            .m_id = 0u,
            .m_origin = {0, 0},
            .m_pixel_size = pixel_size,
            .m_work_origin = work_origin,
            .m_work_size = work_size,
            .m_scale = scale,
            .m_refresh_rate_hz = 60.0f,
            .m_is_primary = true,
        };
    }
    return 1u;
}

XcbWindowData * find_window_by_xid(XcbDisplayData & d, xcb_window_t xwin) noexcept
{
    for (const WindowSlotIndex slot_idx : d.m_host.slotIndices()) {
        if (auto * storage = d.m_host.getActiveWindowStorage(slot_idx); storage and as_win(*storage).m_native_window == xwin) {
            return &as_win(*storage);
        }
    }
    return nullptr;
}

XcbWindowData * find_focused_window(XcbDisplayData & d) noexcept
{
    auto * storage = d.m_host.findLiveWindowStorage(d.m_focused_slot_index, d.m_focused_window_id);
    if (not storage) { return nullptr; }
    return &as_win(*storage);
}

void publish_state(XcbWindowData & win) noexcept
{
    win.m_host.storeWindowState(win.m_slot_index, win.m_state);
}

void emit_event(XcbWindowData & win, EventPayload payload) noexcept
{
    win.m_host.pushEvent(Event {.m_window_id = win.m_id, .m_payload = payload});
}

constexpr EKeyModifierFlags translate_xcb_mods(std::uint16_t state) noexcept
{
    EKeyModifierFlags mods = EKeyModifierFlags::None;
    if (state & k_xcb_mod_mask_shift) { mods |= EKeyModifierFlags::Shift; }
    if (state & k_xcb_mod_mask_control) { mods |= EKeyModifierFlags::Control; }
    if (state & k_xcb_mod_mask_1) { mods |= EKeyModifierFlags::Alt; }
    if (state & k_xcb_mod_mask_4) { mods |= EKeyModifierFlags::Super; }
    if (state & k_xcb_mod_mask_lock) { mods |= EKeyModifierFlags::CapsLock; }
    if (state & k_xcb_mod_mask_2) { mods |= EKeyModifierFlags::NumLock; }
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
    std::uint32_t decorations = 1u;
    if (win.m_borderless) { decorations = 0u; }
    const MotifWmHints hints {.m_flags = 2u, .m_decorations = decorations};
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

void send_wm_change_state_iconic(const XcbDisplayData & d, xcb_window_t xwin) noexcept
{
    if (d.m_atom_wm_change_state == k_xcb_none) { return; }
    xcb_client_message_event_t msg {};
    msg.response_type = k_xcb_client_message;
    msg.format = 32u;
    msg.window = xwin;
    msg.type = d.m_atom_wm_change_state;
    msg.data.data32[0] = 3u; // ICCCM IconicState
    d.m_api_p->send_event(d.m_connection, 0u, d.m_screen->root, k_xcb_event_mask_substructure_redirect | k_xcb_event_mask_substructure_notify, reinterpret_cast<const char *>(&msg));
}

void apply_unmapped_net_wm_state(const XcbDisplayData & d, xcb_window_t xwin, EWindowMode mode) noexcept
{
    if (d.m_atom_net_wm_state == k_xcb_none) { return; }
    std::array<xcb_atom_t, 2> init_states {};
    std::uint32_t init_state_count = 0u;
    if (mode == EWindowMode::Fullscreen and d.m_atom_net_wm_state_fullscreen != k_xcb_none) {
        init_states[init_state_count++] = d.m_atom_net_wm_state_fullscreen;
    } else if (mode == EWindowMode::Maximized and d.m_atom_net_wm_state_maximized_vert != k_xcb_none and d.m_atom_net_wm_state_maximized_horz != k_xcb_none) {
        init_states[init_state_count++] = d.m_atom_net_wm_state_maximized_vert;
        init_states[init_state_count++] = d.m_atom_net_wm_state_maximized_horz;
    }
    d.m_api_p->change_property(d.m_connection, k_xcb_prop_mode_replace, xwin, d.m_atom_net_wm_state, k_xcb_atom_atom, 32u, init_state_count, init_states.data());
}

void set_cursor_visible(XcbDisplayData & d, XcbWindowData & win, bool visible) noexcept
{
    const bool want_hidden = not visible;
    if (want_hidden == win.m_cursor_hidden) { return; }
    if (d.m_xfixes_ready) {
        if (want_hidden) { d.m_api_p->xfixes_hide_cursor(d.m_connection, win.m_native_window); }
        else { d.m_api_p->xfixes_show_cursor(d.m_connection, win.m_native_window); }
    } else if (d.m_blank_cursor != k_xcb_none) {
        std::uint32_t cursor_val = k_xcb_none;
        if (want_hidden) { cursor_val = d.m_blank_cursor; }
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
    const bool active = win.m_state.m_focused and win.m_state.m_visible and not win.m_state.isMinimized();
    const ECursorMode mode = win.m_state.m_cursor_mode;
    const bool need_hide = active and (mode == ECursorMode::Hidden or mode == ECursorMode::Locked);
    const bool need_grab = active and (mode == ECursorMode::Confined or mode == ECursorMode::Locked);

    set_cursor_visible(d, win, not need_hide);

    if (need_grab and not win.m_pointer_grabbed) {
        const std::uint16_t mask = static_cast<std::uint16_t>(
            k_xcb_event_mask_button_press | k_xcb_event_mask_button_release | k_xcb_event_mask_pointer_motion);
        std::uint32_t cursor_val = k_xcb_none;
        if (need_hide) { cursor_val = d.m_blank_cursor; }
        const auto cookie = d.m_api_p->grab_pointer(
            d.m_connection, 1u, win.m_native_window, mask, k_xcb_grab_mode_async, k_xcb_grab_mode_async,
            win.m_native_window, cursor_val, k_xcb_current_time);
        const XcbPtr<xcb_grab_pointer_reply_t> reply {d.m_api_p->grab_pointer_reply(d.m_connection, cookie, nullptr)};
        if (reply and reply->status == k_xcb_grab_status_success) {
            win.m_pointer_grabbed = true;
            if (mode == ECursorMode::Locked and not d.m_xinput_ready) { warp_pointer_to_center(d, win); }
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
    if (not win.m_mapped_requested or d.m_atom_net_wm_state == k_xcb_none) { return; }
    const auto cookie = d.m_api_p->get_property(d.m_connection, 0u, win.m_native_window, d.m_atom_net_wm_state, k_xcb_atom_atom, 0u, 32u);
    const XcbPtr<xcb_get_property_reply_t> reply {d.m_api_p->get_property_reply(d.m_connection, cookie, nullptr)};
    if (not reply or reply->format != 32u) { return; }
    const auto * atoms = static_cast<const xcb_atom_t *>(d.m_api_p->get_property_value(reply.get()));
    const int byte_len = d.m_api_p->get_property_value_length(reply.get());
    const std::span<const xcb_atom_t> atom_span {atoms, static_cast<std::size_t>(std::max(byte_len, 0)) / sizeof(xcb_atom_t)};

    const bool has_hidden = stdr::contains(atom_span, d.m_atom_net_wm_state_hidden);
    const bool has_max_v = stdr::contains(atom_span, d.m_atom_net_wm_state_maximized_vert);
    const bool has_max_h = stdr::contains(atom_span, d.m_atom_net_wm_state_maximized_horz);
    const bool has_full = stdr::contains(atom_span, d.m_atom_net_wm_state_fullscreen);

    const EWindowMode prev_mode = win.m_state.m_window_mode;
    EWindowMode next_mode = EWindowMode::Windowed;
    if (has_hidden) { next_mode = EWindowMode::Minimized; }
    else if (has_full) { next_mode = EWindowMode::Fullscreen; }
    else if (has_max_v and has_max_h) { next_mode = EWindowMode::Maximized; }

    win.m_state.m_window_mode = next_mode;
    publish_state(win);

    if (next_mode != prev_mode) {
        emit_event(win, WindowModeChangedEvent {.m_mode = next_mode});
        if (next_mode == EWindowMode::Minimized or prev_mode == EWindowMode::Minimized) { sync_cursor_capture(d, win); }
    }
}

XcbPtr<xcb_generic_event_t> pop_next_xcb_event(XcbDisplayData & d) noexcept
{
    if (d.m_peeked_event_uh) { return std::move(d.m_peeked_event_uh); }
    return XcbPtr<xcb_generic_event_t> {d.m_api_p->poll_for_event(d.m_connection)};
}

void handle_xinput_raw_motion(XcbDisplayData & d, const xcb_input_raw_motion_event_t & raw) noexcept
{
    auto * win = find_focused_window(d);
    if (not win or win->m_state.m_cursor_mode != ECursorMode::Locked) { return; }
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

void dispatch_xcb_event(XcbDisplayData & display, XcbPtr<xcb_generic_event_t> event_uh) noexcept
{
    const std::uint8_t type = event_uh->response_type & 0x7Fu;
    switch (type) {
        case k_xcb_key_press: {
            const auto & key_press = *reinterpret_cast<const xcb_key_press_event_t *>(event_uh.get());
            auto * win = find_window_by_xid(display, key_press.event);
            if (not win) { break; }
            std::uint32_t evdev_scancode = 0u;
            if (key_press.detail >= 8u) { evdev_scancode = static_cast<std::uint32_t>(key_press.detail - 8u); }
            const EKeyCode code = evdev_to_key_code(evdev_scancode);
            const EKeyModifierFlags mods = translate_xcb_mods(key_press.state);
            emit_event(*win, KeyPressedEvent {.m_native_scancode = evdev_scancode, .m_key = code, .m_modifiers = mods});
            linux_detail::emit_ascii_text(win->m_host, win->m_id, code, mods);
        } break;
        case k_xcb_key_release: {
            const auto & key_release = *reinterpret_cast<const xcb_key_release_event_t *>(event_uh.get());
            auto * win = find_window_by_xid(display, key_release.event);
            bool is_repeat = false;
            // X11 signals auto-repeat via KeyRelease + immediate KeyPress sharing identical detail and timestamp.
            if (XcbPtr<xcb_generic_event_t> next_event_uh {display.m_api_p->poll_for_queued_event(display.m_connection)}) {
                const std::uint8_t next_type = next_event_uh->response_type & 0x7Fu;
                const auto & next_key_press = *reinterpret_cast<const xcb_key_press_event_t *>(next_event_uh.get());
                is_repeat = next_type == k_xcb_key_press and next_key_press.detail == key_release.detail
                    and next_key_press.time == key_release.time and next_key_press.event == key_release.event;
                if (not is_repeat) { display.m_peeked_event_uh = std::move(next_event_uh); }
            }
            if (not win) { break; }
            std::uint32_t evdev_scancode = 0u;
            if (key_release.detail >= 8u) { evdev_scancode = static_cast<std::uint32_t>(key_release.detail - 8u); }
            const EKeyCode code = evdev_to_key_code(evdev_scancode);
            const EKeyModifierFlags mods = translate_xcb_mods(key_release.state);
            if (is_repeat) {
                emit_event(*win, KeyRepeatEvent {.m_native_scancode = evdev_scancode, .m_key = code, .m_modifiers = mods});
                linux_detail::emit_ascii_text(win->m_host, win->m_id, code, mods);
            } else {
                emit_event(*win, KeyReleasedEvent {.m_native_scancode = evdev_scancode, .m_key = code, .m_modifiers = mods});
            }
        } break;
        case k_xcb_button_press:
        case k_xcb_button_release: {
            const bool pressed = (type == k_xcb_button_press);
            const auto & button_event = *reinterpret_cast<const xcb_button_press_event_t *>(event_uh.get());
            auto * win = find_window_by_xid(display, button_event.event);
            if (not win) { break; }
            const EKeyModifierFlags mods = translate_xcb_mods(button_event.state);
            // X11 encodes wheel scrolling as buttons 4 (up), 5 (down), 6 (left), 7 (right).
            if (button_event.detail >= 4u and button_event.detail <= 7u) {
                if (not pressed) { break; }
                float dx = 0.0f;
                float dy = 0.0f;
                switch (button_event.detail) {
                    case 4u: { dy = 1.0f; } break;
                    case 5u: { dy = -1.0f; } break;
                    case 6u: { dx = -1.0f; } break;
                    case 7u: { dx = 1.0f; } break;
                    default: break;
                }
                emit_event(*win, MouseScrollEvent {.m_delta_x = dx, .m_delta_y = dy, .m_modifiers = mods, .m_mode = EScrollMode::Lines});
                break;
            }
            EMouseButton btn = EMouseButton::Left;
            switch (button_event.detail) {
                case 1u: { btn = EMouseButton::Left; } break;
                case 2u: { btn = EMouseButton::Middle; } break;
                case 3u: { btn = EMouseButton::Right; } break;
                case 8u: { btn = EMouseButton::X1; } break;
                case 9u: { btn = EMouseButton::X2; } break;
                default: { return; }
            }
            const EMouseButtonFlags bit = to_mouse_button_flag(btn);
            if (pressed) { win->m_mouse_buttons |= bit; }
            else { win->m_mouse_buttons &= ~bit; }
            const float x = static_cast<float>(button_event.event_x);
            const float y = static_cast<float>(button_event.event_y);
            if (pressed) {
                emit_event(*win, MouseButtonPressedEvent {.m_x = x, .m_y = y, .m_modifiers = mods, .m_button = btn, .m_buttons = win->m_mouse_buttons});
            } else {
                emit_event(*win, MouseButtonReleasedEvent {.m_x = x, .m_y = y, .m_modifiers = mods, .m_button = btn, .m_buttons = win->m_mouse_buttons});
            }
        } break;
        case k_xcb_motion_notify: {
            const auto & motion_event = *reinterpret_cast<const xcb_motion_notify_event_t *>(event_uh.get());
            auto * win = find_window_by_xid(display, motion_event.event);
            if (not win) { break; }
            if (win->m_state.m_cursor_mode == ECursorMode::Locked and win->m_state.m_focused) {
                if (display.m_xinput_ready) { break; } // XI_RawMotion delivers raw relative deltas.
                if (win->m_suppress_warp and motion_event.event_x == win->m_warp_x and motion_event.event_y == win->m_warp_y) {
                    win->m_suppress_warp = false;
                    break;
                }
                const float dx = static_cast<float>(motion_event.event_x - win->m_warp_x);
                const float dy = static_cast<float>(motion_event.event_y - win->m_warp_y);
                if (dx != 0.0f or dy != 0.0f) {
                    emit_event(*win, RawMouseDeltaEvent {.m_delta_x = dx, .m_delta_y = dy, .m_buttons = win->m_mouse_buttons});
                    warp_pointer_to_center(display, *win);
                    display.m_api_p->flush(display.m_connection);
                }
                break;
            }
            const float x = static_cast<float>(motion_event.event_x);
            const float y = static_cast<float>(motion_event.event_y);
            float dx = 0.0f;
            float dy = 0.0f;
            if (win->m_has_last_mouse) { dx = x - win->m_last_mouse_x; dy = y - win->m_last_mouse_y; }
            win->m_last_mouse_x = x;
            win->m_last_mouse_y = y;
            win->m_has_last_mouse = true;
            emit_event(*win, CursorMoveEvent {.m_x = x, .m_y = y, .m_delta_x = dx, .m_delta_y = dy, .m_buttons = win->m_mouse_buttons});
        } break;
        case k_xcb_enter_notify: {
            const auto & enter_event = *reinterpret_cast<const xcb_enter_notify_event_t *>(event_uh.get());
            if (enter_event.mode != k_xcb_notify_mode_normal) { break; }
            auto * win = find_window_by_xid(display, enter_event.event);
            if (not win) { break; }
            win->m_has_last_mouse = false;
            emit_event(*win, CursorEnterEvent {});
        } break;
        case k_xcb_leave_notify: {
            const auto & leave_event = *reinterpret_cast<const xcb_leave_notify_event_t *>(event_uh.get());
            if (leave_event.mode != k_xcb_notify_mode_normal) { break; }
            auto * win = find_window_by_xid(display, leave_event.event);
            if (not win) { break; }
            win->m_has_last_mouse = false;
            emit_event(*win, CursorLeaveEvent {});
        } break;
        case k_xcb_focus_in: {
            const auto & focus_in = *reinterpret_cast<const xcb_focus_in_event_t *>(event_uh.get());
            if (focus_in.mode != k_xcb_notify_mode_normal or focus_in.detail == k_xcb_notify_detail_inferior) { break; }
            auto * win = find_window_by_xid(display, focus_in.event);
            if (not win) { break; }
            display.m_focused_slot_index = win->m_slot_index;
            display.m_focused_window_id = win->m_id;
            if (not win->m_state.m_focused) {
                win->m_state.m_focused = true;
                publish_state(*win);
                emit_event(*win, FocusGainedEvent {});
            }
            sync_cursor_capture(display, *win);
        } break;
        case k_xcb_focus_out: {
            const auto & focus_out = *reinterpret_cast<const xcb_focus_out_event_t *>(event_uh.get());
            if (focus_out.mode != k_xcb_notify_mode_normal or focus_out.detail == k_xcb_notify_detail_inferior) { break; }
            auto * win = find_window_by_xid(display, focus_out.event);
            if (not win) { break; }
            if (display.m_focused_window_id == win->m_id) { display.m_focused_window_id = WindowId::Invalid; }
            win->m_mouse_buttons = EMouseButtonFlags::None;
            if (not win->m_state.m_focused) { break; }
            win->m_state.m_focused = false;
            publish_state(*win);
            sync_cursor_capture(display, *win);
            emit_event(*win, FocusLostEvent {});
        } break;
        case k_xcb_configure_notify: {
            const auto & configure_event = *reinterpret_cast<const xcb_configure_notify_event_t *>(event_uh.get());
            auto * win = find_window_by_xid(display, configure_event.window);
            if (not win) { break; }
            Position position {configure_event.x, configure_event.y};
            const bool synthetic = (event_uh->response_type & 0x80u) != 0u;
            if (not synthetic) {
                const auto translate_cookie = display.m_api_p->translate_coordinates(display.m_connection, win->m_native_window, display.m_screen->root, 0, 0);
                const XcbPtr<xcb_translate_coordinates_reply_t> translate_reply {
                    display.m_api_p->translate_coordinates_reply(display.m_connection, translate_cookie, nullptr)};
                if (translate_reply) { position = {translate_reply->dst_x, translate_reply->dst_y}; }
            }
            const bool pos_changed = (position != win->m_state.m_position);
            const PixelSize new_pixel_size {configure_event.width, configure_event.height};
            const bool size_changed = (new_pixel_size != win->m_state.m_pixel_size) and not new_pixel_size.isEmpty();
            if (pos_changed) { win->m_state.m_position = position; }
            if (size_changed) {
                win->m_state.m_pixel_size = new_pixel_size;
                win->m_state.m_logical_size = {
                    scale_pixel_to_logical(new_pixel_size.m_width, display.m_dpi_scale),
                    scale_pixel_to_logical(new_pixel_size.m_height, display.m_dpi_scale),
                };
                ++win->m_state.m_resize_epoch;
            }
            if (pos_changed or size_changed) { publish_state(*win); }
            if (pos_changed) { emit_event(*win, MoveEvent {.m_position = position}); }
            if (size_changed) {
                const ResizeEvent resize_event {
                    .m_pixel_size = win->m_state.m_pixel_size,
                    .m_logical_size = win->m_state.m_logical_size,
                    .m_resize_epoch = win->m_state.m_resize_epoch,
                };
                emit_event(*win, resize_event);
                win->m_host.notifyLiveResize(win->m_id, resize_event);
            }
        } break;
        case k_xcb_map_notify: {
            const auto & map_event = *reinterpret_cast<const xcb_map_notify_event_t *>(event_uh.get());
            if (auto * win = find_window_by_xid(display, map_event.window)) {
                win->m_state.m_visible = true;
                publish_state(*win);
            }
        } break;
        case k_xcb_unmap_notify: {
            const auto & unmap_event = *reinterpret_cast<const xcb_unmap_notify_event_t *>(event_uh.get());
            if (auto * win = find_window_by_xid(display, unmap_event.window)) {
                win->m_state.m_visible = false;
                publish_state(*win);
                sync_cursor_capture(display, *win);
            }
        } break;
        case k_xcb_property_notify: {
            const auto & property_event = *reinterpret_cast<const xcb_property_notify_event_t *>(event_uh.get());
            if (property_event.atom == display.m_atom_net_wm_state) {
                if (auto * win = find_window_by_xid(display, property_event.window)) { sync_net_wm_state(display, *win); }
            }
        } break;
        case k_xcb_client_message: {
            const auto & client_message = *reinterpret_cast<const xcb_client_message_event_t *>(event_uh.get());
            if (client_message.type != display.m_atom_wm_protocols or client_message.data.data32[0] != display.m_atom_wm_delete_window) { break; }
            auto * win = find_window_by_xid(display, client_message.window);
            if (not win) { break; }
            win->m_state.m_close_requested = true;
            publish_state(*win);
            emit_event(*win, CloseRequestedEvent {});
        } break;
        case k_xcb_ge_generic: {
            const auto & generic_event = *reinterpret_cast<const xcb_ge_generic_event_t *>(event_uh.get());
            if (display.m_xinput_ready and generic_event.extension == display.m_xinput_opcode and generic_event.event_type == k_xcb_xi_raw_motion) {
                handle_xinput_raw_motion(display, *reinterpret_cast<const xcb_input_raw_motion_event_t *>(event_uh.get()));
            }
        } break;
        default: break;
    }
}

void init_xinput2(XcbDisplayData & d) noexcept
{
    const auto & api = *d.m_api_p;
    if (not api.m_has_xinput or not api.xinput_id) { return; }
    const auto * ext = api.get_extension_data(d.m_connection, api.xinput_id);
    if (not ext or not ext->present) { return; }
    const auto c = api.input_xi_query_version(d.m_connection, 2u, 0u);
    const XcbPtr<xcb_input_xi_query_version_reply_t> r {api.input_xi_query_version_reply(d.m_connection, c, nullptr)};
    if (not r or r->major_version < 2u) { return; }
    d.m_xinput_ready = true;
    d.m_xinput_opcode = ext->major_opcode;
    struct {
        xcb_input_event_mask_t head;
        std::uint32_t mask;
    } xi_mask {{k_xcb_xi_all_master_devices, 1u}, 1u << k_xcb_xi_raw_motion};
    api.input_xi_select_events(d.m_connection, d.m_screen->root, 1u, &xi_mask.head);
}

} // namespace

std::error_code display_init(LinuxDisplayStorage & storage, DisplayHost host) noexcept
{
    const auto & api = load_xcb_api();
    if (not api.m_loaded) { return make_error_code(errc::platform_init_failed); }

    auto * d = std::construct_at(reinterpret_cast<XcbDisplayData *>(storage.m_backend_storage), host);
    d->m_api_p = &api;
    const auto fail = [&]() noexcept {
        display_shutdown(storage, host);
        return make_error_code(errc::platform_init_failed);
    };
    if (not d->m_wake_event_fd.open()) { return fail(); }

    int screen_idx = 0;
    d->m_connection = api.connect(nullptr, &screen_idx);
    if (not d->m_connection or api.connection_has_error(d->m_connection)) { return fail(); }

    auto iter = api.setup_roots_iterator(api.get_setup(d->m_connection));
    for (int i = 0; i < screen_idx and iter.rem > 0; ++i) { api.screen_next(&iter); }
    d->m_screen = iter.data;
    if (not d->m_screen) { return fail(); }

    d->m_atom_utf8_string = intern_atom(api, d->m_connection, "UTF8_STRING");
    d->m_atom_wm_protocols = intern_atom(api, d->m_connection, "WM_PROTOCOLS");
    d->m_atom_wm_delete_window = intern_atom(api, d->m_connection, "WM_DELETE_WINDOW");
    d->m_atom_wm_change_state = intern_atom(api, d->m_connection, "WM_CHANGE_STATE");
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

    init_xinput2(*d);
    api.flush(d->m_connection);
    return {};
}

void display_shutdown(LinuxDisplayStorage & storage, DisplayHost) noexcept
{
    auto & d = as_disp(storage);
    d.m_peeked_event_uh.reset();
    if (d.m_connection) {
        if (d.m_blank_cursor != k_xcb_none) { d.m_api_p->free_cursor(d.m_connection, d.m_blank_cursor); }
        d.m_api_p->disconnect(d.m_connection);
        d.m_connection = nullptr;
    }
    d.m_wake_event_fd.close();
    std::destroy_at(&d);
}

std::expected<MonitorInfo, std::error_code> get_primary_monitor(const LinuxDisplayStorage & storage) noexcept
{
    std::array<MonitorInfo, 16> displays {};
    const std::size_t total = enumerate_displays(as_disp(storage), displays);
    const std::size_t filled = std::min(total, displays.size());
    if (filled == 0u) { return make_fallback_display_info(); }
    const auto span = std::span<const MonitorInfo> {displays.data(), filled};
    const auto it = stdr::find_if(span, &MonitorInfo::isPrimary);
    if (it != span.end()) { return *it; }
    return span.front();
}

std::size_t get_monitor_count(const LinuxDisplayStorage & storage) noexcept
{
    return enumerate_displays(as_disp(storage), {});
}

std::expected<MonitorInfo, std::error_code> get_monitor(const LinuxDisplayStorage & storage, std::size_t index) noexcept
{
    std::array<MonitorInfo, 16> displays {};
    const std::size_t total = enumerate_displays(as_disp(storage), displays);
    const std::size_t filled = std::min(total, displays.size());
    if (index >= filled) { return std::unexpected(make_error_code(errc::invalid_argument)); }
    return displays[index];
}

std::span<MonitorInfo> query_monitors(const LinuxDisplayStorage & storage, std::span<MonitorInfo> out) noexcept
{
    const std::size_t total = enumerate_displays(as_disp(storage), out);
    return out.first(std::min(total, out.size()));
}

std::expected<std::size_t, std::error_code> dispatch_os_events(LinuxDisplayStorage & storage, DisplayHost host) noexcept
{
    auto & display = as_disp(storage);
    if (display.m_api_p->connection_has_error(display.m_connection)) {
        return std::unexpected(make_error_code(errc::platform_init_failed));
    }
    display.m_api_p->flush(display.m_connection);
    std::size_t processed = 0u;
    while (auto event_uh = pop_next_xcb_event(display)) {
        dispatch_xcb_event(display, std::move(event_uh));
        ++processed;
    }
    if (host.takeWakePending()) { display.m_wake_event_fd.drain(); }
    return processed;
}

std::error_code wait_until(LinuxDisplayStorage & storage, DisplayHost host, std::optional<clock_t::time_point> deadline) noexcept
{
    auto & display = as_disp(storage);
    if (display.m_api_p->connection_has_error(display.m_connection)) { return make_error_code(errc::platform_init_failed); }
    if (host.takeWakePending()) { display.m_wake_event_fd.drain(); return {}; }
    if (display.m_peeked_event_uh) { return {}; }
    if (auto * queued = display.m_api_p->poll_for_queued_event(display.m_connection)) {
        display.m_peeked_event_uh.reset(queued);
        return {};
    }
    display.m_api_p->flush(display.m_connection);

    std::array<pollfd, 2> fds {{
        {.fd = display.m_api_p->get_file_descriptor(display.m_connection), .events = POLLIN, .revents = 0},
        {.fd = display.m_wake_event_fd.getFd(), .events = POLLIN, .revents = 0},
    }};
    int poll_result = 0;
    do {
        const int timeout_ms = compute_poll_timeout_ms(deadline);
        poll_result = ::poll(fds.data(), fds.size(), timeout_ms);
    } while (poll_result < 0 and errno == EINTR);
    if (poll_result < 0) { return make_error_code(errc::platform_init_failed); }
    if (fds[1].revents & POLLIN) {
        display.m_wake_event_fd.drain();
        host.clearWakePending();
    }
    return {};
}

bool has_pending_os_events(const LinuxDisplayStorage & storage) noexcept
{
    const auto & display = as_disp(storage);
    if (display.m_peeked_event_uh) { return true; }
    pollfd pfd {.fd = display.m_api_p->get_file_descriptor(display.m_connection), .events = POLLIN, .revents = 0};
    return ::poll(&pfd, 1u, 0) > 0;
}

void wake(LinuxDisplayStorage & storage) noexcept
{
    as_disp(storage).m_wake_event_fd.signal();
}

std::error_code window_create(
    LinuxDisplayStorage & display_storage, PlatformWindowStorage & win_storage, DisplayHost host,
    WindowSlotIndex slot_index, WindowId id, const WindowOptions & options,
    win::platform::XcbWindowHandle & out_handle, WindowStateSnapshot & out_initial_state) noexcept
{
    auto & display = as_disp(display_storage);

    const MonitorInfo primary = get_primary_monitor(display_storage).value_or(make_fallback_display_info());
    const LogicalSize logical_size = resolve_initial_logical_size(options, primary);
    const PixelSize pixel_size {
        scale_logical_to_pixel(logical_size.m_width, display.m_dpi_scale),
        scale_logical_to_pixel(logical_size.m_height, display.m_dpi_scale),
    };
    const Position pos = options.getPosition().value_or(Position {
        primary.m_work_origin.m_x + static_cast<std::int32_t>(std::max<std::int64_t>(0, (static_cast<std::int64_t>(primary.m_work_size.m_width) - pixel_size.m_width) / 2)),
        primary.m_work_origin.m_y + static_cast<std::int32_t>(std::max<std::int64_t>(0, (static_cast<std::int64_t>(primary.m_work_size.m_height) - pixel_size.m_height) / 2)),
    });

    const xcb_window_t window_id = display.m_api_p->generate_id(display.m_connection);
    const std::uint32_t value_mask = k_xcb_cw_back_pixel | k_xcb_cw_event_mask;
    const std::array<std::uint32_t, 2> value_list {
        display.m_screen->black_pixel,
        k_xcb_event_mask_key_press | k_xcb_event_mask_key_release |
        k_xcb_event_mask_button_press | k_xcb_event_mask_button_release |
        k_xcb_event_mask_enter_window | k_xcb_event_mask_leave_window |
        k_xcb_event_mask_pointer_motion | k_xcb_event_mask_structure_notify |
        k_xcb_event_mask_focus_change | k_xcb_event_mask_property_change,
    };
    display.m_api_p->create_window(
        display.m_connection, k_xcb_copy_from_parent, window_id, display.m_screen->root,
        static_cast<std::int16_t>(pos.m_x), static_cast<std::int16_t>(pos.m_y),
        static_cast<std::uint16_t>(pixel_size.m_width), static_cast<std::uint16_t>(pixel_size.m_height),
        0u, k_xcb_window_class_input_output, display.m_screen->root_visual, value_mask, value_list.data());

    auto * win = std::construct_at(reinterpret_cast<XcbWindowData *>(win_storage.m_bytes), host);
    win->m_native_window = window_id;
    win->m_slot_index = slot_index;
    win->m_id = id;
    win->m_min_size = options.getMinSize().value_or(LogicalSize {});
    win->m_max_size = options.getMaxSize().value_or(LogicalSize {});
    win->m_resizable = utils::has_flags(options.getFlags(), EWindowFlags::Resizable);
    win->m_borderless = utils::has_flags(options.getFlags(), EWindowFlags::Borderless);

    const bool hidden = utils::has_flags(options.getFlags(), EWindowFlags::Hidden);
    const EWindowMode initial_mode = options.getMode();
    win->m_mapped_requested = not hidden;
    win->m_state = WindowStateSnapshot {
        .m_pixel_size = pixel_size,
        .m_logical_size = logical_size,
        .m_position = pos,
        .m_scale = {display.m_dpi_scale, display.m_dpi_scale},
        .m_resize_epoch = 1u,
        .m_window_mode = initial_mode,
        .m_cursor_mode = options.getCursorMode(),
        .m_visible = not hidden,
        .m_focused = false,
        .m_close_requested = false,
    };

    if (display.m_atom_wm_protocols != k_xcb_none and display.m_atom_wm_delete_window != k_xcb_none) {
        display.m_api_p->change_property(display.m_connection, k_xcb_prop_mode_replace, window_id, display.m_atom_wm_protocols, k_xcb_atom_atom, 32u, 1u, &display.m_atom_wm_delete_window);
    }
    window_set_title(display_storage, win_storage, options.getTitle());
    {
        std::string_view app_id = options.getPlatformOptions().getAppId();
        if (app_id.empty()) { app_id = config::k_default_app_id; }
        const std::string_view clipped = app_id.substr(0u, std::min<std::size_t>(app_id.size(), 120u));
        std::array<char, 256> wm_class {};
        stdr::copy(clipped, wm_class.begin());
        stdr::copy(clipped, wm_class.begin() + static_cast<std::ptrdiff_t>(clipped.size() + 1u));
        display.m_api_p->change_property(display.m_connection, k_xcb_prop_mode_replace, window_id, k_xcb_atom_wm_class, k_xcb_atom_string, 8u, static_cast<std::uint32_t>((clipped.size() + 1u) * 2u), wm_class.data());
    }
    apply_size_hints(display, *win);
    if (win->m_borderless) { apply_borderless_hint(display, *win); }

    apply_unmapped_net_wm_state(display, window_id, initial_mode);

    if (not hidden) {
        display.m_api_p->map_window(display.m_connection, window_id);
        if (initial_mode == EWindowMode::Minimized) { send_wm_change_state_iconic(display, window_id); }
    }
    display.m_api_p->flush(display.m_connection);

    out_handle = win::platform::XcbWindowHandle {.m_connection = display.m_connection, .m_window = window_id};
    out_initial_state = win->m_state;
    return {};
}

void window_destroy(LinuxDisplayStorage & display_storage, PlatformWindowStorage & win_storage, DisplayHost) noexcept
{
    auto & display = as_disp(display_storage);
    auto & win = as_win(win_storage);
    if (win.m_native_window != k_xcb_none and display.m_connection) {
        if (display.m_focused_window_id == win.m_id) { display.m_focused_window_id = WindowId::Invalid; }
        if (win.m_pointer_grabbed) {
            display.m_api_p->ungrab_pointer(display.m_connection, k_xcb_current_time);
            win.m_pointer_grabbed = false;
        }
        set_cursor_visible(display, win, true);
        display.m_api_p->destroy_window(display.m_connection, win.m_native_window);
        display.m_api_p->flush(display.m_connection);
        win.m_native_window = k_xcb_none;
    }
    std::destroy_at(&win);
}

std::error_code window_show(LinuxDisplayStorage & display_storage, PlatformWindowStorage & win_storage) noexcept
{
    auto & display = as_disp(display_storage);
    auto & win = as_win(win_storage);
    win.m_mapped_requested = true;
    display.m_api_p->map_window(display.m_connection, win.m_native_window);
    if (win.m_state.m_window_mode == EWindowMode::Minimized) { send_wm_change_state_iconic(display, win.m_native_window); }
    display.m_api_p->flush(display.m_connection);
    win.m_state.m_visible = true;
    publish_state(win);
    return {};
}

std::error_code window_hide(LinuxDisplayStorage & display_storage, PlatformWindowStorage & win_storage) noexcept
{
    auto & display = as_disp(display_storage);
    auto & win = as_win(win_storage);
    win.m_mapped_requested = false;
    display.m_api_p->unmap_window(display.m_connection, win.m_native_window);
    display.m_api_p->flush(display.m_connection);
    win.m_state.m_visible = false;
    publish_state(win);
    sync_cursor_capture(display, win);
    return {};
}

std::error_code window_focus(LinuxDisplayStorage & display_storage, PlatformWindowStorage & win_storage) noexcept
{
    auto & display = as_disp(display_storage);
    auto & win = as_win(win_storage);
    if (display.m_atom_net_active_window != k_xcb_none) {
        xcb_client_message_event_t msg {};
        msg.response_type = k_xcb_client_message;
        msg.format = 32u;
        msg.window = win.m_native_window;
        msg.type = display.m_atom_net_active_window;
        msg.data.data32[0] = 1u;
        display.m_api_p->send_event(display.m_connection, 0u, display.m_screen->root, k_xcb_event_mask_substructure_redirect | k_xcb_event_mask_substructure_notify, reinterpret_cast<const char *>(&msg));
    }
    display.m_api_p->set_input_focus(display.m_connection, k_xcb_input_focus_parent, win.m_native_window, k_xcb_current_time);
    display.m_api_p->flush(display.m_connection);
    return {};
}

std::error_code window_set_title(LinuxDisplayStorage & display_storage, PlatformWindowStorage & win_storage, std::string_view utf8_title) noexcept
{
    auto & display = as_disp(display_storage);
    auto & win = as_win(win_storage);
    const char * data = "";
    if (not utf8_title.empty()) { data = utf8_title.data(); }
    const auto title_length = static_cast<std::uint32_t>(utf8_title.size());
    if (display.m_atom_net_wm_name != k_xcb_none and display.m_atom_utf8_string != k_xcb_none) {
        display.m_api_p->change_property(display.m_connection, k_xcb_prop_mode_replace, win.m_native_window, display.m_atom_net_wm_name, display.m_atom_utf8_string, 8u, title_length, data);
    }
    display.m_api_p->change_property(display.m_connection, k_xcb_prop_mode_replace, win.m_native_window, k_xcb_atom_wm_name, k_xcb_atom_string, 8u, title_length, data);
    display.m_api_p->flush(display.m_connection);
    return {};
}

std::error_code window_set_logical_size(LinuxDisplayStorage & display_storage, PlatformWindowStorage & win_storage, LogicalSize size) noexcept
{
    auto & display = as_disp(display_storage);
    auto & win = as_win(win_storage);
    const PixelSize pixel_size {scale_logical_to_pixel(size.m_width, display.m_dpi_scale), scale_logical_to_pixel(size.m_height, display.m_dpi_scale)};
    const bool size_changed = (pixel_size != win.m_state.m_pixel_size) or (size != win.m_state.m_logical_size);
    const std::array<std::uint32_t, 2> configure_values {pixel_size.m_width, pixel_size.m_height};
    display.m_api_p->configure_window(display.m_connection, win.m_native_window, k_xcb_config_window_width | k_xcb_config_window_height, configure_values.data());
    if (size_changed) {
        win.m_state.m_pixel_size = pixel_size;
        win.m_state.m_logical_size = size;
        ++win.m_state.m_resize_epoch;
    }
    if (not win.m_resizable) { apply_size_hints(display, win); }
    display.m_api_p->flush(display.m_connection);
    if (size_changed) {
        publish_state(win);
        emit_event(win, ResizeEvent {.m_pixel_size = pixel_size, .m_logical_size = size, .m_resize_epoch = win.m_state.m_resize_epoch});
    }
    return {};
}

std::error_code window_set_position(LinuxDisplayStorage & display_storage, PlatformWindowStorage & win_storage, Position position) noexcept
{
    auto & display = as_disp(display_storage);
    auto & win = as_win(win_storage);
    const std::array<std::int32_t, 2> configure_values {position.m_x, position.m_y};
    display.m_api_p->configure_window(display.m_connection, win.m_native_window, k_xcb_config_window_x | k_xcb_config_window_y, configure_values.data());
    display.m_api_p->flush(display.m_connection);
    win.m_state.m_position = position;
    publish_state(win);
    return {};
}

std::error_code window_set_mode(LinuxDisplayStorage & display_storage, PlatformWindowStorage & win_storage, EWindowMode mode) noexcept
{
    auto & display = as_disp(display_storage);
    auto & win = as_win(win_storage);
    const EWindowMode prev_mode = win.m_state.m_window_mode;
    if (mode == prev_mode) { return {}; }
    if (not win.m_mapped_requested) {
        apply_unmapped_net_wm_state(display, win.m_native_window, mode);
        display.m_api_p->flush(display.m_connection);
        win.m_state.m_window_mode = mode;
        publish_state(win);
        emit_event(win, WindowModeChangedEvent {.m_mode = mode});
        return {};
    }
    switch (mode) {
        case EWindowMode::Windowed: {
            if (prev_mode == EWindowMode::Minimized) { display.m_api_p->map_window(display.m_connection, win.m_native_window); }
            send_net_wm_state(display, win.m_native_window, 0u, display.m_atom_net_wm_state_fullscreen);
            send_net_wm_state(display, win.m_native_window, 0u, display.m_atom_net_wm_state_maximized_vert, display.m_atom_net_wm_state_maximized_horz);
        } break;
        case EWindowMode::Maximized: {
            if (prev_mode == EWindowMode::Minimized) { display.m_api_p->map_window(display.m_connection, win.m_native_window); }
            send_net_wm_state(display, win.m_native_window, 0u, display.m_atom_net_wm_state_fullscreen);
            send_net_wm_state(display, win.m_native_window, 1u, display.m_atom_net_wm_state_maximized_vert, display.m_atom_net_wm_state_maximized_horz);
        } break;
        case EWindowMode::Fullscreen: {
            if (prev_mode == EWindowMode::Minimized) { display.m_api_p->map_window(display.m_connection, win.m_native_window); }
            send_net_wm_state(display, win.m_native_window, 0u, display.m_atom_net_wm_state_maximized_vert, display.m_atom_net_wm_state_maximized_horz);
            send_net_wm_state(display, win.m_native_window, 1u, display.m_atom_net_wm_state_fullscreen);
        } break;
        case EWindowMode::Minimized: {
            send_wm_change_state_iconic(display, win.m_native_window);
        } break;
    }
    display.m_api_p->flush(display.m_connection);
    win.m_state.m_window_mode = mode;
    publish_state(win);
    sync_cursor_capture(display, win);
    emit_event(win, WindowModeChangedEvent {.m_mode = mode});
    return {};
}

std::error_code window_set_resizable(LinuxDisplayStorage & display_storage, PlatformWindowStorage & win_storage, bool resizable) noexcept
{
    auto & display = as_disp(display_storage);
    auto & win = as_win(win_storage);
    win.m_resizable = resizable;
    apply_size_hints(display, win);
    display.m_api_p->flush(display.m_connection);
    return {};
}

std::error_code window_set_borderless(LinuxDisplayStorage & display_storage, PlatformWindowStorage & win_storage, bool borderless) noexcept
{
    auto & display = as_disp(display_storage);
    auto & win = as_win(win_storage);
    win.m_borderless = borderless;
    apply_borderless_hint(display, win);
    display.m_api_p->flush(display.m_connection);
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
    emit_event(win, CursorModeChangedEvent {.m_mode = mode});
    return {};
}

} // namespace lcf::win::details::platform::linux_xcb

#include "platform/platform.h"

#include "platform/linux/linux_common.h"
#include "platform/linux/wayland_backend.h"
#include "platform/linux/xcb_backend.h"

#include <window/error.h>

#include <concepts>
#include <cstdlib>
#include <expected>
#include <memory>
#include <new>
#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>

namespace lcf::win::details::platform {

using linux_detail::LinuxDisplayStorage;
using linux_detail::as_linux_display;

namespace {

bool env_non_empty(const char * name) noexcept
{
    const char * env_value = std::getenv(name);
    return env_value != nullptr and env_value[0] != '\0';
}

template <typename Storage, typename WaylandFn, typename XcbFn, typename... Args>
auto dispatch_backend(Storage & storage, WaylandFn wayland_fn, XcbFn xcb_fn, Args &&... args) noexcept
{
    auto & linux_display = as_linux_display(storage);
    using Result = decltype(wayland_fn(linux_display, std::forward<Args>(args)...));
    switch (linux_display.m_backend_kind) {
        case BackendKind::eWayland: return wayland_fn(linux_display, std::forward<Args>(args)...);
        case BackendKind::eXcb: return xcb_fn(linux_display, std::forward<Args>(args)...);
        default: break;
    }
    if constexpr (std::is_void_v<Result>) { return; }
    else if constexpr (std::same_as<Result, std::error_code>) { return make_error_code(errc::platform_not_supported); }
    else if constexpr (requires { typename Result::error_type; }) { return Result {std::unexpected(make_error_code(errc::platform_not_supported))}; }
    else { return Result {}; }
}

} // namespace

BackendKind backend_kind(const PlatformDisplayStorage & storage) noexcept
{
    return as_linux_display(storage).m_backend_kind;
}

std::error_code display_init(PlatformDisplayStorage & storage, DisplayHost host, const win::platform::DisplayOptions & options) noexcept
{
    auto * linux_display_p = std::construct_at(reinterpret_cast<LinuxDisplayStorage *>(storage.m_bytes));
    using Pref = win::platform::DisplayOptions::BackendPreference;
    Pref preference = options.getBackendPreference();
    if (const char * env_value = std::getenv("LCF_WINDOW_BACKEND"); env_value and env_value[0] != '\0') {
        const std::string_view backend_name {env_value};
        if (backend_name == "wayland") { preference = Pref::eWaylandOnly; }
        else if (backend_name == "xcb" or backend_name == "x11") { preference = Pref::eXcbOnly; }
    }

    const auto try_backend = [&](auto init_fn, BackendKind kind) noexcept -> std::error_code {
        if (const auto ec = init_fn(*linux_display_p, host)) { return ec; }
        linux_display_p->m_backend_kind = kind;
        return {};
    };
    const auto try_wayland = [&]() noexcept { return try_backend(&linux_wayland::display_init, BackendKind::eWayland); };
    const auto try_xcb = [&]() noexcept { return try_backend(&linux_xcb::display_init, BackendKind::eXcb); };
    const auto fail = [&](std::error_code ec) noexcept {
        std::destroy_at(linux_display_p);
        return ec;
    };
    const auto try_ordered = [&](const char * first_env, auto first_try, const char * second_env, auto second_try) noexcept -> std::error_code {
        std::error_code last_ec = make_error_code(errc::platform_init_failed);
        if (env_non_empty(first_env)) {
            last_ec = first_try();
            if (not last_ec) { return {}; }
        }
        if (env_non_empty(second_env)) {
            last_ec = second_try();
            if (not last_ec) { return {}; }
        }
        return fail(last_ec);
    };

    switch (preference) {
        case Pref::eWaylandOnly: {
            if (const auto ec = try_wayland()) { return fail(ec); }
            return {};
        }
        case Pref::eXcbOnly: {
            if (const auto ec = try_xcb()) { return fail(ec); }
            return {};
        }
        case Pref::ePreferXcb: return try_ordered("DISPLAY", try_xcb, "WAYLAND_DISPLAY", try_wayland);
        case Pref::eAuto:
        default: return try_ordered("WAYLAND_DISPLAY", try_wayland, "DISPLAY", try_xcb);
    }
}

void display_shutdown(PlatformDisplayStorage & storage, DisplayHost host) noexcept
{
    dispatch_backend(storage, &linux_wayland::display_shutdown, &linux_xcb::display_shutdown, host);
    auto & linux_display = as_linux_display(storage);
    linux_display.m_backend_kind = BackendKind::eUnknown;
    std::destroy_at(&linux_display);
}

std::expected<MonitorInfo, std::error_code> get_primary_monitor(const PlatformDisplayStorage & storage) noexcept
{ return dispatch_backend(storage, &linux_wayland::get_primary_monitor, &linux_xcb::get_primary_monitor); }

std::size_t get_monitor_count(const PlatformDisplayStorage & storage) noexcept
{ return dispatch_backend(storage, &linux_wayland::get_monitor_count, &linux_xcb::get_monitor_count); }

std::expected<MonitorInfo, std::error_code> get_monitor(const PlatformDisplayStorage & storage, std::size_t index) noexcept
{ return dispatch_backend(storage, &linux_wayland::get_monitor, &linux_xcb::get_monitor, index); }

std::span<MonitorInfo> query_monitors(const PlatformDisplayStorage & storage, std::span<MonitorInfo> out) noexcept
{ return dispatch_backend(storage, &linux_wayland::query_monitors, &linux_xcb::query_monitors, out); }

std::expected<std::size_t, std::error_code> dispatch_os_events(PlatformDisplayStorage & storage, DisplayHost host) noexcept
{ return dispatch_backend(storage, &linux_wayland::dispatch_os_events, &linux_xcb::dispatch_os_events, host); }

std::error_code wait_until(PlatformDisplayStorage & storage, DisplayHost host, std::optional<std::chrono::steady_clock::time_point> deadline) noexcept
{ return dispatch_backend(storage, &linux_wayland::wait_until, &linux_xcb::wait_until, host, deadline); }

bool has_pending_os_events(const PlatformDisplayStorage & storage) noexcept
{ return dispatch_backend(storage, &linux_wayland::has_pending_os_events, &linux_xcb::has_pending_os_events); }

void wake(PlatformDisplayStorage & storage) noexcept
{ dispatch_backend(storage, &linux_wayland::wake, &linux_xcb::wake); }

std::error_code window_create(
    PlatformDisplayStorage & display_storage, PlatformWindowStorage & window_storage, DisplayHost host,
    WindowSlotIndex slot_index, WindowId id, const WindowOptions & options,
    win::platform::WindowHandle & out_handle, WindowStateSnapshot & out_initial_state) noexcept
{
    auto & linux_display = as_linux_display(display_storage);
    switch (linux_display.m_backend_kind) {
        case BackendKind::eWayland: {
            win::platform::WaylandWindowHandle handle {};
            if (const auto ec = linux_wayland::window_create(linux_display, window_storage, host, slot_index, id, options, handle, out_initial_state)) { return ec; }
            out_handle = handle;
            return {};
        }
        case BackendKind::eXcb: {
            win::platform::XcbWindowHandle handle {};
            if (const auto ec = linux_xcb::window_create(linux_display, window_storage, host, slot_index, id, options, handle, out_initial_state)) { return ec; }
            out_handle = handle;
            return {};
        }
        default: { return make_error_code(errc::platform_not_supported); }
    }
}

void window_destroy(PlatformDisplayStorage & display, PlatformWindowStorage & win, DisplayHost host) noexcept
{ dispatch_backend(display, &linux_wayland::window_destroy, &linux_xcb::window_destroy, win, host); }

std::error_code window_show(PlatformDisplayStorage & display, PlatformWindowStorage & win) noexcept
{ return dispatch_backend(display, &linux_wayland::window_show, &linux_xcb::window_show, win); }

std::error_code window_hide(PlatformDisplayStorage & display, PlatformWindowStorage & win) noexcept
{ return dispatch_backend(display, &linux_wayland::window_hide, &linux_xcb::window_hide, win); }

std::error_code window_focus(PlatformDisplayStorage & display, PlatformWindowStorage & win) noexcept
{ return dispatch_backend(display, &linux_wayland::window_focus, &linux_xcb::window_focus, win); }

std::error_code window_set_title(PlatformDisplayStorage & display, PlatformWindowStorage & win, std::string_view utf8_title) noexcept
{ return dispatch_backend(display, &linux_wayland::window_set_title, &linux_xcb::window_set_title, win, utf8_title); }

std::error_code window_set_logical_size(PlatformDisplayStorage & display, PlatformWindowStorage & win, LogicalSize size) noexcept
{ return dispatch_backend(display, &linux_wayland::window_set_logical_size, &linux_xcb::window_set_logical_size, win, size); }

std::error_code window_set_position(PlatformDisplayStorage & display, PlatformWindowStorage & win, Position position) noexcept
{ return dispatch_backend(display, &linux_wayland::window_set_position, &linux_xcb::window_set_position, win, position); }

std::error_code window_set_mode(PlatformDisplayStorage & display, PlatformWindowStorage & win, WindowMode mode) noexcept
{ return dispatch_backend(display, &linux_wayland::window_set_mode, &linux_xcb::window_set_mode, win, mode); }

std::error_code window_set_resizable(PlatformDisplayStorage & display, PlatformWindowStorage & win, bool resizable) noexcept
{ return dispatch_backend(display, &linux_wayland::window_set_resizable, &linux_xcb::window_set_resizable, win, resizable); }

std::error_code window_set_borderless(PlatformDisplayStorage & display, PlatformWindowStorage & win, bool borderless) noexcept
{ return dispatch_backend(display, &linux_wayland::window_set_borderless, &linux_xcb::window_set_borderless, win, borderless); }

std::error_code window_set_cursor_mode(PlatformDisplayStorage & display, PlatformWindowStorage & win, CursorMode mode) noexcept
{ return dispatch_backend(display, &linux_wayland::window_set_cursor_mode, &linux_xcb::window_set_cursor_mode, win, mode); }

} // namespace lcf::win::details::platform

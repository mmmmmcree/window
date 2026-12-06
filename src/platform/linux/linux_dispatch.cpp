#include "platform/platform.h"

#include "platform/linux/linux_common.h"
#include "platform/linux/wayland_backend.h"
#include "platform/linux/xcb_backend.h"

#include <window/core/error.h>

#include <cstdlib>
#include <new>
#include <string_view>

namespace lcf::win::details::platform {

using linux_detail::LinuxDisplayStorage;
using linux_detail::as_linux_display;

namespace {

bool env_non_empty(const char * name) noexcept
{
    const char * val = std::getenv(name);
    return val != nullptr and val[0] != '\0';
}

} // namespace

BackendKind backend_kind(const PlatformDisplayStorage & storage) noexcept
{
    return as_linux_display(storage).m_backend_kind;
}

std::error_code display_init(PlatformDisplayStorage & storage, DisplayHost host, const win::platform::DisplayOptions & options) noexcept
{
    auto * slot = ::new (storage.m_bytes) LinuxDisplayStorage {};
    using Pref = win::platform::DisplayOptions::BackendPreference;
    Pref pref = options.getBackendPreference();
    if (const char * env = std::getenv("LCF_WINDOW_BACKEND"); env and env[0] != '\0') {
        const std::string_view env_sv {env};
        if (env_sv == "wayland") { pref = Pref::eWaylandOnly; }
        else if (env_sv == "xcb" or env_sv == "x11") { pref = Pref::eXcbOnly; }
    }

    const auto try_wayland = [&]() noexcept -> std::error_code {
        if (const auto ec = linux_wayland::display_init(*slot, host); not ec) {
            slot->m_backend_kind = BackendKind::eWayland;
            return {};
        } else { return ec; }
    };
    const auto try_xcb = [&]() noexcept -> std::error_code {
        if (const auto ec = linux_xcb::display_init(*slot, host); not ec) {
            slot->m_backend_kind = BackendKind::eXcb;
            return {};
        } else { return ec; }
    };

    switch (pref) {
        case Pref::eWaylandOnly: { return try_wayland(); }
        case Pref::eXcbOnly: { return try_xcb(); }
        case Pref::ePreferXcb: {
            if (env_non_empty("DISPLAY") and not try_xcb()) { return {}; }
            if (env_non_empty("WAYLAND_DISPLAY") and not try_wayland()) { return {}; }
        } break;
        case Pref::eAuto:
        default: {
            if (env_non_empty("WAYLAND_DISPLAY") and not try_wayland()) { return {}; }
            if (env_non_empty("DISPLAY") and not try_xcb()) { return {}; }
        } break;
    }

    return make_error_code(errc::platform_init_failed);
}

void display_shutdown(PlatformDisplayStorage & storage, DisplayHost host) noexcept
{
    auto & slot = as_linux_display(storage);
    switch (slot.m_backend_kind) {
        case BackendKind::eWayland: { linux_wayland::display_shutdown(slot, host); } break;
        case BackendKind::eXcb: { linux_xcb::display_shutdown(slot, host); } break;
        default: break;
    }
    slot.m_backend_kind = BackendKind::eUnknown;
    slot.~LinuxDisplayStorage();
}

std::expected<DisplayInfo, std::error_code> get_primary_display(const PlatformDisplayStorage & storage) noexcept
{
    const auto & slot = as_linux_display(storage);
    switch (slot.m_backend_kind) {
        case BackendKind::eWayland: { return linux_wayland::get_primary_display(slot); }
        case BackendKind::eXcb: { return linux_xcb::get_primary_display(slot); }
        default: { return std::unexpected(make_error_code(errc::platform_not_supported)); }
    }
}

std::size_t get_display_count(const PlatformDisplayStorage & storage) noexcept
{
    const auto & slot = as_linux_display(storage);
    switch (slot.m_backend_kind) {
        case BackendKind::eWayland: { return linux_wayland::get_display_count(slot); }
        case BackendKind::eXcb: { return linux_xcb::get_display_count(slot); }
        default: { return 0u; }
    }
}

std::expected<DisplayInfo, std::error_code> get_display(const PlatformDisplayStorage & storage, std::size_t index) noexcept
{
    const auto & slot = as_linux_display(storage);
    switch (slot.m_backend_kind) {
        case BackendKind::eWayland: { return linux_wayland::get_display(slot, index); }
        case BackendKind::eXcb: { return linux_xcb::get_display(slot, index); }
        default: { return std::unexpected(make_error_code(errc::platform_not_supported)); }
    }
}

std::span<DisplayInfo> query_displays(const PlatformDisplayStorage & storage, std::span<DisplayInfo> out) noexcept
{
    const auto & slot = as_linux_display(storage);
    switch (slot.m_backend_kind) {
        case BackendKind::eWayland: { return linux_wayland::query_displays(slot, out); }
        case BackendKind::eXcb: { return linux_xcb::query_displays(slot, out); }
        default: { return {}; }
    }
}

StepReport drive_one(PlatformDisplayStorage & storage, DisplayHost host) noexcept
{
    auto & slot = as_linux_display(storage);
    switch (slot.m_backend_kind) {
        case BackendKind::eWayland: { return linux_wayland::drive_one(slot, host); }
        case BackendKind::eXcb: { return linux_xcb::drive_one(slot, host); }
        default: { return StepReport::make_from_error_code(make_error_code(errc::platform_not_supported)); }
    }
}

StepReport pump_events(PlatformDisplayStorage & storage, DisplayHost host, std::size_t max_count) noexcept
{
    auto & slot = as_linux_display(storage);
    switch (slot.m_backend_kind) {
        case BackendKind::eWayland: { return linux_wayland::pump_events(slot, host, max_count); }
        case BackendKind::eXcb: { return linux_xcb::pump_events(slot, host, max_count); }
        default: { return StepReport::make_from_error_code(make_error_code(errc::platform_not_supported)); }
    }
}

std::error_code wait_until(PlatformDisplayStorage & storage, DisplayHost host, std::chrono::steady_clock::time_point deadline) noexcept
{
    auto & slot = as_linux_display(storage);
    switch (slot.m_backend_kind) {
        case BackendKind::eWayland: { return linux_wayland::wait_until(slot, host, deadline); }
        case BackendKind::eXcb: { return linux_xcb::wait_until(slot, host, deadline); }
        default: { return make_error_code(errc::platform_not_supported); }
    }
}

bool has_pending_os_events(const PlatformDisplayStorage & storage) noexcept
{
    const auto & slot = as_linux_display(storage);
    switch (slot.m_backend_kind) {
        case BackendKind::eWayland: { return linux_wayland::has_pending_os_events(slot); }
        case BackendKind::eXcb: { return linux_xcb::has_pending_os_events(slot); }
        default: { return false; }
    }
}

void wake(PlatformDisplayStorage & storage) noexcept
{
    auto & slot = as_linux_display(storage);
    switch (slot.m_backend_kind) {
        case BackendKind::eWayland: { linux_wayland::wake(slot); } break;
        case BackendKind::eXcb: { linux_xcb::wake(slot); } break;
        default: break;
    }
}

std::error_code window_create(
    PlatformDisplayStorage & display, PlatformWindowStorage & win, DisplayHost host,
    std::uint32_t slot_index, WindowId id, const WindowOptions & options,
    win::platform::WindowHandle & out_handle, WindowStateSnapshot & out_initial_state) noexcept
{
    auto & slot = as_linux_display(display);
    switch (slot.m_backend_kind) {
        case BackendKind::eWayland: {
            win::platform::WaylandWindowHandle handle {};
            const auto ec = linux_wayland::window_create(slot, win, host, slot_index, id, options, handle, out_initial_state);
            if (not ec) { out_handle = handle; }
            return ec;
        }
        case BackendKind::eXcb: {
            win::platform::XcbWindowHandle handle {};
            const auto ec = linux_xcb::window_create(slot, win, host, slot_index, id, options, handle, out_initial_state);
            if (not ec) { out_handle = handle; }
            return ec;
        }
        default: { return make_error_code(errc::platform_not_supported); }
    }
}

void window_destroy(PlatformDisplayStorage & display, PlatformWindowStorage & win, DisplayHost host) noexcept
{
    auto & slot = as_linux_display(display);
    switch (slot.m_backend_kind) {
        case BackendKind::eWayland: { linux_wayland::window_destroy(slot, win, host); } break;
        case BackendKind::eXcb: { linux_xcb::window_destroy(slot, win, host); } break;
        default: break;
    }
}

std::error_code window_show(PlatformDisplayStorage & display, PlatformWindowStorage & win) noexcept
{
    auto & slot = as_linux_display(display);
    switch (slot.m_backend_kind) {
        case BackendKind::eWayland: { return linux_wayland::window_show(slot, win); }
        case BackendKind::eXcb: { return linux_xcb::window_show(slot, win); }
        default: { return make_error_code(errc::platform_not_supported); }
    }
}

std::error_code window_hide(PlatformDisplayStorage & display, PlatformWindowStorage & win) noexcept
{
    auto & slot = as_linux_display(display);
    switch (slot.m_backend_kind) {
        case BackendKind::eWayland: { return linux_wayland::window_hide(slot, win); }
        case BackendKind::eXcb: { return linux_xcb::window_hide(slot, win); }
        default: { return make_error_code(errc::platform_not_supported); }
    }
}

std::error_code window_focus(PlatformDisplayStorage & display, PlatformWindowStorage & win) noexcept
{
    auto & slot = as_linux_display(display);
    switch (slot.m_backend_kind) {
        case BackendKind::eWayland: { return linux_wayland::window_focus(slot, win); }
        case BackendKind::eXcb: { return linux_xcb::window_focus(slot, win); }
        default: { return make_error_code(errc::platform_not_supported); }
    }
}

std::error_code window_set_title(PlatformDisplayStorage & display, PlatformWindowStorage & win, std::string_view utf8_title) noexcept
{
    auto & slot = as_linux_display(display);
    switch (slot.m_backend_kind) {
        case BackendKind::eWayland: { return linux_wayland::window_set_title(slot, win, utf8_title); }
        case BackendKind::eXcb: { return linux_xcb::window_set_title(slot, win, utf8_title); }
        default: { return make_error_code(errc::platform_not_supported); }
    }
}

std::error_code window_set_logical_size(PlatformDisplayStorage & display, PlatformWindowStorage & win, LogicalSize size) noexcept
{
    auto & slot = as_linux_display(display);
    switch (slot.m_backend_kind) {
        case BackendKind::eWayland: { return linux_wayland::window_set_logical_size(slot, win, size); }
        case BackendKind::eXcb: { return linux_xcb::window_set_logical_size(slot, win, size); }
        default: { return make_error_code(errc::platform_not_supported); }
    }
}

std::error_code window_set_position(PlatformDisplayStorage & display, PlatformWindowStorage & win, Position position) noexcept
{
    auto & slot = as_linux_display(display);
    switch (slot.m_backend_kind) {
        case BackendKind::eWayland: { return linux_wayland::window_set_position(slot, win, position); }
        case BackendKind::eXcb: { return linux_xcb::window_set_position(slot, win, position); }
        default: { return make_error_code(errc::platform_not_supported); }
    }
}

std::error_code window_set_mode(PlatformDisplayStorage & display, PlatformWindowStorage & win, WindowMode mode) noexcept
{
    auto & slot = as_linux_display(display);
    switch (slot.m_backend_kind) {
        case BackendKind::eWayland: { return linux_wayland::window_set_mode(slot, win, mode); }
        case BackendKind::eXcb: { return linux_xcb::window_set_mode(slot, win, mode); }
        default: { return make_error_code(errc::platform_not_supported); }
    }
}

std::error_code window_set_resizable(PlatformDisplayStorage & display, PlatformWindowStorage & win, bool resizable) noexcept
{
    auto & slot = as_linux_display(display);
    switch (slot.m_backend_kind) {
        case BackendKind::eWayland: { return linux_wayland::window_set_resizable(slot, win, resizable); }
        case BackendKind::eXcb: { return linux_xcb::window_set_resizable(slot, win, resizable); }
        default: { return make_error_code(errc::platform_not_supported); }
    }
}

std::error_code window_set_borderless(PlatformDisplayStorage & display, PlatformWindowStorage & win, bool borderless) noexcept
{
    auto & slot = as_linux_display(display);
    switch (slot.m_backend_kind) {
        case BackendKind::eWayland: { return linux_wayland::window_set_borderless(slot, win, borderless); }
        case BackendKind::eXcb: { return linux_xcb::window_set_borderless(slot, win, borderless); }
        default: { return make_error_code(errc::platform_not_supported); }
    }
}

std::error_code window_set_cursor_mode(PlatformDisplayStorage & display, PlatformWindowStorage & win, CursorMode mode) noexcept
{
    auto & slot = as_linux_display(display);
    switch (slot.m_backend_kind) {
        case BackendKind::eWayland: { return linux_wayland::window_set_cursor_mode(slot, win, mode); }
        case BackendKind::eXcb: { return linux_xcb::window_set_cursor_mode(slot, win, mode); }
        default: { return make_error_code(errc::platform_not_supported); }
    }
}

} // namespace lcf::win::details::platform

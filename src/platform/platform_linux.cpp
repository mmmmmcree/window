#include "platform/platform.h"

#include <window/core/error.h>

// Phase 2 Linux backend extension point:
// - Runtime dlopen of libxcb.so.1 (primary, works natively on X11 and XWayland) + optional libwayland-client.so.0.
// - Event wait via poll/epoll on display fd + eventfd for thread-safe wake().
// - ICCCM WM_DELETE_WINDOW, EWMH fullscreen/UTF-8 title, RandR monitor/DPI, XInput2 raw relative mouse.

namespace lcf::win::platform {

BackendKind backend_kind() noexcept
{
    return BackendKind::eXcb;
}

std::error_code display_init(PlatformDisplayStorage &, PlatformHost &) noexcept
{
    return make_error_code(errc::platform_not_supported);
}

void display_shutdown(PlatformDisplayStorage &, PlatformHost &) noexcept {}

std::expected<DisplayInfo, std::error_code> get_primary_display(const PlatformDisplayStorage &) noexcept
{
    return std::unexpected(make_error_code(errc::platform_not_supported));
}

std::size_t get_display_count(const PlatformDisplayStorage &) noexcept
{
    return 0u;
}

std::expected<DisplayInfo, std::error_code> get_display(const PlatformDisplayStorage &, std::size_t) noexcept
{
    return std::unexpected(make_error_code(errc::platform_not_supported));
}

std::span<DisplayInfo> query_displays(const PlatformDisplayStorage &, std::span<DisplayInfo>) noexcept
{
    return {};
}

StepReport drive_one(PlatformDisplayStorage &, PlatformHost &) noexcept
{
    return StepReport::make_from_error_code(make_error_code(errc::platform_not_supported));
}

StepReport pump_events(PlatformDisplayStorage &, PlatformHost &, std::size_t) noexcept
{
    return StepReport::make_from_error_code(make_error_code(errc::platform_not_supported));
}

std::error_code wait_until(PlatformDisplayStorage &, PlatformHost &, std::chrono::steady_clock::time_point) noexcept
{
    return make_error_code(errc::platform_not_supported);
}

bool has_pending_os_events(const PlatformDisplayStorage &) noexcept
{
    return false;
}

void wake(PlatformDisplayStorage &) noexcept {}

std::error_code window_create(
    PlatformDisplayStorage &, PlatformWindowStorage &, PlatformHost &,
    std::uint32_t, WindowId, const WindowCreateInfo &, WindowHandle &, WindowStateSnapshot &) noexcept
{
    return make_error_code(errc::platform_not_supported);
}

void window_destroy(PlatformDisplayStorage &, PlatformWindowStorage &, PlatformHost &) noexcept {}
std::error_code window_show(PlatformDisplayStorage &, PlatformWindowStorage &) noexcept { return make_error_code(errc::platform_not_supported); }
std::error_code window_hide(PlatformDisplayStorage &, PlatformWindowStorage &) noexcept { return make_error_code(errc::platform_not_supported); }
std::error_code window_focus(PlatformDisplayStorage &, PlatformWindowStorage &) noexcept { return make_error_code(errc::platform_not_supported); }
std::error_code window_set_title(PlatformDisplayStorage &, PlatformWindowStorage &, std::string_view) noexcept { return make_error_code(errc::platform_not_supported); }
std::error_code window_set_logical_size(PlatformDisplayStorage &, PlatformWindowStorage &, LogicalSize) noexcept { return make_error_code(errc::platform_not_supported); }
std::error_code window_set_position(PlatformDisplayStorage &, PlatformWindowStorage &, Position) noexcept { return make_error_code(errc::platform_not_supported); }
std::error_code window_set_mode(PlatformDisplayStorage &, PlatformWindowStorage &, WindowMode) noexcept { return make_error_code(errc::platform_not_supported); }
std::error_code window_set_resizable(PlatformDisplayStorage &, PlatformWindowStorage &, bool) noexcept { return make_error_code(errc::platform_not_supported); }
std::error_code window_set_borderless(PlatformDisplayStorage &, PlatformWindowStorage &, bool) noexcept { return make_error_code(errc::platform_not_supported); }
std::error_code window_set_cursor_mode(PlatformDisplayStorage &, PlatformWindowStorage &, CursorMode) noexcept { return make_error_code(errc::platform_not_supported); }

} // namespace lcf::win::platform

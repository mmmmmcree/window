#pragma once

#include "platform/linux/linux_common.h"

namespace lcf::win::details::platform::linux_wayland {

using linux_detail::LinuxDisplayStorage;
using linux_detail::clock_t;

std::error_code display_init(LinuxDisplayStorage & storage, DisplayHost host) noexcept;
void display_shutdown(LinuxDisplayStorage & storage, DisplayHost host) noexcept;
std::expected<DisplayInfo, std::error_code> get_primary_display(const LinuxDisplayStorage & storage) noexcept;
std::size_t get_display_count(const LinuxDisplayStorage & storage) noexcept;
std::expected<DisplayInfo, std::error_code> get_display(const LinuxDisplayStorage & storage, std::size_t index) noexcept;
std::span<DisplayInfo> query_displays(const LinuxDisplayStorage & storage, std::span<DisplayInfo> out) noexcept;
StepReport drive_one(LinuxDisplayStorage & storage, DisplayHost host) noexcept;
StepReport pump_events(LinuxDisplayStorage & storage, DisplayHost host, std::size_t max_count) noexcept;
std::error_code wait_until(LinuxDisplayStorage & storage, DisplayHost host, clock_t::time_point deadline) noexcept;
bool has_pending_os_events(const LinuxDisplayStorage & storage) noexcept;
void wake(LinuxDisplayStorage & storage) noexcept;
std::error_code window_create(
    LinuxDisplayStorage & display, PlatformWindowStorage & win, DisplayHost host,
    std::uint32_t slot_index, WindowId id, const WindowOptions & options,
    win::platform::WaylandWindowHandle & out_handle, WindowStateSnapshot & out_initial_state) noexcept;
void window_destroy(LinuxDisplayStorage & display, PlatformWindowStorage & win, DisplayHost host) noexcept;
std::error_code window_show(LinuxDisplayStorage & display, PlatformWindowStorage & win) noexcept;
std::error_code window_hide(LinuxDisplayStorage & display, PlatformWindowStorage & win) noexcept;
std::error_code window_focus(LinuxDisplayStorage & display, PlatformWindowStorage & win) noexcept;
std::error_code window_set_title(LinuxDisplayStorage & display, PlatformWindowStorage & win, std::string_view utf8_title) noexcept;
std::error_code window_set_logical_size(LinuxDisplayStorage & display, PlatformWindowStorage & win, LogicalSize size) noexcept;
std::error_code window_set_position(LinuxDisplayStorage & display, PlatformWindowStorage & win, Position position) noexcept;
std::error_code window_set_mode(LinuxDisplayStorage & display, PlatformWindowStorage & win, WindowMode mode) noexcept;
std::error_code window_set_resizable(LinuxDisplayStorage & display, PlatformWindowStorage & win, bool resizable) noexcept;
std::error_code window_set_borderless(LinuxDisplayStorage & display, PlatformWindowStorage & win, bool borderless) noexcept;
std::error_code window_set_cursor_mode(LinuxDisplayStorage & display, PlatformWindowStorage & win, CursorMode mode) noexcept;

} // namespace lcf::win::details::platform::linux_wayland

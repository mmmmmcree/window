#pragma once

#include <window/Window.h>
#include <window/declarations/enums.h>
#include <window/declarations/structs.h>
#include <window/events.h>
#include <window/options.h>
#include <window/platform/WindowHandle.h>
#include "internal/DisplayHost.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string_view>
#include <system_error>

namespace lcf::win::details::platform {

// Inline PMR storage keeps OS headers strictly in src/platform/*.cpp with zero heap allocations.
inline constexpr std::size_t k_platform_display_storage_bytes = 2048;
inline constexpr std::size_t k_platform_window_storage_bytes = 1024;

struct alignas(std::max_align_t) PlatformDisplayStorage { std::byte m_bytes[k_platform_display_storage_bytes] {}; };
struct alignas(std::max_align_t) PlatformWindowStorage { std::byte m_bytes[k_platform_window_storage_bytes] {}; };

EBackendKind backend_kind(const PlatformDisplayStorage & storage) noexcept;

std::error_code display_init(PlatformDisplayStorage & storage, DisplayHost host, const win::platform::DisplayOptions & options) noexcept;

void display_shutdown(PlatformDisplayStorage & storage, DisplayHost host) noexcept;

std::expected<MonitorInfo, std::error_code> get_primary_monitor(const PlatformDisplayStorage & storage) noexcept;

std::size_t get_monitor_count(const PlatformDisplayStorage & storage) noexcept;

std::expected<MonitorInfo, std::error_code> get_monitor(const PlatformDisplayStorage & storage, std::size_t index) noexcept;

std::span<MonitorInfo> query_monitors(const PlatformDisplayStorage & storage, std::span<MonitorInfo> out) noexcept;

std::expected<std::size_t, std::error_code> dispatch_os_events(PlatformDisplayStorage & storage, DisplayHost host) noexcept;

std::error_code wait_until(PlatformDisplayStorage & storage, DisplayHost host, std::optional<std::chrono::steady_clock::time_point> deadline) noexcept;

bool has_pending_os_events(const PlatformDisplayStorage & storage) noexcept;

void wake(PlatformDisplayStorage & storage) noexcept;

std::error_code window_create(
    PlatformDisplayStorage & display, PlatformWindowStorage & window_storage, DisplayHost host,
    WindowSlotIndex slot_index, WindowId id, const WindowOptions & options,
    win::platform::WindowHandle & out_handle, WindowStateSnapshot & out_initial_state) noexcept;

void window_destroy(PlatformDisplayStorage & display, PlatformWindowStorage & window_storage, DisplayHost host) noexcept;

std::error_code window_show(PlatformDisplayStorage & display, PlatformWindowStorage & window_storage) noexcept;

std::error_code window_hide(PlatformDisplayStorage & display, PlatformWindowStorage & window_storage) noexcept;

std::error_code window_focus(PlatformDisplayStorage & display, PlatformWindowStorage & window_storage) noexcept;

std::error_code window_set_title(PlatformDisplayStorage & display, PlatformWindowStorage & window_storage, std::string_view utf8_title) noexcept;

std::error_code window_set_logical_size(PlatformDisplayStorage & display, PlatformWindowStorage & window_storage, LogicalSize size) noexcept;

std::error_code window_set_position(PlatformDisplayStorage & display, PlatformWindowStorage & window_storage, Position position) noexcept;

std::error_code window_set_mode(PlatformDisplayStorage & display, PlatformWindowStorage & window_storage, EWindowMode mode) noexcept;

std::error_code window_set_resizable(PlatformDisplayStorage & display, PlatformWindowStorage & window_storage, bool resizable) noexcept;

std::error_code window_set_borderless(PlatformDisplayStorage & display, PlatformWindowStorage & window_storage, bool borderless) noexcept;

std::error_code window_set_cursor_mode(PlatformDisplayStorage & display, PlatformWindowStorage & window_storage, ECursorMode mode) noexcept;

} // namespace lcf::win::details::platform

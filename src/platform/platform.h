#pragma once

#include <window/WindowEvent.h>
#include <window/declarations/enums.h>
#include <window/declarations/structs.h>
#include <window/options.h>
#include <window/platform/WindowHandle.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string_view>
#include <system_error>

namespace lcf::win::details {
struct DisplayImpl;
} // namespace lcf::win::details

namespace lcf::win::details::platform {

// Inline PMR storage keeps OS headers strictly in src/platform/*.cpp with zero heap allocations.
inline constexpr std::size_t k_platform_display_storage_bytes = 2048;
inline constexpr std::size_t k_platform_window_storage_bytes = 1024;

struct alignas(std::max_align_t) PlatformDisplayStorage { std::byte m_bytes[k_platform_display_storage_bytes] {}; };
struct alignas(std::max_align_t) PlatformWindowStorage { std::byte m_bytes[k_platform_window_storage_bytes] {}; };

// Non-virtual host facade composed by backends (no inheritance or vtable dispatch).
class DisplayHost
{
public:
    DisplayHost() noexcept = default;
    explicit DisplayHost(details::DisplayImpl & impl) noexcept : m_impl_p(&impl) {}
    explicit operator bool() const noexcept { return m_impl_p != nullptr; }
public:
    void pushEvent(const Event & event) const noexcept;
    void notifyLiveResize(WindowId id, const ResizeEvent & event) const noexcept;
    void storeWindowState(std::uint32_t slot_index, const WindowStateSnapshot & state) const noexcept;
    WindowStateSnapshot loadWindowState(std::uint32_t slot_index) const noexcept;
    WindowId getSlotWindowId(std::uint32_t slot_index) const noexcept;
    PlatformWindowStorage * getWindowStorage(std::uint32_t slot_index) const noexcept;
    std::size_t getMaxWindowCount() const noexcept;
    void clearWakePending() const noexcept;
    bool takeWakePending() const noexcept;
    bool hasWakePending() const noexcept;
private:
    details::DisplayImpl * m_impl_p = nullptr;
};

BackendKind backend_kind(const PlatformDisplayStorage & storage) noexcept;
std::error_code display_init(PlatformDisplayStorage & storage, DisplayHost host, const win::platform::DisplayOptions & options) noexcept;
void display_shutdown(PlatformDisplayStorage & storage, DisplayHost host) noexcept;
std::expected<DisplayInfo, std::error_code> get_primary_display(const PlatformDisplayStorage & storage) noexcept;
std::size_t get_display_count(const PlatformDisplayStorage & storage) noexcept;
std::expected<DisplayInfo, std::error_code> get_display(const PlatformDisplayStorage & storage, std::size_t index) noexcept;
std::span<DisplayInfo> query_displays(const PlatformDisplayStorage & storage, std::span<DisplayInfo> out) noexcept;
std::expected<std::size_t, std::error_code> dispatch_os_events(PlatformDisplayStorage & storage, DisplayHost host) noexcept;
std::error_code wait_until(PlatformDisplayStorage & storage, DisplayHost host, std::optional<std::chrono::steady_clock::time_point> deadline) noexcept;
bool has_pending_os_events(const PlatformDisplayStorage & storage) noexcept;
void wake(PlatformDisplayStorage & storage) noexcept;
std::error_code window_create(
    PlatformDisplayStorage & display, PlatformWindowStorage & win, DisplayHost host,
    std::uint32_t slot_index, WindowId id, const WindowOptions & options,
    win::platform::WindowHandle & out_handle, WindowStateSnapshot & out_initial_state) noexcept;
void window_destroy(PlatformDisplayStorage & display, PlatformWindowStorage & win, DisplayHost host) noexcept;
std::error_code window_show(PlatformDisplayStorage & display, PlatformWindowStorage & win) noexcept;
std::error_code window_hide(PlatformDisplayStorage & display, PlatformWindowStorage & win) noexcept;
std::error_code window_focus(PlatformDisplayStorage & display, PlatformWindowStorage & win) noexcept;
std::error_code window_set_title(PlatformDisplayStorage & display, PlatformWindowStorage & win, std::string_view utf8_title) noexcept;
std::error_code window_set_logical_size(PlatformDisplayStorage & display, PlatformWindowStorage & win, LogicalSize size) noexcept;
std::error_code window_set_position(PlatformDisplayStorage & display, PlatformWindowStorage & win, Position position) noexcept;
std::error_code window_set_mode(PlatformDisplayStorage & display, PlatformWindowStorage & win, WindowMode mode) noexcept;
std::error_code window_set_resizable(PlatformDisplayStorage & display, PlatformWindowStorage & win, bool resizable) noexcept;
std::error_code window_set_borderless(PlatformDisplayStorage & display, PlatformWindowStorage & win, bool borderless) noexcept;
std::error_code window_set_cursor_mode(PlatformDisplayStorage & display, PlatformWindowStorage & win, CursorMode mode) noexcept;

} // namespace lcf::win::details::platform

#pragma once

#include <window/WindowEvent.h>
#include <window/WindowHandle.h>
#include <window/declarations/enums.h>
#include <window/declarations/structs.h>
#include <window/options.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>
#include <system_error>

namespace lcf::win::platform {

// Fixed inline storage allocated inside Display's PMR buffer so OS backends perform zero
// dynamic C++ heap allocations while keeping all OS headers strictly inside src/platform/*.cpp.
inline constexpr std::size_t k_platform_display_storage_bytes = 512;
inline constexpr std::size_t k_platform_window_storage_bytes = 512;

struct alignas(16) PlatformDisplayStorage
{
    std::byte m_bytes[k_platform_display_storage_bytes] {};
};

struct alignas(16) PlatformWindowStorage
{
    std::byte m_bytes[k_platform_window_storage_bytes] {};
};

// Narrow callback interface provided by DisplayImpl to the platform backend.
class PlatformHost
{
public:
    virtual ~PlatformHost() noexcept = default;
    virtual void pushEvent(const Event & event) noexcept = 0;
    virtual void notifyLiveResize(WindowId id, const ResizeEvent & event) noexcept = 0;
    virtual void storeWindowState(std::uint32_t slot_index, const WindowStateSnapshot & state) noexcept = 0;
    virtual WindowStateSnapshot loadWindowState(std::uint32_t slot_index) const noexcept = 0;
    virtual WindowId getSlotWindowId(std::uint32_t slot_index) const noexcept = 0;
    virtual PlatformWindowStorage * getWindowStorage(std::uint32_t slot_index) noexcept = 0;
    virtual std::size_t getMaxWindowCount() const noexcept = 0;
    virtual bool consumeWakeFlag() noexcept = 0;
    virtual bool isWakeFlagSet() const noexcept = 0;
};

BackendKind backend_kind() noexcept;

std::error_code display_init(PlatformDisplayStorage & storage, PlatformHost & host) noexcept;
void display_shutdown(PlatformDisplayStorage & storage, PlatformHost & host) noexcept;

std::expected<DisplayInfo, std::error_code> get_primary_display(const PlatformDisplayStorage & storage) noexcept;
std::size_t get_display_count(const PlatformDisplayStorage & storage) noexcept;
std::expected<DisplayInfo, std::error_code> get_display(const PlatformDisplayStorage & storage, std::size_t index) noexcept;
std::span<DisplayInfo> query_displays(const PlatformDisplayStorage & storage, std::span<DisplayInfo> out) noexcept;

StepReport drive_one(PlatformDisplayStorage & storage, PlatformHost & host) noexcept;
StepReport pump_events(PlatformDisplayStorage & storage, PlatformHost & host, std::size_t max_count) noexcept;
std::error_code wait_until(
    PlatformDisplayStorage & storage,
    PlatformHost & host,
    std::chrono::steady_clock::time_point deadline) noexcept;
bool has_pending_os_events(const PlatformDisplayStorage & storage) noexcept;
void wake(PlatformDisplayStorage & storage) noexcept; // Thread-safe.

std::error_code window_create(
    PlatformDisplayStorage & display,
    PlatformWindowStorage & win,
    PlatformHost & host,
    std::uint32_t slot_index,
    WindowId id,
    const WindowCreateInfo & info,
    WindowHandle & out_handle,
    WindowStateSnapshot & out_initial_state) noexcept;

void window_destroy(
    PlatformDisplayStorage & display,
    PlatformWindowStorage & win,
    PlatformHost & host) noexcept;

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

} // namespace lcf::win::platform

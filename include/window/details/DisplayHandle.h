#pragma once

#include <window/WindowEvent.h>
#include <window/config/macros.h>
#include <window/declarations/concepts.h>
#include <window/declarations/enums.h>
#include <window/declarations/structs.h>
#include <window/export.h>
#include <window/platform/WindowHandle.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

LCF_WINDOW_EXPORT
namespace lcf::win {

class AnyLiveResizeObserverRef;
class AnyWakeableRef;
class DisplayOptions;
class WindowOptions;

template <event_type_c EventT>
class BasicDisplay;

namespace details {

struct DisplayImpl;

struct CreatedWindow
{
    std::uint32_t m_slot_index = 0;
    WindowId m_id = WindowId::eInvalid;
    platform::WindowHandle m_native_handle {};
};

class DisplayHandle
{
    template <event_type_c EventT>
    friend class ::lcf::win::BasicDisplay;
public:
    using clock_t = std::chrono::steady_clock;
public:
    [[nodiscard]] LCF_WINDOW_API static std::expected<DisplayHandle, std::error_code> create(const DisplayOptions & options, std::type_identity<Event>) noexcept;
    [[nodiscard]] LCF_WINDOW_API static std::expected<DisplayHandle, std::error_code> create(const DisplayOptions & options, std::type_identity<TimedEvent>) noexcept;
public:
    LCF_WINDOW_API ~DisplayHandle() noexcept;
    DisplayHandle() noexcept = default;
    DisplayHandle(const DisplayHandle &) = delete;
    LCF_WINDOW_API DisplayHandle(DisplayHandle && other) noexcept;
    DisplayHandle & operator=(const DisplayHandle &) = delete;
    LCF_WINDOW_API DisplayHandle & operator=(DisplayHandle && other) noexcept;
    [[nodiscard]] explicit operator bool() const noexcept { return m_impl_sp != nullptr; }
public:
    LCF_WINDOW_API void shutdown() noexcept;
    [[nodiscard]] LCF_WINDOW_API BackendKind getBackendKind() const noexcept;
    [[nodiscard]] LCF_WINDOW_API bool isOwnerThread() const noexcept;
    [[nodiscard]] LCF_WINDOW_API std::size_t getActiveWindowCount() const noexcept;
    [[nodiscard]] LCF_WINDOW_API std::size_t getMaxWindowCount() const noexcept;
    [[nodiscard]] LCF_WINDOW_API std::expected<DisplayInfo, std::error_code> getPrimaryDisplay() const noexcept;
    [[nodiscard]] LCF_WINDOW_API std::size_t getDisplayCount() const noexcept;
    [[nodiscard]] LCF_WINDOW_API std::expected<DisplayInfo, std::error_code> getDisplay(std::size_t index) const noexcept;
    [[nodiscard]] LCF_WINDOW_API std::span<DisplayInfo> queryDisplays(std::span<DisplayInfo> out) const noexcept;
    [[nodiscard]] LCF_WINDOW_API std::expected<CreatedWindow, std::error_code> createWindow(const WindowOptions & options) noexcept;
    [[nodiscard]] LCF_WINDOW_API std::expected<std::size_t, std::error_code> dispatchOsEvents() noexcept;
    [[nodiscard]] LCF_WINDOW_API std::error_code wait() noexcept;
    [[nodiscard]] LCF_WINDOW_API std::error_code waitUntil(clock_t::time_point deadline) noexcept;
    [[nodiscard]] LCF_WINDOW_API bool canWait() const noexcept;
    LCF_WINDOW_API void wake() noexcept;
    LCF_WINDOW_API void setWakeTarget(AnyWakeableRef wake_target) noexcept;
    LCF_WINDOW_API void setLiveResizeObserver(AnyLiveResizeObserverRef observer) noexcept;
    [[nodiscard]] LCF_WINDOW_API bool tryPopEvent(Event & out) noexcept;
    [[nodiscard]] LCF_WINDOW_API bool tryPopEvent(TimedEvent & out) noexcept;
    [[nodiscard]] LCF_WINDOW_API std::span<Event> drainEvents(std::span<Event> out) noexcept;
    [[nodiscard]] LCF_WINDOW_API std::span<TimedEvent> drainEvents(std::span<TimedEvent> out) noexcept;
    [[nodiscard]] LCF_WINDOW_API bool hasPendingEvents() const noexcept;
    [[nodiscard]] LCF_WINDOW_API std::size_t getPendingEventCount() const noexcept;
    [[nodiscard]] LCF_WINDOW_API std::uint64_t getDroppedEventCount() const noexcept;
public:
    [[nodiscard]] LCF_WINDOW_API bool isWindowAlive(std::uint32_t slot_index, WindowId id) const noexcept;
    [[nodiscard]] LCF_WINDOW_API WindowStateSnapshot getWindowState(std::uint32_t slot_index, WindowId id) const noexcept;
    [[nodiscard]] LCF_WINDOW_API std::error_code showWindow(std::uint32_t slot_index, WindowId id) noexcept;
    [[nodiscard]] LCF_WINDOW_API std::error_code hideWindow(std::uint32_t slot_index, WindowId id) noexcept;
    [[nodiscard]] LCF_WINDOW_API std::error_code focusWindow(std::uint32_t slot_index, WindowId id) noexcept;
    [[nodiscard]] LCF_WINDOW_API std::error_code setWindowTitle(std::uint32_t slot_index, WindowId id, std::string_view utf8_title) noexcept;
    [[nodiscard]] LCF_WINDOW_API std::error_code setWindowLogicalSize(std::uint32_t slot_index, WindowId id, LogicalSize size) noexcept;
    [[nodiscard]] LCF_WINDOW_API std::error_code setWindowPosition(std::uint32_t slot_index, WindowId id, Position position) noexcept;
    [[nodiscard]] LCF_WINDOW_API std::error_code setWindowMode(std::uint32_t slot_index, WindowId id, WindowMode mode) noexcept;
    [[nodiscard]] LCF_WINDOW_API std::error_code setWindowResizable(std::uint32_t slot_index, WindowId id, bool resizable) noexcept;
    [[nodiscard]] LCF_WINDOW_API std::error_code setWindowBorderless(std::uint32_t slot_index, WindowId id, bool borderless) noexcept;
    [[nodiscard]] LCF_WINDOW_API std::error_code setWindowCursorMode(std::uint32_t slot_index, WindowId id, CursorMode mode) noexcept;
    [[nodiscard]] LCF_WINDOW_API std::error_code destroyWindow(std::uint32_t slot_index, WindowId id) noexcept;
private:
    explicit DisplayHandle(std::shared_ptr<DisplayImpl> impl_sp) noexcept : m_impl_sp(std::move(impl_sp)) {}
    [[nodiscard]] LCF_WINDOW_API DisplayHandle share() const noexcept;
private:
    std::shared_ptr<DisplayImpl> m_impl_sp {};
};

} // namespace details

} // namespace lcf::win

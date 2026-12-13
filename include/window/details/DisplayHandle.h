#pragma once

#include <window/WindowEvent.h>
#include <window/config/macros.h>
#include <window/declarations/concepts.h>
#include <window/declarations/enums.h>
#include <window/declarations/structs.h>
#include <window/export.h>
#include <window/platform/WindowHandle.h>
#include <window/utils/SharedHandle.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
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

namespace details { struct DisplayImpl; }

template <>
struct SharedHandleTraits<details::DisplayImpl>
{
    LCF_WINDOW_API static void addRef(details::DisplayImpl * impl_p) noexcept;
    LCF_WINDOW_API static void release(details::DisplayImpl * impl_p) noexcept;
};

namespace details {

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
    ~DisplayHandle() noexcept = default;
    DisplayHandle() noexcept = default;
    DisplayHandle(const DisplayHandle &) = delete;
    DisplayHandle(DisplayHandle &&) noexcept = default;
    DisplayHandle & operator=(const DisplayHandle &) = delete;
    DisplayHandle & operator=(DisplayHandle &&) noexcept = default;
    explicit operator bool() const noexcept { return static_cast<bool>(m_impl_sh); }
public:
    LCF_WINDOW_API void shutdown() noexcept;
    LCF_WINDOW_API BackendKind getBackendKind() const noexcept;
    LCF_WINDOW_API bool isOwnerThread() const noexcept;
    LCF_WINDOW_API std::size_t getActiveWindowCount() const noexcept;
    LCF_WINDOW_API std::size_t getMaxWindowCount() const noexcept;
    LCF_WINDOW_API std::expected<DisplayInfo, std::error_code> getPrimaryDisplay() const noexcept;
    LCF_WINDOW_API std::size_t getDisplayCount() const noexcept;
    LCF_WINDOW_API std::expected<DisplayInfo, std::error_code> getDisplay(std::size_t index) const noexcept;
    LCF_WINDOW_API std::span<DisplayInfo> queryDisplays(std::span<DisplayInfo> out) const noexcept;
    [[nodiscard]] LCF_WINDOW_API std::expected<CreatedWindow, std::error_code> createWindow(const WindowOptions & options) noexcept;
    LCF_WINDOW_API std::expected<std::size_t, std::error_code> dispatchOsEvents() noexcept;
    LCF_WINDOW_API std::error_code wait() noexcept;
    LCF_WINDOW_API std::error_code waitUntil(clock_t::time_point deadline) noexcept;
    LCF_WINDOW_API bool canWait() const noexcept;
    LCF_WINDOW_API void wake() noexcept;
    LCF_WINDOW_API void setWakeTarget(AnyWakeableRef wake_target) noexcept;
    LCF_WINDOW_API void setLiveResizeObserver(AnyLiveResizeObserverRef observer) noexcept;
    LCF_WINDOW_API bool tryPopEvent(Event & out) noexcept;
    LCF_WINDOW_API bool tryPopEvent(TimedEvent & out) noexcept;
    LCF_WINDOW_API std::span<Event> drainEvents(std::span<Event> out) noexcept;
    LCF_WINDOW_API std::span<TimedEvent> drainEvents(std::span<TimedEvent> out) noexcept;
    LCF_WINDOW_API bool hasPendingEvents() const noexcept;
    LCF_WINDOW_API std::size_t getPendingEventCount() const noexcept;
    LCF_WINDOW_API std::uint64_t getDroppedEventCount() const noexcept;
public:
    LCF_WINDOW_API bool isWindowAlive(std::uint32_t slot_index, WindowId id) const noexcept;
    LCF_WINDOW_API WindowStateSnapshot getWindowState(std::uint32_t slot_index, WindowId id) const noexcept;
    LCF_WINDOW_API std::error_code showWindow(std::uint32_t slot_index, WindowId id) noexcept;
    LCF_WINDOW_API std::error_code hideWindow(std::uint32_t slot_index, WindowId id) noexcept;
    LCF_WINDOW_API std::error_code focusWindow(std::uint32_t slot_index, WindowId id) noexcept;
    LCF_WINDOW_API std::error_code setWindowTitle(std::uint32_t slot_index, WindowId id, std::string_view utf8_title) noexcept;
    LCF_WINDOW_API std::error_code setWindowLogicalSize(std::uint32_t slot_index, WindowId id, LogicalSize size) noexcept;
    LCF_WINDOW_API std::error_code setWindowPosition(std::uint32_t slot_index, WindowId id, Position position) noexcept;
    LCF_WINDOW_API std::error_code setWindowMode(std::uint32_t slot_index, WindowId id, WindowMode mode) noexcept;
    LCF_WINDOW_API std::error_code setWindowResizable(std::uint32_t slot_index, WindowId id, bool resizable) noexcept;
    LCF_WINDOW_API std::error_code setWindowBorderless(std::uint32_t slot_index, WindowId id, bool borderless) noexcept;
    LCF_WINDOW_API std::error_code setWindowCursorMode(std::uint32_t slot_index, WindowId id, CursorMode mode) noexcept;
    LCF_WINDOW_API std::error_code destroyWindow(std::uint32_t slot_index, WindowId id) noexcept;
private:
    explicit DisplayHandle(SharedHandle<DisplayImpl> impl_sh) noexcept : m_impl_sh(std::move(impl_sh)) {}
    DisplayHandle share() const noexcept { return DisplayHandle {m_impl_sh}; }
private:
    SharedHandle<DisplayImpl> m_impl_sh {};
};

} // namespace details

} // namespace lcf::win

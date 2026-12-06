#pragma once

#include <window/WindowEvent.h>
#include <window/config/macros.h>
#include <window/core/Window.h>
#include <window/declarations/concepts.h>
#include <window/declarations/enums.h>
#include <window/declarations/structs.h>
#include <window/export.h>
#include <window/options.h>
#include <window/utils/AnyLiveResizeObserverRef.h>
#include <window/utils/AnyWakeableRef.h>
#include <window/utils/EventDrainView.h>

#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <system_error>
#include <type_traits>
#include <utility>

LCF_WINDOW_EXPORT
namespace lcf::win {

namespace details {

class DisplayCore
{
public:
    using clock_t = std::chrono::steady_clock;
public:
    LCF_WINDOW_API static StorageRequirements storage_requirements(const DisplayOptions & options, std::type_identity<Event>) noexcept;
    LCF_WINDOW_API static StorageRequirements storage_requirements(const DisplayOptions & options, std::type_identity<TimedEvent>) noexcept;
    LCF_WINDOW_API static std::expected<DisplayCore, std::error_code> create(DisplayOptions options, std::type_identity<Event>) noexcept;
    LCF_WINDOW_API static std::expected<DisplayCore, std::error_code> create(DisplayOptions options, std::type_identity<TimedEvent>) noexcept;
public:
    LCF_WINDOW_API ~DisplayCore() noexcept;
    DisplayCore() noexcept = default;
    DisplayCore(const DisplayCore &) = delete;
    LCF_WINDOW_API DisplayCore(DisplayCore && other) noexcept;
    DisplayCore & operator=(const DisplayCore &) = delete;
    LCF_WINDOW_API DisplayCore & operator=(DisplayCore && other) noexcept;
    explicit operator bool() const noexcept { return m_impl_sp != nullptr; }
public:
    LCF_WINDOW_API BackendKind getBackendKind() const noexcept;
    LCF_WINDOW_API bool isOwnerThread() const noexcept;
    LCF_WINDOW_API std::size_t getActiveWindowCount() const noexcept;
    LCF_WINDOW_API std::size_t getMaxWindowCount() const noexcept;
    LCF_WINDOW_API std::expected<DisplayInfo, std::error_code> getPrimaryDisplay() const noexcept;
    LCF_WINDOW_API std::size_t getDisplayCount() const noexcept;
    LCF_WINDOW_API std::expected<DisplayInfo, std::error_code> getDisplay(std::size_t index) const noexcept;
    LCF_WINDOW_API std::span<DisplayInfo> queryDisplays(std::span<DisplayInfo> out) const noexcept;
    LCF_WINDOW_API std::expected<Window, std::error_code> createWindow(const WindowOptions & options) noexcept;
    LCF_WINDOW_API StepReport driveOne() noexcept;
    LCF_WINDOW_API StepReport pumpEvents(std::size_t max_count) noexcept;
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
private:
    explicit DisplayCore(std::shared_ptr<DisplayImpl> impl_sp) noexcept : m_impl_sp(std::move(impl_sp)) {}
private:
    std::shared_ptr<DisplayImpl> m_impl_sp {};
};

} // namespace details

// Zero-thread cooperative OS event pump.
// Owner-thread affinity: macOS AppKit requires Thread 0; Win32/Linux allow any fixed thread.
// wake(), tryPopEvent(), and drainEvents() are thread-safe for off-thread consumption.
template <event_type_c EventT = Event>
class BasicDisplay
{
public:
    using clock_t = std::chrono::steady_clock;
    using event_t = EventT;
public:
    static StorageRequirements get_storage_requirements(const DisplayOptions & options) noexcept
    { return details::DisplayCore::storage_requirements(options, std::type_identity<EventT> {}); }
    static std::expected<BasicDisplay, std::error_code> create(DisplayOptions options = {}) noexcept
    {
        auto core = details::DisplayCore::create(std::move(options), std::type_identity<EventT> {});
        if (not core) { return std::unexpected(core.error()); }
        return BasicDisplay {std::move(*core)};
    }
public:
    ~BasicDisplay() noexcept = default;
    BasicDisplay() noexcept = default;
    BasicDisplay(const BasicDisplay &) = delete;
    BasicDisplay(BasicDisplay &&) noexcept = default;
    BasicDisplay & operator=(const BasicDisplay &) = delete;
    BasicDisplay & operator=(BasicDisplay &&) noexcept = default;
    explicit operator bool() const noexcept { return static_cast<bool>(m_display_core); }
public:
    BackendKind getBackendKind() const noexcept { return m_display_core.getBackendKind(); }
    bool isOwnerThread() const noexcept { return m_display_core.isOwnerThread(); }
    std::size_t getActiveWindowCount() const noexcept { return m_display_core.getActiveWindowCount(); }
    std::size_t getMaxWindowCount() const noexcept { return m_display_core.getMaxWindowCount(); }
    std::expected<DisplayInfo, std::error_code> getPrimaryDisplay() const noexcept { return m_display_core.getPrimaryDisplay(); }
    std::size_t getDisplayCount() const noexcept { return m_display_core.getDisplayCount(); }
    std::expected<DisplayInfo, std::error_code> getDisplay(std::size_t index) const noexcept { return m_display_core.getDisplay(index); }
    std::span<DisplayInfo> queryDisplays(std::span<DisplayInfo> out) const noexcept { return m_display_core.queryDisplays(out); }
    std::expected<Window, std::error_code> createWindow(const WindowOptions & options = {}) noexcept { return m_display_core.createWindow(options); }
    StepReport driveOne() noexcept { return m_display_core.driveOne(); }
    StepReport pumpEvents(std::size_t max_count = 0) noexcept { return m_display_core.pumpEvents(max_count); }
    std::error_code waitUntil(clock_t::time_point deadline = clock_t::time_point::max()) noexcept { return m_display_core.waitUntil(deadline); }
    bool canWait() const noexcept { return m_display_core.canWait(); }
    void wake() noexcept { m_display_core.wake(); }
    void setWakeTarget(AnyWakeableRef wake_target) noexcept { m_display_core.setWakeTarget(wake_target); }
    template <wakeable_c Target>
    requires (not std::same_as<std::remove_cv_t<Target>, AnyWakeableRef>) and (not std::is_const_v<Target>)
    void setWakeTarget(Target & wake_target) noexcept { this->setWakeTarget(AnyWakeableRef {wake_target}); }
    void setLiveResizeObserver(AnyLiveResizeObserverRef observer) noexcept { m_display_core.setLiveResizeObserver(observer); }
    template <live_resize_observer_c Observer>
    requires (not std::same_as<std::remove_cv_t<Observer>, AnyLiveResizeObserverRef>) and (not std::is_const_v<Observer>)
    void setLiveResizeObserver(Observer & observer) noexcept { this->setLiveResizeObserver(AnyLiveResizeObserverRef {observer}); }
    bool tryPopEvent(EventT & out) noexcept { return m_display_core.tryPopEvent(out); }
    std::optional<EventT> tryPopEvent() noexcept
    {
        EventT ev {};
        if (not m_display_core.tryPopEvent(ev)) { return std::nullopt; }
        return ev;
    }
    std::span<EventT> drainEvents(std::span<EventT> out) noexcept { return m_display_core.drainEvents(out); }
    EventDrainView<EventT> drainEvents() noexcept { return EventDrainView<EventT> {*this}; }
    EventDrainView<EventT> drainEvents(std::size_t max_count) noexcept { return EventDrainView<EventT> {*this, max_count}; }
    bool hasPendingEvents() const noexcept { return m_display_core.hasPendingEvents(); }
    std::size_t getPendingEventCount() const noexcept { return m_display_core.getPendingEventCount(); }
    std::uint64_t getDroppedEventCount() const noexcept { return m_display_core.getDroppedEventCount(); }
private:
    explicit BasicDisplay(details::DisplayCore core) noexcept : m_display_core(std::move(core)) {}
private:
    details::DisplayCore m_display_core {};
};

using Display = BasicDisplay<Event>;
using TimedDisplay = BasicDisplay<TimedEvent>;

} // namespace lcf::win

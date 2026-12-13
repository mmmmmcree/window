#pragma once

#include <window/Window.h>
#include <window/WindowEvent.h>
#include <window/config/macros.h>
#include <window/declarations/concepts.h>
#include <window/declarations/enums.h>
#include <window/declarations/structs.h>
#include <window/details/DisplayHandle.h>
#include <window/options.h>
#include <window/utils/AnyLiveResizeObserverRef.h>
#include <window/utils/AnyWakeableRef.h>
#include <window/utils/EventDrainView.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <system_error>
#include <type_traits>
#include <utility>

LCF_WINDOW_EXPORT
namespace lcf::win {

template <event_type_c EventT = Event>
class BasicDisplay;

template <event_type_c EventT = Event>
[[nodiscard]] std::expected<BasicDisplay<EventT>, std::error_code> make_display(const DisplayOptions & options = {}) noexcept;

// Zero-thread cooperative OS event dispatcher.
// Owner-thread affinity: macOS AppKit requires Thread 0; Win32/Linux allow any fixed thread.
// wake(), tryPopEvent(), and drainEvents() are thread-safe for off-thread consumption.
template <event_type_c EventT>
class BasicDisplay
{
    friend std::expected<BasicDisplay<EventT>, std::error_code> make_display<EventT>(const DisplayOptions &) noexcept;
public:
    using clock_t = std::chrono::steady_clock;
    using event_t = EventT;
public:
    ~BasicDisplay() noexcept { m_handle.shutdown(); }
    BasicDisplay() noexcept = default;
    BasicDisplay(const BasicDisplay &) = delete;
    BasicDisplay(BasicDisplay &&) noexcept = default;
    BasicDisplay & operator=(const BasicDisplay &) = delete;
    BasicDisplay & operator=(BasicDisplay && other) noexcept
    {
        if (this != &other) {
            m_handle.shutdown();
            m_handle = std::move(other.m_handle);
        }
        return *this;
    }
    [[nodiscard]] explicit operator bool() const noexcept { return static_cast<bool>(m_handle); }
public:
    [[nodiscard]] BackendKind getBackendKind() const noexcept { return m_handle.getBackendKind(); }
    [[nodiscard]] bool isOwnerThread() const noexcept { return m_handle.isOwnerThread(); }
    [[nodiscard]] std::size_t getActiveWindowCount() const noexcept { return m_handle.getActiveWindowCount(); }
    [[nodiscard]] std::size_t getMaxWindowCount() const noexcept { return m_handle.getMaxWindowCount(); }
    [[nodiscard]] std::expected<DisplayInfo, std::error_code> getPrimaryDisplay() const noexcept { return m_handle.getPrimaryDisplay(); }
    [[nodiscard]] std::size_t getDisplayCount() const noexcept { return m_handle.getDisplayCount(); }
    [[nodiscard]] std::expected<DisplayInfo, std::error_code> getDisplay(std::size_t index) const noexcept { return m_handle.getDisplay(index); }
    [[nodiscard]] std::span<DisplayInfo> queryDisplays(std::span<DisplayInfo> out) const noexcept { return m_handle.queryDisplays(out); }
    [[nodiscard]] std::expected<Window, std::error_code> createWindow(const WindowOptions & options = {}) noexcept
    {
        auto created = m_handle.createWindow(options);
        if (not created) { return std::unexpected(created.error()); }
        return Window {m_handle.share(), *created};
    }
    [[nodiscard]] std::expected<std::size_t, std::error_code> dispatchOsEvents() noexcept { return m_handle.dispatchOsEvents(); }
    [[nodiscard]] std::error_code wait() noexcept { return m_handle.wait(); }
    [[nodiscard]] std::error_code waitUntil(clock_t::time_point deadline) noexcept { return m_handle.waitUntil(deadline); }
    [[nodiscard]] bool canWait() const noexcept { return m_handle.canWait(); }
    void wake() noexcept { m_handle.wake(); }
    void setWakeTarget(AnyWakeableRef wake_target) noexcept { m_handle.setWakeTarget(wake_target); }
    void setLiveResizeObserver(AnyLiveResizeObserverRef observer) noexcept { m_handle.setLiveResizeObserver(observer); }
    [[nodiscard]] bool tryPopEvent(EventT & out) noexcept { return m_handle.tryPopEvent(out); }
    [[nodiscard]] std::optional<EventT> tryPopEvent() noexcept
    {
        EventT ev {};
        if (not m_handle.tryPopEvent(ev)) { return std::nullopt; }
        return ev;
    }
    [[nodiscard]] std::span<EventT> drainEvents(std::span<EventT> out) noexcept { return m_handle.drainEvents(out); }
    [[nodiscard]] EventDrainView<EventT> drainEvents() noexcept { return EventDrainView<EventT> {*this}; }
    [[nodiscard]] EventDrainView<EventT> drainEvents(std::size_t max_count) noexcept { return EventDrainView<EventT> {*this, max_count}; }
    [[nodiscard]] bool hasPendingEvents() const noexcept { return m_handle.hasPendingEvents(); }
    [[nodiscard]] std::size_t getPendingEventCount() const noexcept { return m_handle.getPendingEventCount(); }
    [[nodiscard]] std::uint64_t getDroppedEventCount() const noexcept { return m_handle.getDroppedEventCount(); }
private:
    explicit BasicDisplay(details::DisplayHandle handle) noexcept : m_handle(std::move(handle)) {}
private:
    details::DisplayHandle m_handle {};
};

using Display = BasicDisplay<Event>;
using TimedDisplay = BasicDisplay<TimedEvent>;

template <event_type_c EventT>
[[nodiscard]] std::expected<BasicDisplay<EventT>, std::error_code> make_display(const DisplayOptions & options) noexcept
{
    auto handle = details::DisplayHandle::create(options, std::type_identity<EventT> {});
    if (not handle) { return std::unexpected(handle.error()); }
    return BasicDisplay<EventT> {std::move(*handle)};
}

} // namespace lcf::win

#pragma once

#include <window/AnyWakeableRef.h>
#include <window/WindowEvent.h>
#include <window/config/macros.h>
#include <window/core/Window.h>
#include <window/declarations/concepts.h>
#include <window/declarations/enums.h>
#include <window/declarations/structs.h>
#include <window/export.h>
#include <window/options.h>

#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <system_error>
#include <type_traits>

LCF_WINDOW_EXPORT
namespace lcf::win {

class Display;

// Lazy std::ranges::input_range / view draining pending events directly from a Display.
class EventDrainView : public std::ranges::view_interface<EventDrainView>
{
    class Iterator
    {
    public:
        using iterator_concept = std::input_iterator_tag;
        using value_type = Event;
        using difference_type = std::ptrdiff_t;
    public:
        ~Iterator() noexcept = default;
        Iterator() noexcept = default;
        Iterator(Display & display, std::size_t remaining) noexcept :
            m_display_p(std::addressof(display)), m_remaining(remaining) {}
        Iterator(const Iterator &) = delete;
        Iterator(Iterator &&) noexcept = default;
        Iterator & operator=(const Iterator &) = delete;
        Iterator & operator=(Iterator &&) noexcept = default;
    public:
        const Event & operator*() const noexcept { return *m_current; }
        const Event * operator->() const noexcept { return std::addressof(*m_current); }
        inline Iterator & operator++() noexcept;
        void operator++(int) noexcept { ++(*this); }
        bool operator==(std::default_sentinel_t) const noexcept { return not m_current.has_value(); }
    private:
        Display * m_display_p = nullptr;
        std::size_t m_remaining = 0;
        std::optional<Event> m_current {};
    };
public:
    ~EventDrainView() noexcept = default;
    EventDrainView() noexcept = default;
    explicit EventDrainView(Display & display, std::size_t max_count = std::numeric_limits<std::size_t>::max()) noexcept :
        m_display_p(std::addressof(display)), m_max_count(max_count) {}
    EventDrainView(const EventDrainView &) noexcept = default;
    EventDrainView(EventDrainView &&) noexcept = default;
    EventDrainView & operator=(const EventDrainView &) noexcept = default;
    EventDrainView & operator=(EventDrainView &&) noexcept = default;
public:
    inline bool empty() const noexcept;
    inline Iterator begin() const noexcept;
    std::default_sentinel_t end() const noexcept { return {}; }
private:
    Display * m_display_p = nullptr;
    std::size_t m_max_count = 0;
};

// OS display connection, multi-window factory, and zero-thread cooperative OS event pump.
// - Never owns or spawns threads internally.
// - Creation, window creation/mutation, pumping, waiting, and destruction must run on a single
//   owner thread (on macOS AppKit requires Thread 0; on Win32 / Linux any fixed thread is allowed).
// - wake(), tryPopEvent(), drainEvents(), and pending-count queries are thread-safe so event
//   handling can be offloaded to external worker threads (e.g. lcf::async).
class Display
{
public:
    using clock_t = std::chrono::steady_clock;
public:
    LCF_WINDOW_API static StorageRequirements get_storage_requirements(const DisplayOptions & options) noexcept;
    LCF_WINDOW_API static std::expected<Display, std::error_code> create(DisplayOptions options = {}) noexcept;
public:
    LCF_WINDOW_API ~Display() noexcept;
    Display() noexcept = default;
    Display(const Display &) = delete;
    LCF_WINDOW_API Display(Display && other) noexcept;
    Display & operator=(const Display &) = delete;
    LCF_WINDOW_API Display & operator=(Display && other) noexcept;
    explicit operator bool() const noexcept { return m_impl_sp != nullptr; }
public:
    LCF_WINDOW_API BackendKind getBackendKind() const noexcept;
    LCF_WINDOW_API bool isOwnerThread() const noexcept;
    LCF_WINDOW_API std::size_t getActiveWindowCount() const noexcept;
    LCF_WINDOW_API std::size_t getMaxWindowCount() const noexcept;
    // Monitor / display queries (owner thread).
    LCF_WINDOW_API std::expected<DisplayInfo, std::error_code> getPrimaryDisplay() const noexcept;
    LCF_WINDOW_API std::size_t getDisplayCount() const noexcept;
    LCF_WINDOW_API std::expected<DisplayInfo, std::error_code> getDisplay(std::size_t index) const noexcept;
    LCF_WINDOW_API std::span<DisplayInfo> queryDisplays(std::span<DisplayInfo> out) const noexcept;
    // Window creation (owner thread).
    LCF_WINDOW_API std::expected<Window, std::error_code> createWindow(const WindowCreateInfo & info = {}) noexcept;
    // Cooperative OS event pump interface (owner thread; zero internal threads).
    // driveOne() pumps at most one OS message; pumpEvents(max_count) pumps up to max_count (0 = all ready).
    LCF_WINDOW_API StepReport driveOne() noexcept;
    LCF_WINDOW_API StepReport pumpEvents(std::size_t max_count = 0) noexcept;
    // Blocks in the native OS wait primitive until an OS event arrives, wake() is called, or deadline expires.
    LCF_WINDOW_API std::error_code waitUntil(clock_t::time_point deadline = clock_t::time_point::max()) noexcept;
    // Wait-readiness query for cooperative event loops (duck-type compatible with lcf::async::can_wait).
    // Returns true when no OS messages or cross-thread wake signals are pending on the pump.
    LCF_WINDOW_API bool canWait() const noexcept;
    // Thread-safe wakeup for a sleeping waitUntil() (satisfies wakeable_c and lcf::async::wakeable_c).
    LCF_WINDOW_API void wake() noexcept;
    // Edge-triggered wake target notified whenever new events are enqueued into the ring buffer.
    LCF_WINDOW_API void setWakeTarget(AnyWakeableRef wake_target) noexcept;
    template <wakeable_c Target>
    requires (not std::same_as<std::remove_cv_t<Target>, AnyWakeableRef>) and (not std::is_const_v<Target>)
    void setWakeTarget(Target & wake_target) noexcept { this->setWakeTarget(AnyWakeableRef {wake_target}); }
    // Optional synchronous live-resize observer invoked during OS modal resize drags.
    LCF_WINDOW_API void setLiveResizeObserver(AnyLiveResizeObserverRef observer) noexcept;
    template <live_resize_observer_c Observer>
    requires (not std::same_as<std::remove_cv_t<Observer>, AnyLiveResizeObserverRef>) and (not std::is_const_v<Observer>)
    void setLiveResizeObserver(Observer & observer) noexcept
    {
        this->setLiveResizeObserver(AnyLiveResizeObserverRef {observer});
    }
    // Thread-safe event consumption (safe to call from a dedicated consumer / async worker thread,
    // or on the owner thread).
    // - drainEvents(out) drains a batch under a single lock and returns the populated subspan.
    // - drainEvents() / drainEvents(max_count) returns a lazy std::ranges::view without a buffer.
    LCF_WINDOW_API std::optional<Event> tryPopEvent() noexcept;
    LCF_WINDOW_API std::span<Event> drainEvents(std::span<Event> out) noexcept;
    EventDrainView drainEvents() noexcept { return EventDrainView {*this}; }
    EventDrainView drainEvents(std::size_t max_count) noexcept { return EventDrainView {*this, max_count}; }
    LCF_WINDOW_API bool hasPendingEvents() const noexcept;
    LCF_WINDOW_API std::size_t getPendingEventCount() const noexcept;
    LCF_WINDOW_API std::uint64_t getDroppedEventCount() const noexcept;
private:
    explicit Display(std::shared_ptr<details::DisplayImpl> impl_sp) noexcept : m_impl_sp(std::move(impl_sp)) {}
private:
    std::shared_ptr<details::DisplayImpl> m_impl_sp {};
};

inline EventDrainView::Iterator & EventDrainView::Iterator::operator++() noexcept
{
    if (not m_display_p or m_remaining == 0u) {
        m_current.reset();
        return *this;
    }
    --m_remaining;
    m_current = m_display_p->tryPopEvent();
    return *this;
}

inline bool EventDrainView::empty() const noexcept
{
    return not m_display_p or m_max_count == 0u or not m_display_p->hasPendingEvents();
}

inline EventDrainView::Iterator EventDrainView::begin() const noexcept
{
    if (not m_display_p or m_max_count == 0u) { return Iterator {}; }
    Iterator it {*m_display_p, m_max_count};
    ++it;
    return it;
}

} // namespace lcf::win

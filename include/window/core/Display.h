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

LCF_WINDOW_EXPORT
namespace lcf::win {

// Zero-thread cooperative OS event pump.
// Owner-thread affinity: macOS AppKit requires Thread 0; Win32/Linux allow any fixed thread.
// wake(), tryPopEvent(), and drainEvents() are thread-safe for off-thread consumption.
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
    LCF_WINDOW_API std::expected<DisplayInfo, std::error_code> getPrimaryDisplay() const noexcept;
    LCF_WINDOW_API std::size_t getDisplayCount() const noexcept;
    LCF_WINDOW_API std::expected<DisplayInfo, std::error_code> getDisplay(std::size_t index) const noexcept;
    LCF_WINDOW_API std::span<DisplayInfo> queryDisplays(std::span<DisplayInfo> out) const noexcept;
    LCF_WINDOW_API std::expected<Window, std::error_code> createWindow(const WindowCreateInfo & info = {}) noexcept;
    LCF_WINDOW_API StepReport driveOne() noexcept;
    LCF_WINDOW_API StepReport pumpEvents(std::size_t max_count = 0) noexcept;
    LCF_WINDOW_API std::error_code waitUntil(clock_t::time_point deadline = clock_t::time_point::max()) noexcept;
    LCF_WINDOW_API bool canWait() const noexcept;
    LCF_WINDOW_API void wake() noexcept;
    LCF_WINDOW_API void setWakeTarget(AnyWakeableRef wake_target) noexcept;
    template <wakeable_c Target>
    requires (not std::same_as<std::remove_cv_t<Target>, AnyWakeableRef>) and (not std::is_const_v<Target>)
    void setWakeTarget(Target & wake_target) noexcept { this->setWakeTarget(AnyWakeableRef {wake_target}); }
    LCF_WINDOW_API void setLiveResizeObserver(AnyLiveResizeObserverRef observer) noexcept;
    template <live_resize_observer_c Observer>
    requires (not std::same_as<std::remove_cv_t<Observer>, AnyLiveResizeObserverRef>) and (not std::is_const_v<Observer>)
    void setLiveResizeObserver(Observer & observer) noexcept { this->setLiveResizeObserver(AnyLiveResizeObserverRef {observer}); }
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

} // namespace lcf::win

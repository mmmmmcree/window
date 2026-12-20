#pragma once

#include <window/Window.h>
#include <window/config/macros.h>
#include <window/declarations/concepts.h>
#include <window/declarations/enums.h>
#include <window/declarations/structs.h>
#include <window/events.h>
#include <window/export.h>
#include <window/options.h>
#include <window/utils/AnyWakeableRef.h>
#include <window/utils/EventDrainView.h>
#include <window/utils/handle/SharedHandle.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <system_error>
#include <utility>

LCF_WINDOW_EXPORT
namespace lcf::win {

class Display;

[[nodiscard]] LCF_WINDOW_API std::expected<Display, std::error_code> make_display(const DisplayOptions & options = {}) noexcept;

class Display
{
    using live_resize_callback_t = void (*)(void *, WindowId, const ResizeEvent &) noexcept;

    friend LCF_WINDOW_API std::expected<Display, std::error_code> make_display(const DisplayOptions &) noexcept;
public:
    using clock_t = std::chrono::steady_clock;
    using event_t = Event;
public:
    ~Display() noexcept { (void)this->shutdown(); }
    Display() noexcept = default;
    Display(const Display &) = delete;
    Display(Display &&) noexcept = default;
    Display & operator=(const Display &) = delete;
    Display & operator=(Display && other) noexcept
    {
        if (this != &other) {
            (void)this->shutdown();
            m_impl_sh = std::move(other.m_impl_sh);
        }
        return *this;
    }
    explicit operator bool() const noexcept { return static_cast<bool>(m_impl_sh); }
public:
    LCF_WINDOW_API EBackendKind getBackendKind() const noexcept;
    LCF_WINDOW_API bool isOwnerThread() const noexcept;
    LCF_WINDOW_API std::size_t getActiveWindowCount() const noexcept;
    LCF_WINDOW_API std::size_t getMaxWindowCount() const noexcept;
    LCF_WINDOW_API std::expected<MonitorInfo, std::error_code> getPrimaryMonitor() const noexcept;
    LCF_WINDOW_API std::size_t getMonitorCount() const noexcept;
    LCF_WINDOW_API std::expected<MonitorInfo, std::error_code> getMonitor(std::size_t index) const noexcept;
    LCF_WINDOW_API std::span<MonitorInfo> queryMonitors(std::span<MonitorInfo> out) const noexcept;
    [[nodiscard]] LCF_WINDOW_API std::expected<Window, std::error_code> createWindow(const WindowOptions & options = {}) noexcept;
    LCF_WINDOW_API std::expected<std::size_t, std::error_code> dispatchOsEvents() noexcept;
    // Invoked synchronously inside OS modal live-resize (e.g. Win32 WndProc). Keep handlers lock-free.
    template <live_resize_handler_c Handler>
    std::expected<std::size_t, std::error_code> dispatchOsEvents(Handler && on_live_resize) noexcept
    {
        auto * handler_p = std::addressof(on_live_resize);
        using handler_ptr_t = decltype(handler_p);
        return this->dispatchOsEventsImpl(static_cast<void *>(std::addressof(handler_p)),
            [](void * context_p, WindowId window_id, const ResizeEvent & event) noexcept {
                std::invoke(**static_cast<handler_ptr_t *>(context_p), window_id, event);
            });
    }
    LCF_WINDOW_API std::error_code wait() noexcept;
    LCF_WINDOW_API std::error_code waitUntil(clock_t::time_point deadline) noexcept;
    LCF_WINDOW_API bool canWait() const noexcept;
    LCF_WINDOW_API void wake() noexcept;
    LCF_WINDOW_API void setWakeTarget(utils::AnyWakeableRef wake_target) noexcept;
    LCF_WINDOW_API bool tryPopEvent(Event & out_event) noexcept;
    LCF_WINDOW_API std::optional<Event> tryPopEvent() noexcept;
    LCF_WINDOW_API std::span<Event> drainEvents(std::span<Event> out_events) noexcept;
    utils::EventDrainView drainEvents() noexcept { return utils::EventDrainView {*this}; }
    utils::EventDrainView drainEvents(std::size_t max_count) noexcept { return utils::EventDrainView {*this, max_count}; }
    LCF_WINDOW_API bool hasPendingEvents() const noexcept;
    LCF_WINDOW_API std::size_t getPendingEventCount() const noexcept;
    LCF_WINDOW_API std::uint64_t getDroppedEventCount() const noexcept;
    LCF_WINDOW_API std::error_code shutdown() noexcept;
private:
    explicit Display(utils::SharedHandle<details::DisplayImpl *> impl_sh) noexcept : m_impl_sh(std::move(impl_sh)) {}
private:
    LCF_WINDOW_API std::expected<std::size_t, std::error_code> dispatchOsEventsImpl(void * context_p, live_resize_callback_t callback_f) noexcept;
private:
    utils::SharedHandle<details::DisplayImpl *> m_impl_sh {};
};

} // namespace lcf::win

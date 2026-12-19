#include <window/Display.h>
#include <window/utils/storage.h>

#include "internal/DisplayImpl.h"

#include <concepts>
#include <mutex>
#include <optional>
#include <type_traits>
#include <utility>

namespace lcf::win {

namespace {

template <typename Result, typename Fn>
Result query_impl(utils::BorrowedHandle<const details::DisplayImpl *> impl_bh, Result fallback, Fn && fn) noexcept
{
    if (not impl_bh) { return fallback; }
    return fn(*impl_bh);
}

template <typename Result, typename Fn>
Result query_owner_impl(utils::BorrowedHandle<const details::DisplayImpl *> impl_bh, Result fallback, Fn && fn) noexcept
{
    if (not impl_bh or not impl_bh->isOwnerThread()) { return fallback; }
    return fn(*impl_bh);
}

template <typename Fn>
std::error_code with_owner_display(utils::BorrowedHandle<details::DisplayImpl *> impl_bh, bool reject_shutdown, Fn && fn) noexcept
{
    if (const auto ec = details::check_owner_display(impl_bh, reject_shutdown)) { return ec; }
    return fn(*impl_bh);
}

template <typename Impl, typename Fn>
requires std::same_as<std::remove_const_t<Impl>, details::DisplayImpl>
std::invoke_result_t<Fn, Impl &> with_owner_display_expected(utils::BorrowedHandle<Impl *> impl_bh, Fn && fn, bool reject_shutdown = false) noexcept
{
    if (const auto ec = details::check_owner_display(impl_bh, reject_shutdown)) { return std::unexpected(ec); }
    return fn(*impl_bh);
}

} // namespace

std::error_code Display::shutdown() noexcept
{
    if (not m_impl_sh) { return {}; }
    const auto ec = m_impl_sh->shutdownOnOwnerThread();
    if (not ec) { m_impl_sh.reset(); }
    return ec;
}

BackendKind Display::getBackendKind() const noexcept
{
    return query_impl(m_impl_sh.borrow(), BackendKind::eUnknown, [](const auto & impl) noexcept {
        return details::platform::backend_kind(impl.m_platform_display_storage);
    });
}

bool Display::isOwnerThread() const noexcept
{
    return query_impl(m_impl_sh.borrow(), false, [](const auto & impl) noexcept {
        return impl.isOwnerThread();
    });
}

std::size_t Display::getActiveWindowCount() const noexcept
{
    return query_impl(m_impl_sh.borrow(), std::size_t {0u}, [](const auto & impl) noexcept {
        return impl.m_active_window_count.load(std::memory_order_relaxed);
    });
}

std::size_t Display::getMaxWindowCount() const noexcept
{
    return query_impl(m_impl_sh.borrow(), std::size_t {0u}, [](const auto & impl) noexcept {
        return impl.getMaxWindowCount();
    });
}

std::expected<MonitorInfo, std::error_code> Display::getPrimaryMonitor() const noexcept
{
    return with_owner_display_expected(m_impl_sh.borrow(), [](const auto & impl) noexcept {
        return details::platform::get_primary_monitor(impl.m_platform_display_storage);
    });
}

std::size_t Display::getMonitorCount() const noexcept
{
    return query_owner_impl(m_impl_sh.borrow(), std::size_t {0u}, [](const auto & impl) noexcept {
        return details::platform::get_monitor_count(impl.m_platform_display_storage);
    });
}

std::expected<MonitorInfo, std::error_code> Display::getMonitor(std::size_t index) const noexcept
{
    return with_owner_display_expected(m_impl_sh.borrow(), [index](const auto & impl) noexcept {
        return details::platform::get_monitor(impl.m_platform_display_storage, index);
    });
}

std::span<MonitorInfo> Display::queryMonitors(std::span<MonitorInfo> out) const noexcept
{
    if (out.empty()) { return {}; }
    return query_owner_impl(m_impl_sh.borrow(), std::span<MonitorInfo> {}, [out](const auto & impl) noexcept {
        return details::platform::query_monitors(impl.m_platform_display_storage, out);
    });
}

std::expected<Window, std::error_code> Display::createWindow(const WindowOptions & options) noexcept
{
    auto created = with_owner_display_expected(m_impl_sh.borrow(), [&options](auto & impl) noexcept {
        return impl.createWindow(options);
    }, true);
    if (not created) { return std::unexpected(created.error()); }
    return Window {m_impl_sh, created->m_slot_index, created->m_id, created->m_native_handle};
}

std::expected<std::size_t, std::error_code> Display::dispatchOsEvents() noexcept
{
    return with_owner_display_expected(m_impl_sh.borrow(), [](auto & impl) noexcept {
        return details::platform::dispatch_os_events(impl.m_platform_display_storage, impl.host());
    });
}

std::expected<std::size_t, std::error_code> Display::dispatchOsEventsImpl(void * context_p, live_resize_callback_t callback_f) noexcept
{
    return with_owner_display_expected(m_impl_sh.borrow(), [context_p, callback_f](auto & impl) noexcept {
        details::DisplayImpl::ScopedLiveResizeCallback guard {impl, details::LiveResizeCallback {context_p, callback_f}};
        return details::platform::dispatch_os_events(impl.m_platform_display_storage, impl.host());
    });
}

std::error_code Display::wait() noexcept
{
    return with_owner_display(m_impl_sh.borrow(), false, [](auto & impl) noexcept {
        return details::platform::wait_until(impl.m_platform_display_storage, impl.host(), std::nullopt);
    });
}

std::error_code Display::waitUntil(clock_t::time_point deadline) noexcept
{
    return with_owner_display(m_impl_sh.borrow(), false, [deadline](auto & impl) noexcept {
        return details::platform::wait_until(impl.m_platform_display_storage, impl.host(), deadline);
    });
}

bool Display::canWait() const noexcept
{
    return query_owner_impl(m_impl_sh.borrow(), false, [](const auto & impl) noexcept {
        return not impl.hasWakePending()
            and not details::platform::has_pending_os_events(impl.m_platform_display_storage);
    });
}

void Display::wake() noexcept
{
    if (not m_impl_sh or m_impl_sh->hasStateFlag(details::DisplayStateFlags::eShutdown)) { return; }
    if (not m_impl_sh->setStateFlag(details::DisplayStateFlags::eWakePending)) {
        details::platform::wake(m_impl_sh->m_platform_display_storage);
    }
}

void Display::setWakeTarget(utils::AnyWakeableRef wake_target) noexcept
{
    if (not m_impl_sh) { return; }
    std::scoped_lock lock {m_impl_sh->m_wake_target_mutex};
    m_impl_sh->m_wake_target = wake_target;
}

bool Display::tryPopEvent(Event & out_event) noexcept
{
    return m_impl_sh and m_impl_sh->tryPopEvent(out_event);
}

std::optional<Event> Display::tryPopEvent() noexcept
{
    Event event {};
    if (not this->tryPopEvent(event)) { return std::nullopt; }
    return event;
}

std::span<Event> Display::drainEvents(std::span<Event> out_events) noexcept
{
    if (not m_impl_sh) { return {}; }
    return m_impl_sh->drainEvents(out_events);
}

bool Display::hasPendingEvents() const noexcept
{
    return query_impl(m_impl_sh.borrow(), false, [](const auto & impl) noexcept { return impl.hasPendingEvents(); });
}

std::size_t Display::getPendingEventCount() const noexcept
{
    return query_impl(m_impl_sh.borrow(), std::size_t {0u}, [](const auto & impl) noexcept { return impl.getPendingEventCount(); });
}

std::uint64_t Display::getDroppedEventCount() const noexcept
{
    return query_impl(m_impl_sh.borrow(), std::uint64_t {0u}, [](const auto & impl) noexcept { return impl.getDroppedEventCount(); });
}

std::expected<Display, std::error_code> make_display(const DisplayOptions & options) noexcept
{
    auto impl_sh = details::DisplayImpl::create(options);
    if (not impl_sh) { return std::unexpected(impl_sh.error()); }
    return Display {std::move(*impl_sh)};
}

} // namespace lcf::win

namespace lcf::win::utils::details {

StorageRequirements display_storage_requirements(const DisplayOptions & options) noexcept
{ return win::details::DisplayImpl::get_storage_requirements(options); }

} // namespace lcf::win::utils::details

#include <window/core/Display.h>
#include <window/core/error.h>

#include "internal/DisplayImpl.h"

#include <atomic>
#include <memory>
#include <memory_resource>
#include <new>
#include <ranges>
#include <utility>

namespace lcf::win::platform {

void DisplayHost::pushEvent(const Event & event) const noexcept { if (m_impl_p) { m_impl_p->pushEvent(event); } }
void DisplayHost::notifyLiveResize(WindowId id, const ResizeEvent & event) const noexcept { if (m_impl_p) { m_impl_p->notifyLiveResize(id, event); } }
void DisplayHost::storeWindowState(std::uint32_t slot_index, const WindowStateSnapshot & state) const noexcept { if (m_impl_p) { m_impl_p->storeWindowState(slot_index, state); } }
WindowStateSnapshot DisplayHost::loadWindowState(std::uint32_t slot_index) const noexcept { return m_impl_p ? m_impl_p->loadWindowState(slot_index) : WindowStateSnapshot {}; }
WindowId DisplayHost::getSlotWindowId(std::uint32_t slot_index) const noexcept { return m_impl_p ? m_impl_p->getSlotWindowId(slot_index) : WindowId::eInvalid; }
PlatformWindowStorage * DisplayHost::getWindowStorage(std::uint32_t slot_index) const noexcept { return m_impl_p ? m_impl_p->getWindowStorage(slot_index) : nullptr; }
std::size_t DisplayHost::getMaxWindowCount() const noexcept { return m_impl_p ? m_impl_p->getMaxWindowCount() : 0u; }
bool DisplayHost::consumeWakeFlag() const noexcept { return m_impl_p and m_impl_p->consumeWakeFlag(); }
bool DisplayHost::isWakeFlagSet() const noexcept { return m_impl_p and m_impl_p->isWakeFlagSet(); }
bool DisplayHost::capturesTimestamps() const noexcept { return m_impl_p and m_impl_p->capturesTimestamps(); }

} // namespace lcf::win::platform

namespace lcf::win {

namespace stdr = std::ranges;

StorageRequirements DisplayOptions::getStorageRequirements() const noexcept { return Display::get_storage_requirements(*this); }
StorageRequirements Display::get_storage_requirements(const DisplayOptions & options) noexcept { return details::DisplayImpl::storage_requirements(options); }

std::expected<Display, std::error_code> Display::create(DisplayOptions options) noexcept
{
    if (options.getMaxWindows() == 0) { return std::unexpected(make_error_code(errc::invalid_window_limit)); }
    if (options.getEventQueueCapacity() == 0) { return std::unexpected(make_error_code(errc::invalid_queue_capacity)); }
    auto * resource_p = options.getMemoryResource() ? options.getMemoryResource() : std::pmr::get_default_resource();
    std::shared_ptr<details::DisplayImpl> impl_sp {};
    try {
        std::pmr::polymorphic_allocator<details::DisplayImpl> alloc {resource_p};
        impl_sp = std::allocate_shared<details::DisplayImpl>(alloc, options, *resource_p);
    } catch (const std::bad_alloc &) { return std::unexpected(make_error_code(errc::out_of_memory)); }
    catch (...) { return std::unexpected(make_error_code(errc::unexpected_exception)); }
    if (const auto ec = platform::display_init(impl_sp->m_platform, impl_sp->host())) {
        impl_sp->m_is_shutdown.store(true, std::memory_order_release);
        return std::unexpected(ec);
    }
    impl_sp->m_platform_ready.store(true, std::memory_order_release);
    return Display {std::move(impl_sp)};
}

Display::~Display() noexcept
{
    if (m_impl_sp) { m_impl_sp->shutdownOnOwnerThread(); }
}

Display::Display(Display && other) noexcept = default;

Display & Display::operator=(Display && other) noexcept
{
    if (this != &other) {
        if (m_impl_sp) { m_impl_sp->shutdownOnOwnerThread(); }
        m_impl_sp = std::move(other.m_impl_sp);
    }
    return *this;
}

BackendKind Display::getBackendKind() const noexcept { return platform::backend_kind(); }
bool Display::isOwnerThread() const noexcept { return m_impl_sp and m_impl_sp->isOwnerThread(); }
std::size_t Display::getActiveWindowCount() const noexcept { return m_impl_sp ? m_impl_sp->m_active_window_count.load(std::memory_order_relaxed) : 0u; }
std::size_t Display::getMaxWindowCount() const noexcept { return m_impl_sp ? m_impl_sp->m_slots.size() : 0u; }

std::expected<DisplayInfo, std::error_code> Display::getPrimaryDisplay() const noexcept
{
    if (not m_impl_sp) { return std::unexpected(make_error_code(errc::platform_init_failed)); }
    if (not m_impl_sp->isOwnerThread()) { return std::unexpected(make_error_code(errc::wrong_thread)); }
    return platform::get_primary_display(m_impl_sp->m_platform);
}

std::size_t Display::getDisplayCount() const noexcept
{
    return (m_impl_sp and m_impl_sp->isOwnerThread()) ? platform::get_display_count(m_impl_sp->m_platform) : 0u;
}

std::expected<DisplayInfo, std::error_code> Display::getDisplay(std::size_t index) const noexcept
{
    if (not m_impl_sp) { return std::unexpected(make_error_code(errc::platform_init_failed)); }
    if (not m_impl_sp->isOwnerThread()) { return std::unexpected(make_error_code(errc::wrong_thread)); }
    return platform::get_display(m_impl_sp->m_platform, index);
}

std::span<DisplayInfo> Display::queryDisplays(std::span<DisplayInfo> out) const noexcept
{
    if (not m_impl_sp or not m_impl_sp->isOwnerThread() or out.empty()) { return {}; }
    return platform::query_displays(m_impl_sp->m_platform, out);
}

std::expected<Window, std::error_code> Display::createWindow(const WindowCreateInfo & info) noexcept
{
    if (not m_impl_sp or m_impl_sp->m_is_shutdown.load(std::memory_order_acquire)) { return std::unexpected(make_error_code(errc::platform_init_failed)); }
    if (not m_impl_sp->isOwnerThread()) { return std::unexpected(make_error_code(errc::wrong_thread)); }
    if (const auto ratio = info.getSizeRatio()) {
        if (not (ratio->first > 0.0f and ratio->first <= 1.0f and ratio->second > 0.0f and ratio->second <= 1.0f)) {
            return std::unexpected(make_error_code(errc::invalid_argument));
        }
    } else if (info.getLogicalSize().isEmpty()) {
        return std::unexpected(make_error_code(errc::invalid_argument));
    }
    const auto free_it = stdr::find_if(m_impl_sp->m_slots, [](const auto & slot) noexcept {
        return not is_valid(slot.m_active_id.load(std::memory_order_relaxed));
    });
    if (free_it == m_impl_sp->m_slots.end()) { return std::unexpected(make_error_code(errc::window_limit_reached)); }
    const auto slot_index = static_cast<std::uint32_t>(stdr::distance(m_impl_sp->m_slots.begin(), free_it));
    std::uint32_t raw_id = 0;
    do { raw_id = m_impl_sp->m_next_window_id.fetch_add(1u, std::memory_order_relaxed); } while (raw_id == 0u);
    const auto id = static_cast<WindowId>(raw_id);
    auto & slot = m_impl_sp->m_slots[slot_index];
    WindowHandle handle {};
    WindowStateSnapshot initial_state {};
    // Publish id before platform create so synchronous OS messages during CreateWindowExW resolve this slot.
    slot.m_active_id.store(id, std::memory_order_release);
    if (const auto ec = platform::window_create(m_impl_sp->m_platform, slot.m_platform, m_impl_sp->host(), slot_index, id, info, handle, initial_state)) {
        slot.m_active_id.store(WindowId::eInvalid, std::memory_order_release);
        slot.m_state.reset();
        return std::unexpected(ec);
    }
    slot.m_native_handle = handle;
    slot.m_state.store(initial_state);
    m_impl_sp->m_active_window_count.fetch_add(1u, std::memory_order_relaxed);
    return Window {std::weak_ptr<details::DisplayImpl> {m_impl_sp}, slot_index, id};
}

StepReport Display::driveOne() noexcept
{
    if (not m_impl_sp) { return StepReport::make_from_error_code(make_error_code(errc::platform_init_failed)); }
    if (not m_impl_sp->isOwnerThread()) { return StepReport::make_from_error_code(make_error_code(errc::wrong_thread)); }
    return platform::drive_one(m_impl_sp->m_platform, m_impl_sp->host());
}

StepReport Display::pumpEvents(std::size_t max_count) noexcept
{
    if (not m_impl_sp) { return StepReport::make_from_error_code(make_error_code(errc::platform_init_failed)); }
    if (not m_impl_sp->isOwnerThread()) { return StepReport::make_from_error_code(make_error_code(errc::wrong_thread)); }
    return platform::pump_events(m_impl_sp->m_platform, m_impl_sp->host(), max_count);
}

std::error_code Display::waitUntil(clock_t::time_point deadline) noexcept
{
    if (not m_impl_sp) { return make_error_code(errc::platform_init_failed); }
    if (not m_impl_sp->isOwnerThread()) { return make_error_code(errc::wrong_thread); }
    return platform::wait_until(m_impl_sp->m_platform, m_impl_sp->host(), deadline);
}

bool Display::canWait() const noexcept
{
    if (not m_impl_sp or not m_impl_sp->isOwnerThread()) { return true; }
    return not m_impl_sp->isWakeFlagSet() and not platform::has_pending_os_events(m_impl_sp->m_platform);
}

void Display::wake() noexcept
{
    if (not m_impl_sp or m_impl_sp->m_is_shutdown.load(std::memory_order_acquire)) { return; }
    if (not m_impl_sp->m_wake_pending.exchange(true, std::memory_order_acq_rel)) { platform::wake(m_impl_sp->m_platform); }
}

void Display::setWakeTarget(AnyWakeableRef wake_target) noexcept
{
    if (not m_impl_sp) { return; }
    std::scoped_lock lock {m_impl_sp->m_observer_mutex};
    m_impl_sp->m_wake_target = wake_target;
}

void Display::setLiveResizeObserver(AnyLiveResizeObserverRef observer) noexcept
{
    if (not m_impl_sp) { return; }
    std::scoped_lock lock {m_impl_sp->m_observer_mutex};
    m_impl_sp->m_live_resize_observer = observer;
}

std::optional<Event> Display::tryPopEvent() noexcept { return m_impl_sp ? m_impl_sp->m_event_ring.tryPop() : std::nullopt; }
std::span<Event> Display::drainEvents(std::span<Event> out) noexcept { return m_impl_sp ? m_impl_sp->m_event_ring.drain(out) : std::span<Event> {}; }
bool Display::hasPendingEvents() const noexcept { return m_impl_sp and m_impl_sp->m_event_ring.hasPending(); }
std::size_t Display::getPendingEventCount() const noexcept { return m_impl_sp ? m_impl_sp->m_event_ring.getPendingCount() : 0u; }
std::uint64_t Display::getDroppedEventCount() const noexcept { return m_impl_sp ? m_impl_sp->m_event_ring.getDroppedCount() : 0u; }

} // namespace lcf::win

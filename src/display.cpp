#include <window/core/Display.h>
#include <window/core/error.h>

#include "internal/DisplayImpl.h"

#include <atomic>
#include <memory>
#include <memory_resource>
#include <new>
#include <ranges>
#include <type_traits>
#include <utility>

namespace lcf::win::details::platform {

void DisplayHost::pushEvent(const Event & event) const noexcept { if (m_impl_p) { m_impl_p->pushEvent(event); } }
void DisplayHost::notifyLiveResize(WindowId id, const ResizeEvent & event) const noexcept { if (m_impl_p) { m_impl_p->notifyLiveResize(id, event); } }
void DisplayHost::storeWindowState(std::uint32_t slot_index, const WindowStateSnapshot & state) const noexcept { if (m_impl_p) { m_impl_p->storeWindowState(slot_index, state); } }
WindowStateSnapshot DisplayHost::loadWindowState(std::uint32_t slot_index) const noexcept { return m_impl_p ? m_impl_p->loadWindowState(slot_index) : WindowStateSnapshot {}; }
WindowId DisplayHost::getSlotWindowId(std::uint32_t slot_index) const noexcept { return m_impl_p ? m_impl_p->getSlotWindowId(slot_index) : WindowId::eInvalid; }
PlatformWindowStorage * DisplayHost::getWindowStorage(std::uint32_t slot_index) const noexcept { return m_impl_p ? m_impl_p->getWindowStorage(slot_index) : nullptr; }
std::size_t DisplayHost::getMaxWindowCount() const noexcept { return m_impl_p ? m_impl_p->getMaxWindowCount() : 0u; }
bool DisplayHost::consumeWakeFlag() const noexcept { return m_impl_p and m_impl_p->consumeWakeFlag(); }
bool DisplayHost::isWakeFlagSet() const noexcept { return m_impl_p and m_impl_p->isWakeFlagSet(); }

} // namespace lcf::win::details::platform

namespace lcf::win {

namespace stdr = std::ranges;

StorageRequirements DisplayOptions::getStorageRequirementsImpl(std::type_identity<Event> tag) const noexcept
{ return details::DisplayCore::storage_requirements(*this, tag); }
StorageRequirements DisplayOptions::getStorageRequirementsImpl(std::type_identity<TimedEvent> tag) const noexcept
{ return details::DisplayCore::storage_requirements(*this, tag); }

namespace details {

namespace {

template <event_type_c EventT>
std::expected<std::shared_ptr<DisplayImpl>, std::error_code> create_display_impl(DisplayOptions options, std::type_identity<EventT> tag) noexcept
{
    if (options.getMaxWindows() == 0) { return std::unexpected(make_error_code(errc::invalid_window_limit)); }
    if (options.getEventQueueCapacity() == 0) { return std::unexpected(make_error_code(errc::invalid_queue_capacity)); }
    auto * resource_p = options.getMemoryResource() ? options.getMemoryResource() : std::pmr::get_default_resource();
    std::shared_ptr<DisplayImpl> impl_sp {};
    try {
        std::pmr::polymorphic_allocator<DisplayImpl> alloc {resource_p};
        impl_sp = std::allocate_shared<DisplayImpl>(alloc, tag, options, *resource_p);
    } catch (const std::bad_alloc &) { return std::unexpected(make_error_code(errc::out_of_memory)); }
    catch (...) { return std::unexpected(make_error_code(errc::unexpected_exception)); }
    if (const auto ec = platform::display_init(impl_sp->m_platform_display_storage, impl_sp->host(), options.getPlatformOptions())) {
        impl_sp->m_is_shutdown.store(true, std::memory_order_release);
        return std::unexpected(ec);
    }
    impl_sp->m_platform_ready.store(true, std::memory_order_release);
    return impl_sp;
}

} // namespace

StorageRequirements DisplayCore::storage_requirements(const DisplayOptions & options, std::type_identity<Event>) noexcept
{ return DisplayImpl::storage_requirements<Event>(options); }
StorageRequirements DisplayCore::storage_requirements(const DisplayOptions & options, std::type_identity<TimedEvent>) noexcept
{ return DisplayImpl::storage_requirements<TimedEvent>(options); }

std::expected<DisplayCore, std::error_code> DisplayCore::create(DisplayOptions options, std::type_identity<Event> tag) noexcept
{
    auto impl = create_display_impl(std::move(options), tag);
    if (not impl) { return std::unexpected(impl.error()); }
    return DisplayCore {std::move(*impl)};
}

std::expected<DisplayCore, std::error_code> DisplayCore::create(DisplayOptions options, std::type_identity<TimedEvent> tag) noexcept
{
    auto impl = create_display_impl(std::move(options), tag);
    if (not impl) { return std::unexpected(impl.error()); }
    return DisplayCore {std::move(*impl)};
}

DisplayCore::~DisplayCore() noexcept
{
    if (m_impl_sp) { m_impl_sp->shutdownOnOwnerThread(); }
}

DisplayCore::DisplayCore(DisplayCore && other) noexcept = default;

DisplayCore & DisplayCore::operator=(DisplayCore && other) noexcept
{
    if (this != &other) {
        if (m_impl_sp) { m_impl_sp->shutdownOnOwnerThread(); }
        m_impl_sp = std::move(other.m_impl_sp);
    }
    return *this;
}

BackendKind DisplayCore::getBackendKind() const noexcept { return m_impl_sp ? platform::backend_kind(m_impl_sp->m_platform_display_storage) : BackendKind::eUnknown; }
bool DisplayCore::isOwnerThread() const noexcept { return m_impl_sp and m_impl_sp->isOwnerThread(); }
std::size_t DisplayCore::getActiveWindowCount() const noexcept { return m_impl_sp ? m_impl_sp->m_active_window_count.load(std::memory_order_relaxed) : 0u; }
std::size_t DisplayCore::getMaxWindowCount() const noexcept { return m_impl_sp ? m_impl_sp->m_slots.size() : 0u; }

std::expected<DisplayInfo, std::error_code> DisplayCore::getPrimaryDisplay() const noexcept
{
    if (not m_impl_sp) { return std::unexpected(make_error_code(errc::platform_init_failed)); }
    if (not m_impl_sp->isOwnerThread()) { return std::unexpected(make_error_code(errc::wrong_thread)); }
    return platform::get_primary_display(m_impl_sp->m_platform_display_storage);
}

std::size_t DisplayCore::getDisplayCount() const noexcept
{
    return (m_impl_sp and m_impl_sp->isOwnerThread()) ? platform::get_display_count(m_impl_sp->m_platform_display_storage) : 0u;
}

std::expected<DisplayInfo, std::error_code> DisplayCore::getDisplay(std::size_t index) const noexcept
{
    if (not m_impl_sp) { return std::unexpected(make_error_code(errc::platform_init_failed)); }
    if (not m_impl_sp->isOwnerThread()) { return std::unexpected(make_error_code(errc::wrong_thread)); }
    return platform::get_display(m_impl_sp->m_platform_display_storage, index);
}

std::span<DisplayInfo> DisplayCore::queryDisplays(std::span<DisplayInfo> out) const noexcept
{
    if (not m_impl_sp or not m_impl_sp->isOwnerThread() or out.empty()) { return {}; }
    return platform::query_displays(m_impl_sp->m_platform_display_storage, out);
}

std::expected<Window, std::error_code> DisplayCore::createWindow(const WindowOptions & options) noexcept
{
    if (not m_impl_sp or m_impl_sp->m_is_shutdown.load(std::memory_order_acquire)) { return std::unexpected(make_error_code(errc::platform_init_failed)); }
    if (not m_impl_sp->isOwnerThread()) { return std::unexpected(make_error_code(errc::wrong_thread)); }
    if (const auto ratio = options.getSizeRatio()) {
        if (not (ratio->first > 0.0f and ratio->first <= 1.0f and ratio->second > 0.0f and ratio->second <= 1.0f)) {
            return std::unexpected(make_error_code(errc::invalid_argument));
        }
    } else if (options.getLogicalSize().isEmpty()) {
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
    win::platform::WindowHandle handle {};
    WindowStateSnapshot initial_state {};
    // Publish id before platform create so synchronous OS messages during CreateWindowExW resolve this slot.
    slot.m_active_id.store(id, std::memory_order_release);
    if (const auto ec = platform::window_create(m_impl_sp->m_platform_display_storage, slot.m_platform_window_storage, m_impl_sp->host(), slot_index, id, options, handle, initial_state)) {
        slot.m_active_id.store(WindowId::eInvalid, std::memory_order_release);
        slot.m_state.reset();
        return std::unexpected(ec);
    }
    slot.m_native_handle = handle;
    slot.m_state.store(initial_state);
    m_impl_sp->m_active_window_count.fetch_add(1u, std::memory_order_relaxed);
    return Window {std::weak_ptr<DisplayImpl> {m_impl_sp}, slot_index, id};
}

StepReport DisplayCore::driveOne() noexcept
{
    if (not m_impl_sp) { return StepReport::make_from_error_code(make_error_code(errc::platform_init_failed)); }
    if (not m_impl_sp->isOwnerThread()) { return StepReport::make_from_error_code(make_error_code(errc::wrong_thread)); }
    return platform::drive_one(m_impl_sp->m_platform_display_storage, m_impl_sp->host());
}

StepReport DisplayCore::pumpEvents(std::size_t max_count) noexcept
{
    if (not m_impl_sp) { return StepReport::make_from_error_code(make_error_code(errc::platform_init_failed)); }
    if (not m_impl_sp->isOwnerThread()) { return StepReport::make_from_error_code(make_error_code(errc::wrong_thread)); }
    return platform::pump_events(m_impl_sp->m_platform_display_storage, m_impl_sp->host(), max_count);
}

std::error_code DisplayCore::waitUntil(clock_t::time_point deadline) noexcept
{
    if (not m_impl_sp) { return make_error_code(errc::platform_init_failed); }
    if (not m_impl_sp->isOwnerThread()) { return make_error_code(errc::wrong_thread); }
    return platform::wait_until(m_impl_sp->m_platform_display_storage, m_impl_sp->host(), deadline);
}

bool DisplayCore::canWait() const noexcept
{
    if (not m_impl_sp or not m_impl_sp->isOwnerThread()) { return true; }
    return not m_impl_sp->isWakeFlagSet() and not platform::has_pending_os_events(m_impl_sp->m_platform_display_storage);
}

void DisplayCore::wake() noexcept
{
    if (not m_impl_sp or m_impl_sp->m_is_shutdown.load(std::memory_order_acquire)) { return; }
    if (not m_impl_sp->m_wake_pending.exchange(true, std::memory_order_acq_rel)) { platform::wake(m_impl_sp->m_platform_display_storage); }
}

void DisplayCore::setWakeTarget(AnyWakeableRef wake_target) noexcept
{
    if (not m_impl_sp) { return; }
    std::scoped_lock lock {m_impl_sp->m_observer_mutex};
    m_impl_sp->m_wake_target = wake_target;
}

void DisplayCore::setLiveResizeObserver(AnyLiveResizeObserverRef observer) noexcept
{
    if (not m_impl_sp) { return; }
    std::scoped_lock lock {m_impl_sp->m_observer_mutex};
    m_impl_sp->m_live_resize_observer = observer;
}

bool DisplayCore::tryPopEvent(Event & out) noexcept { return m_impl_sp and m_impl_sp->tryPopEvent(out); }
bool DisplayCore::tryPopEvent(TimedEvent & out) noexcept { return m_impl_sp and m_impl_sp->tryPopEvent(out); }
std::span<Event> DisplayCore::drainEvents(std::span<Event> out) noexcept { return m_impl_sp ? m_impl_sp->drainEvents(out) : std::span<Event> {}; }
std::span<TimedEvent> DisplayCore::drainEvents(std::span<TimedEvent> out) noexcept { return m_impl_sp ? m_impl_sp->drainEvents(out) : std::span<TimedEvent> {}; }
bool DisplayCore::hasPendingEvents() const noexcept { return m_impl_sp and m_impl_sp->hasPendingEvents(); }
std::size_t DisplayCore::getPendingEventCount() const noexcept { return m_impl_sp ? m_impl_sp->getPendingEventCount() : 0u; }
std::uint64_t DisplayCore::getDroppedEventCount() const noexcept { return m_impl_sp ? m_impl_sp->getDroppedEventCount() : 0u; }

} // namespace details

} // namespace lcf::win

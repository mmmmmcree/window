#include <window/Display.h>
#include <window/error.h>
#include <window/utils/enum_flags.h>
#include <window/utils/storage.h>

#include "internal/AtomicWindowState.h"
#include "internal/EventRingBuffer.h"
#include "platform/platform.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <memory_resource>
#include <mutex>
#include <new>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace lcf::win::details {

inline constexpr std::size_t k_shared_ctrl_overhead = 128u;

enum class DisplayStateFlags : std::uint8_t
{
    eNone = 0x0u,
    ePlatformReady = 0x1u << 0,
    eShutdown = 0x1u << 1,
    eWakePending = 0x1u << 2,
};

} // namespace lcf::win::details

namespace lcf::win {

template <>
inline constexpr bool is_enum_flags_v<details::DisplayStateFlags> = true;

} // namespace lcf::win

namespace lcf::win::details {

namespace stdr = std::ranges;

namespace {

[[nodiscard]] constexpr bool has_valid_display_options(const DisplayOptions & options) noexcept
{
    return options.getMaxWindows() > 0u and options.getMaxWindows() <= UINT32_MAX
        and options.getEventQueueCapacity() > 0u and options.getEventQueueCapacity() <= UINT32_MAX;
}

[[nodiscard]] constexpr bool has_valid_window_options(const WindowOptions & options) noexcept
{
    if (const auto ratio = options.getSizeRatio()) {
        if (not (ratio->first > 0.0f and ratio->first <= 1.0f and ratio->second > 0.0f and ratio->second <= 1.0f)) {
            return false;
        }
    } else if (options.getLogicalSize().isEmpty()) {
        return false;
    }
    const auto min_size = options.getMinSize();
    const auto max_size = options.getMaxSize();
    if (min_size and min_size->isEmpty()) { return false; }
    if (max_size and max_size->isEmpty()) { return false; }
    if (min_size and max_size and (min_size->getWidth() > max_size->getWidth() or min_size->getHeight() > max_size->getHeight())) {
        return false;
    }
    return true;
}

template <typename T>
[[nodiscard]] constexpr StorageRequirements shared_object_storage() noexcept
{
    return StorageRequirements {
        sizeof(T) + k_shared_ctrl_overhead,
        std::max(alignof(T), alignof(std::max_align_t)),
    };
}

} // namespace

struct WindowSlot
{
    WindowSlot() noexcept = default;
    WindowSlot(const WindowSlot &) = delete;
    WindowSlot & operator=(const WindowSlot &) = delete;

    std::atomic<WindowId> m_active_id {WindowId::eInvalid};
    AtomicWindowState m_state {};
    platform::PlatformWindowStorage m_platform_window_storage {};
};

struct DisplayImpl
{
    using EventRingVariant = std::variant<EventRingBuffer<Event>, EventRingBuffer<TimedEvent>>;

    template <event_type_c EventT>
    [[nodiscard]] static constexpr StorageRequirements getStorageRequirements(const DisplayOptions & options) noexcept
    {
        if (not has_valid_display_options(options)) { return {}; }
        return shared_object_storage<DisplayImpl>()
            + EventRingBuffer<EventT>::getStorageRequirements(options.getEventQueueCapacity())
            + container_overhead(1u)
            + storage_requirements_of<WindowSlot>(options.getMaxWindows());
    }

    template <event_type_c EventT>
    DisplayImpl(std::type_identity<EventT>, const DisplayOptions & options, std::pmr::memory_resource & resource) :
        m_owner_thread_id(std::this_thread::get_id()),
        m_wake_target(options.getWakeTarget()),
        m_live_resize_observer(options.getLiveResizeObserver()),
        m_event_ring(
            std::in_place_type<EventRingBuffer<EventT>>,
            options.getEventQueueCapacity(), options.getOverflowPolicy(), options.getFlags(), resource),
        m_slots(options.getMaxWindows(), std::addressof(resource)) {}

    ~DisplayImpl() noexcept { this->shutdownOnOwnerThread(); }
    [[nodiscard]] platform::DisplayHost host() noexcept { return platform::DisplayHost {*this}; }
    [[nodiscard]] bool isOwnerThread() const noexcept { return std::this_thread::get_id() == m_owner_thread_id; }

    [[nodiscard]] bool hasStateFlag(DisplayStateFlags flag) const noexcept
    { return has_flags(static_cast<DisplayStateFlags>(m_state.load(std::memory_order_acquire)), flag); }

    bool setStateFlag(DisplayStateFlags flag) noexcept
    {
        const auto bit = std::to_underlying(flag);
        return (m_state.fetch_or(bit, std::memory_order_acq_rel) & bit) != 0u;
    }

    bool clearStateFlag(DisplayStateFlags flag) noexcept
    {
        const auto bit = std::to_underlying(flag);
        return (m_state.fetch_and(static_cast<std::uint8_t>(~bit), std::memory_order_acq_rel) & bit) != 0u;
    }

    void shutdownOnOwnerThread() noexcept
    {
        if (this->setStateFlag(DisplayStateFlags::eShutdown)) { return; }
        if (not this->hasStateFlag(DisplayStateFlags::ePlatformReady)) { return; }
        for (auto & slot : m_slots) {
            if (is_valid(slot.m_active_id.exchange(WindowId::eInvalid, std::memory_order_acq_rel))) {
                platform::window_destroy(m_platform_display_storage, slot.m_platform_window_storage, this->host());
                slot.m_state.reset();
                m_active_window_count.fetch_sub(1u, std::memory_order_relaxed);
            }
        }
        platform::display_shutdown(m_platform_display_storage, this->host());
        (void)this->clearStateFlag(DisplayStateFlags::ePlatformReady);
    }

    static bool push_to_ring(EventRingBuffer<Event> & ring, const Event & event) noexcept
    { return ring.push(event); }

    static bool push_to_ring(EventRingBuffer<TimedEvent> & ring, const Event & event) noexcept
    { return ring.push(TimedEvent {.m_event = event, .m_timestamp = TimedEvent::clock_t::now()}); }

    void pushEvent(const Event & event) noexcept
    {
        const bool became_non_empty = std::visit([&](auto & ring) noexcept { return push_to_ring(ring, event); }, m_event_ring);
        if (not became_non_empty) { return; }
        AnyWakeableRef target {};
        {
            std::scoped_lock lock {m_observer_mutex};
            target = m_wake_target;
        }
        target.wake();
    }

    template <event_type_c EventT>
    bool tryPopEvent(EventT & out) noexcept
    {
        auto * ring = std::get_if<EventRingBuffer<EventT>>(&m_event_ring);
        return ring and ring->tryPop(out);
    }

    template <event_type_c EventT>
    std::span<EventT> drainEvents(std::span<EventT> out) noexcept
    {
        auto * ring = std::get_if<EventRingBuffer<EventT>>(&m_event_ring);
        return ring ? ring->drain(out) : std::span<EventT> {};
    }

    [[nodiscard]] bool hasPendingEvents() const noexcept
    { return std::visit([](const auto & ring) noexcept { return ring.hasPending(); }, m_event_ring); }
    [[nodiscard]] std::size_t getPendingEventCount() const noexcept
    { return std::visit([](const auto & ring) noexcept { return ring.getPendingCount(); }, m_event_ring); }
    [[nodiscard]] std::uint64_t getDroppedEventCount() const noexcept
    { return std::visit([](const auto & ring) noexcept { return ring.getDroppedCount(); }, m_event_ring); }

    void notifyLiveResize(WindowId id, const ResizeEvent & event) noexcept
    {
        AnyLiveResizeObserverRef observer {};
        {
            std::scoped_lock lock {m_observer_mutex};
            observer = m_live_resize_observer;
        }
        observer.notify(id, event);
    }

    void storeWindowState(std::uint32_t slot_index, const WindowStateSnapshot & state) noexcept
    { if (slot_index < m_slots.size()) { m_slots[slot_index].m_state.store(state); } }
    [[nodiscard]] WindowStateSnapshot loadWindowState(std::uint32_t slot_index) const noexcept
    { return slot_index < m_slots.size() ? m_slots[slot_index].m_state.load() : WindowStateSnapshot {}; }
    [[nodiscard]] WindowId getSlotWindowId(std::uint32_t slot_index) const noexcept
    { return slot_index < m_slots.size() ? m_slots[slot_index].m_active_id.load(std::memory_order_acquire) : WindowId::eInvalid; }
    [[nodiscard]] platform::PlatformWindowStorage * getWindowStorage(std::uint32_t slot_index) noexcept
    { return slot_index < m_slots.size() ? &m_slots[slot_index].m_platform_window_storage : nullptr; }
    [[nodiscard]] std::size_t getMaxWindowCount() const noexcept { return m_slots.size(); }
    void clearWakePending() noexcept { (void)this->clearStateFlag(DisplayStateFlags::eWakePending); }
    [[nodiscard]] bool takeWakePending() noexcept { return this->clearStateFlag(DisplayStateFlags::eWakePending); }
    [[nodiscard]] bool hasWakePending() const noexcept { return this->hasStateFlag(DisplayStateFlags::eWakePending); }

    [[nodiscard]] const WindowSlot * findLiveSlot(std::uint32_t slot_index, WindowId id) const noexcept
    {
        if (not is_valid(id) or slot_index >= m_slots.size()) { return nullptr; }
        const auto & slot = m_slots[slot_index];
        return slot.m_active_id.load(std::memory_order_acquire) == id ? &slot : nullptr;
    }

    [[nodiscard]] WindowSlot * findLiveSlot(std::uint32_t slot_index, WindowId id) noexcept
    {
        if (not is_valid(id) or slot_index >= m_slots.size()) { return nullptr; }
        auto & slot = m_slots[slot_index];
        return slot.m_active_id.load(std::memory_order_acquire) == id ? &slot : nullptr;
    }

    template <typename Fn>
    [[nodiscard]] std::error_code mutateWindow(std::uint32_t slot_index, WindowId id, Fn && fn) noexcept
    {
        if (not this->isOwnerThread()) { return make_error_code(errc::wrong_thread); }
        auto * slot_p = this->findLiveSlot(slot_index, id);
        if (not slot_p) { return make_error_code(errc::window_not_created); }
        return fn(m_platform_display_storage, slot_p->m_platform_window_storage);
    }

    [[nodiscard]] std::error_code destroySlot(std::uint32_t slot_index, WindowId id) noexcept
    {
        if (not is_valid(id) or slot_index >= m_slots.size() or this->hasStateFlag(DisplayStateFlags::eShutdown)) { return {}; }
        if (not this->isOwnerThread()) { return make_error_code(errc::wrong_thread); }
        auto & slot = m_slots[slot_index];
        WindowId expected = id;
        if (not slot.m_active_id.compare_exchange_strong(expected, WindowId::eInvalid, std::memory_order_acq_rel)) { return {}; }
        platform::window_destroy(m_platform_display_storage, slot.m_platform_window_storage, this->host());
        slot.m_state.reset();
        m_active_window_count.fetch_sub(1u, std::memory_order_relaxed);
        return {};
    }

    std::thread::id m_owner_thread_id {};
    std::atomic<std::uint8_t> m_state {0u};
    std::atomic<std::uint32_t> m_next_window_id {1u};
    std::atomic<std::size_t> m_active_window_count {0u};
    mutable std::mutex m_observer_mutex;
    AnyWakeableRef m_wake_target {};
    AnyLiveResizeObserverRef m_live_resize_observer {};
    EventRingVariant m_event_ring;
    std::pmr::vector<WindowSlot> m_slots;
    platform::PlatformDisplayStorage m_platform_display_storage {};
};

namespace platform {

void DisplayHost::pushEvent(const Event & event) const noexcept { if (m_impl_p) { m_impl_p->pushEvent(event); } }
void DisplayHost::notifyLiveResize(WindowId id, const ResizeEvent & event) const noexcept { if (m_impl_p) { m_impl_p->notifyLiveResize(id, event); } }
void DisplayHost::storeWindowState(std::uint32_t slot_index, const WindowStateSnapshot & state) const noexcept { if (m_impl_p) { m_impl_p->storeWindowState(slot_index, state); } }
WindowStateSnapshot DisplayHost::loadWindowState(std::uint32_t slot_index) const noexcept { return m_impl_p ? m_impl_p->loadWindowState(slot_index) : WindowStateSnapshot {}; }
WindowId DisplayHost::getSlotWindowId(std::uint32_t slot_index) const noexcept { return m_impl_p ? m_impl_p->getSlotWindowId(slot_index) : WindowId::eInvalid; }
PlatformWindowStorage * DisplayHost::getWindowStorage(std::uint32_t slot_index) const noexcept { return m_impl_p ? m_impl_p->getWindowStorage(slot_index) : nullptr; }
std::size_t DisplayHost::getMaxWindowCount() const noexcept { return m_impl_p ? m_impl_p->getMaxWindowCount() : 0u; }
void DisplayHost::clearWakePending() const noexcept { if (m_impl_p) { m_impl_p->clearWakePending(); } }
bool DisplayHost::takeWakePending() const noexcept { return m_impl_p and m_impl_p->takeWakePending(); }
bool DisplayHost::hasWakePending() const noexcept { return m_impl_p and m_impl_p->hasWakePending(); }

} // namespace platform

namespace {

template <event_type_c EventT>
std::expected<std::shared_ptr<DisplayImpl>, std::error_code> create_display_impl(const DisplayOptions & options, std::type_identity<EventT> tag) noexcept
{
    if (options.getMaxWindows() == 0u or options.getMaxWindows() > UINT32_MAX) {
        return std::unexpected(make_error_code(errc::invalid_window_limit));
    }
    if (options.getEventQueueCapacity() == 0u or options.getEventQueueCapacity() > UINT32_MAX) {
        return std::unexpected(make_error_code(errc::invalid_queue_capacity));
    }
    auto & resource = options.getMemoryResource();
    std::shared_ptr<DisplayImpl> impl_sp {};
    try {
        std::pmr::polymorphic_allocator<DisplayImpl> alloc {std::addressof(resource)};
        impl_sp = std::allocate_shared<DisplayImpl>(alloc, tag, options, resource);
    } catch (const std::bad_alloc &) { return std::unexpected(make_error_code(errc::out_of_memory)); }
    catch (...) { return std::unexpected(make_error_code(errc::unexpected_exception)); }
    if (const auto ec = platform::display_init(impl_sp->m_platform_display_storage, impl_sp->host(), options.getPlatformOptions())) {
        (void)impl_sp->setStateFlag(DisplayStateFlags::eShutdown);
        return std::unexpected(ec);
    }
    (void)impl_sp->setStateFlag(DisplayStateFlags::ePlatformReady);
    return impl_sp;
}

template <typename Fn>
std::error_code mutate_window(const std::shared_ptr<DisplayImpl> & impl_sp, std::uint32_t slot_index, WindowId id, Fn && fn) noexcept
{
    if (not impl_sp) { return make_error_code(errc::window_not_created); }
    return impl_sp->mutateWindow(slot_index, id, std::forward<Fn>(fn));
}

} // namespace

std::expected<DisplayHandle, std::error_code> DisplayHandle::create(const DisplayOptions & options, std::type_identity<Event> tag) noexcept
{
    auto impl = create_display_impl(options, tag);
    if (not impl) { return std::unexpected(impl.error()); }
    return DisplayHandle {std::move(*impl)};
}

std::expected<DisplayHandle, std::error_code> DisplayHandle::create(const DisplayOptions & options, std::type_identity<TimedEvent> tag) noexcept
{
    auto impl = create_display_impl(options, tag);
    if (not impl) { return std::unexpected(impl.error()); }
    return DisplayHandle {std::move(*impl)};
}

DisplayHandle::~DisplayHandle() noexcept = default;
DisplayHandle::DisplayHandle(DisplayHandle && other) noexcept = default;
DisplayHandle & DisplayHandle::operator=(DisplayHandle && other) noexcept = default;
DisplayHandle DisplayHandle::share() const noexcept { return DisplayHandle {m_impl_sp}; }

void DisplayHandle::shutdown() noexcept
{
    if (m_impl_sp) { m_impl_sp->shutdownOnOwnerThread(); }
}

BackendKind DisplayHandle::getBackendKind() const noexcept { return m_impl_sp ? platform::backend_kind(m_impl_sp->m_platform_display_storage) : BackendKind::eUnknown; }
bool DisplayHandle::isOwnerThread() const noexcept { return m_impl_sp and m_impl_sp->isOwnerThread(); }
std::size_t DisplayHandle::getActiveWindowCount() const noexcept { return m_impl_sp ? m_impl_sp->m_active_window_count.load(std::memory_order_relaxed) : 0u; }
std::size_t DisplayHandle::getMaxWindowCount() const noexcept { return m_impl_sp ? m_impl_sp->m_slots.size() : 0u; }

std::expected<DisplayInfo, std::error_code> DisplayHandle::getPrimaryDisplay() const noexcept
{
    if (not m_impl_sp) { return std::unexpected(make_error_code(errc::platform_init_failed)); }
    if (not m_impl_sp->isOwnerThread()) { return std::unexpected(make_error_code(errc::wrong_thread)); }
    return platform::get_primary_display(m_impl_sp->m_platform_display_storage);
}

std::size_t DisplayHandle::getDisplayCount() const noexcept
{
    return (m_impl_sp and m_impl_sp->isOwnerThread()) ? platform::get_display_count(m_impl_sp->m_platform_display_storage) : 0u;
}

std::expected<DisplayInfo, std::error_code> DisplayHandle::getDisplay(std::size_t index) const noexcept
{
    if (not m_impl_sp) { return std::unexpected(make_error_code(errc::platform_init_failed)); }
    if (not m_impl_sp->isOwnerThread()) { return std::unexpected(make_error_code(errc::wrong_thread)); }
    return platform::get_display(m_impl_sp->m_platform_display_storage, index);
}

std::span<DisplayInfo> DisplayHandle::queryDisplays(std::span<DisplayInfo> out) const noexcept
{
    if (not m_impl_sp or not m_impl_sp->isOwnerThread() or out.empty()) { return {}; }
    return platform::query_displays(m_impl_sp->m_platform_display_storage, out);
}

std::expected<CreatedWindow, std::error_code> DisplayHandle::createWindow(const WindowOptions & options) noexcept
{
    if (not m_impl_sp or m_impl_sp->hasStateFlag(DisplayStateFlags::eShutdown)) { return std::unexpected(make_error_code(errc::platform_init_failed)); }
    if (not m_impl_sp->isOwnerThread()) { return std::unexpected(make_error_code(errc::wrong_thread)); }
    if (not has_valid_window_options(options)) { return std::unexpected(make_error_code(errc::invalid_argument)); }
    const auto free_it = stdr::find_if(m_impl_sp->m_slots, [](const auto & slot) noexcept {
        return not is_valid(slot.m_active_id.load(std::memory_order_relaxed));
    });
    if (free_it == m_impl_sp->m_slots.end()) { return std::unexpected(make_error_code(errc::window_limit_reached)); }
    const auto slot_index = static_cast<std::uint32_t>(stdr::distance(m_impl_sp->m_slots.begin(), free_it));
    std::uint32_t raw_id = 0u;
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
    slot.m_state.store(initial_state);
    m_impl_sp->m_active_window_count.fetch_add(1u, std::memory_order_relaxed);
    return CreatedWindow {.m_slot_index = slot_index, .m_id = id, .m_native_handle = handle};
}

std::expected<std::size_t, std::error_code> DisplayHandle::dispatchOsEvents() noexcept
{
    if (not m_impl_sp) { return std::unexpected(make_error_code(errc::platform_init_failed)); }
    if (not m_impl_sp->isOwnerThread()) { return std::unexpected(make_error_code(errc::wrong_thread)); }
    return platform::dispatch_os_events(m_impl_sp->m_platform_display_storage, m_impl_sp->host());
}

std::error_code DisplayHandle::wait() noexcept
{
    if (not m_impl_sp) { return make_error_code(errc::platform_init_failed); }
    if (not m_impl_sp->isOwnerThread()) { return make_error_code(errc::wrong_thread); }
    return platform::wait_until(m_impl_sp->m_platform_display_storage, m_impl_sp->host(), std::nullopt);
}

std::error_code DisplayHandle::waitUntil(clock_t::time_point deadline) noexcept
{
    if (not m_impl_sp) { return make_error_code(errc::platform_init_failed); }
    if (not m_impl_sp->isOwnerThread()) { return make_error_code(errc::wrong_thread); }
    return platform::wait_until(m_impl_sp->m_platform_display_storage, m_impl_sp->host(), deadline);
}

bool DisplayHandle::canWait() const noexcept
{
    if (not m_impl_sp or not m_impl_sp->isOwnerThread()) { return false; }
    return not m_impl_sp->hasWakePending() and not platform::has_pending_os_events(m_impl_sp->m_platform_display_storage);
}

void DisplayHandle::wake() noexcept
{
    if (not m_impl_sp or m_impl_sp->hasStateFlag(DisplayStateFlags::eShutdown)) { return; }
    if (not m_impl_sp->setStateFlag(DisplayStateFlags::eWakePending)) { platform::wake(m_impl_sp->m_platform_display_storage); }
}

void DisplayHandle::setWakeTarget(AnyWakeableRef wake_target) noexcept
{
    if (not m_impl_sp) { return; }
    std::scoped_lock lock {m_impl_sp->m_observer_mutex};
    m_impl_sp->m_wake_target = wake_target;
}

void DisplayHandle::setLiveResizeObserver(AnyLiveResizeObserverRef observer) noexcept
{
    if (not m_impl_sp) { return; }
    std::scoped_lock lock {m_impl_sp->m_observer_mutex};
    m_impl_sp->m_live_resize_observer = observer;
}

bool DisplayHandle::tryPopEvent(Event & out) noexcept { return m_impl_sp and m_impl_sp->tryPopEvent(out); }
bool DisplayHandle::tryPopEvent(TimedEvent & out) noexcept { return m_impl_sp and m_impl_sp->tryPopEvent(out); }
std::span<Event> DisplayHandle::drainEvents(std::span<Event> out) noexcept { return m_impl_sp ? m_impl_sp->drainEvents(out) : std::span<Event> {}; }
std::span<TimedEvent> DisplayHandle::drainEvents(std::span<TimedEvent> out) noexcept { return m_impl_sp ? m_impl_sp->drainEvents(out) : std::span<TimedEvent> {}; }
bool DisplayHandle::hasPendingEvents() const noexcept { return m_impl_sp and m_impl_sp->hasPendingEvents(); }
std::size_t DisplayHandle::getPendingEventCount() const noexcept { return m_impl_sp ? m_impl_sp->getPendingEventCount() : 0u; }
std::uint64_t DisplayHandle::getDroppedEventCount() const noexcept { return m_impl_sp ? m_impl_sp->getDroppedEventCount() : 0u; }

bool DisplayHandle::isWindowAlive(std::uint32_t slot_index, WindowId id) const noexcept
{
    return m_impl_sp and m_impl_sp->findLiveSlot(slot_index, id) != nullptr;
}

WindowStateSnapshot DisplayHandle::getWindowState(std::uint32_t slot_index, WindowId id) const noexcept
{
    if (not m_impl_sp) { return {}; }
    const auto * slot_p = m_impl_sp->findLiveSlot(slot_index, id);
    return slot_p ? slot_p->m_state.load() : WindowStateSnapshot {};
}

std::error_code DisplayHandle::showWindow(std::uint32_t slot_index, WindowId id) noexcept
{ return mutate_window(m_impl_sp, slot_index, id, &platform::window_show); }

std::error_code DisplayHandle::hideWindow(std::uint32_t slot_index, WindowId id) noexcept
{ return mutate_window(m_impl_sp, slot_index, id, &platform::window_hide); }

std::error_code DisplayHandle::focusWindow(std::uint32_t slot_index, WindowId id) noexcept
{ return mutate_window(m_impl_sp, slot_index, id, &platform::window_focus); }

std::error_code DisplayHandle::setWindowTitle(std::uint32_t slot_index, WindowId id, std::string_view utf8_title) noexcept
{ return mutate_window(m_impl_sp, slot_index, id, [utf8_title](auto & d, auto & w) noexcept { return platform::window_set_title(d, w, utf8_title); }); }

std::error_code DisplayHandle::setWindowLogicalSize(std::uint32_t slot_index, WindowId id, LogicalSize size) noexcept
{
    if (size.isEmpty()) { return make_error_code(errc::invalid_argument); }
    return mutate_window(m_impl_sp, slot_index, id, [size](auto & d, auto & w) noexcept { return platform::window_set_logical_size(d, w, size); });
}

std::error_code DisplayHandle::setWindowPosition(std::uint32_t slot_index, WindowId id, Position position) noexcept
{ return mutate_window(m_impl_sp, slot_index, id, [position](auto & d, auto & w) noexcept { return platform::window_set_position(d, w, position); }); }

std::error_code DisplayHandle::setWindowMode(std::uint32_t slot_index, WindowId id, WindowMode mode) noexcept
{ return mutate_window(m_impl_sp, slot_index, id, [mode](auto & d, auto & w) noexcept { return platform::window_set_mode(d, w, mode); }); }

std::error_code DisplayHandle::setWindowResizable(std::uint32_t slot_index, WindowId id, bool resizable) noexcept
{ return mutate_window(m_impl_sp, slot_index, id, [resizable](auto & d, auto & w) noexcept { return platform::window_set_resizable(d, w, resizable); }); }

std::error_code DisplayHandle::setWindowBorderless(std::uint32_t slot_index, WindowId id, bool borderless) noexcept
{ return mutate_window(m_impl_sp, slot_index, id, [borderless](auto & d, auto & w) noexcept { return platform::window_set_borderless(d, w, borderless); }); }

std::error_code DisplayHandle::setWindowCursorMode(std::uint32_t slot_index, WindowId id, CursorMode mode) noexcept
{ return mutate_window(m_impl_sp, slot_index, id, [mode](auto & d, auto & w) noexcept { return platform::window_set_cursor_mode(d, w, mode); }); }

std::error_code DisplayHandle::destroyWindow(std::uint32_t slot_index, WindowId id) noexcept
{ return m_impl_sp ? m_impl_sp->destroySlot(slot_index, id) : std::error_code {}; }

} // namespace lcf::win::details

namespace lcf::win {

template <>
StorageRequirements storage_requirements_of<Display>(const DisplayOptions & options) noexcept
{ return details::DisplayImpl::getStorageRequirements<Event>(options); }

template <>
StorageRequirements storage_requirements_of<TimedDisplay>(const DisplayOptions & options) noexcept
{ return details::DisplayImpl::getStorageRequirements<TimedEvent>(options); }

} // namespace lcf::win

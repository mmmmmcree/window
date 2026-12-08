#pragma once

#include <window/WindowEvent.h>
#include <window/core/error.h>
#include <window/declarations/enums.h>
#include <window/declarations/structs.h>
#include <window/options.h>
#include <window/platform/WindowHandle.h>
#include <window/utils/AnyLiveResizeObserverRef.h>
#include <window/utils/AnyWakeableRef.h>

#include "AtomicWindowState.h"
#include "EventRingBuffer.h"
#include "platform/platform.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <mutex>
#include <span>
#include <thread>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace lcf::win::details {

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

struct WindowSlot
{
    WindowSlot() noexcept = default;
    WindowSlot(const WindowSlot &) = delete;
    WindowSlot & operator=(const WindowSlot &) = delete;

    std::atomic<WindowId> m_active_id {WindowId::eInvalid};
    win::platform::WindowHandle m_native_handle {};
    AtomicWindowState m_state {};
    platform::PlatformWindowStorage m_platform_window_storage {};
};

struct DisplayImpl
{
    using EventRingVariant = std::variant<EventRingBuffer<Event>, EventRingBuffer<TimedEvent>>;

    template <event_type_c EventT>
    static constexpr StorageRequirements storage_requirements(const DisplayOptions & options) noexcept
    {
        return storage_for_shared<DisplayImpl>()
            + EventRingBuffer<EventT>::storage_requirements(options.getEventQueueCapacity())
            + storage_for_vector<WindowSlot>(options.getMaxWindows());
    }

    template <event_type_c EventT>
    DisplayImpl(std::type_identity<EventT>, const DisplayOptions & options, std::pmr::memory_resource & resource) :
        m_owner_thread_id(std::this_thread::get_id()),
        m_wake_target(options.getWakeTarget()),
        m_live_resize_observer(options.getLiveResizeObserver()),
        m_event_ring(
            std::in_place_type<EventRingBuffer<EventT>>,
            options.getEventQueueCapacity(), options.getOverflowPolicy(),
            options.isCoalescingMouseMoves(), options.isCoalescingResizes(), resource),
        m_slots(options.getMaxWindows(), &resource) {}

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
                m_active_window_count.fetch_sub(1, std::memory_order_relaxed);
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

    bool hasPendingEvents() const noexcept
    { return std::visit([](const auto & ring) noexcept { return ring.hasPending(); }, m_event_ring); }
    std::size_t getPendingEventCount() const noexcept
    { return std::visit([](const auto & ring) noexcept { return ring.getPendingCount(); }, m_event_ring); }
    std::uint64_t getDroppedEventCount() const noexcept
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
    WindowStateSnapshot loadWindowState(std::uint32_t slot_index) const noexcept
    { return slot_index < m_slots.size() ? m_slots[slot_index].m_state.load() : WindowStateSnapshot {}; }
    WindowId getSlotWindowId(std::uint32_t slot_index) const noexcept
    { return slot_index < m_slots.size() ? m_slots[slot_index].m_active_id.load(std::memory_order_acquire) : WindowId::eInvalid; }
    platform::PlatformWindowStorage * getWindowStorage(std::uint32_t slot_index) noexcept
    { return slot_index < m_slots.size() ? &m_slots[slot_index].m_platform_window_storage : nullptr; }
    [[nodiscard]] std::size_t getMaxWindowCount() const noexcept { return m_slots.size(); }
    void clearWakePending() noexcept { (void)this->clearStateFlag(DisplayStateFlags::eWakePending); }
    [[nodiscard]] bool takeWakePending() noexcept { return this->clearStateFlag(DisplayStateFlags::eWakePending); }
    [[nodiscard]] bool hasWakePending() const noexcept { return this->hasStateFlag(DisplayStateFlags::eWakePending); }

    const WindowSlot * findLiveSlot(std::uint32_t slot_index, WindowId id) const noexcept
    {
        if (not is_valid(id) or slot_index >= m_slots.size()) { return nullptr; }
        const auto & slot = m_slots[slot_index];
        return slot.m_active_id.load(std::memory_order_acquire) == id ? &slot : nullptr;
    }

    WindowSlot * findLiveSlot(std::uint32_t slot_index, WindowId id) noexcept
    {
        if (not is_valid(id) or slot_index >= m_slots.size()) { return nullptr; }
        auto & slot = m_slots[slot_index];
        return slot.m_active_id.load(std::memory_order_acquire) == id ? &slot : nullptr;
    }

    std::error_code destroySlot(std::uint32_t slot_index, WindowId id) noexcept
    {
        if (not is_valid(id) or slot_index >= m_slots.size() or this->hasStateFlag(DisplayStateFlags::eShutdown)) { return {}; }
        if (not this->isOwnerThread()) { return make_error_code(errc::wrong_thread); }
        auto & slot = m_slots[slot_index];
        WindowId expected = id;
        if (not slot.m_active_id.compare_exchange_strong(expected, WindowId::eInvalid, std::memory_order_acq_rel)) { return {}; }
        platform::window_destroy(m_platform_display_storage, slot.m_platform_window_storage, this->host());
        slot.m_state.reset();
        m_active_window_count.fetch_sub(1, std::memory_order_relaxed);
        return {};
    }

    std::thread::id m_owner_thread_id {};
    std::atomic<std::uint8_t> m_state {0u};
    std::atomic<std::uint32_t> m_next_window_id {1};
    std::atomic<std::size_t> m_active_window_count {0};
    mutable std::mutex m_observer_mutex;
    AnyWakeableRef m_wake_target {};
    AnyLiveResizeObserverRef m_live_resize_observer {};
    EventRingVariant m_event_ring;
    std::pmr::vector<WindowSlot> m_slots;
    platform::PlatformDisplayStorage m_platform_display_storage {};
};

} // namespace lcf::win::details

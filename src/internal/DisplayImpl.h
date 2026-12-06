#pragma once

#include <window/AnyWakeableRef.h>
#include <window/WindowEvent.h>
#include <window/WindowHandle.h>
#include <window/core/error.h>
#include <window/declarations/enums.h>
#include <window/declarations/structs.h>
#include <window/options.h>

#include "AtomicWindowState.h"
#include "EventRingBuffer.h"
#include "platform/platform.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <mutex>
#include <thread>
#include <vector>

namespace lcf::win::details {

struct WindowSlot
{
    std::atomic<std::uint32_t> m_active_id {0};
    WindowHandle m_native_handle {};
    AtomicWindowState m_state {};
    platform::PlatformWindowStorage m_platform {};

    WindowSlot() noexcept = default;
    WindowSlot(const WindowSlot &) = delete;
    WindowSlot & operator=(const WindowSlot &) = delete;
};

struct DisplayImpl final : platform::PlatformHost
{
    std::thread::id m_owner_thread_id {};
    std::atomic<bool> m_is_shutdown {false};
    std::atomic<bool> m_platform_ready {false};
    std::atomic<bool> m_wake_pending {false};
    std::atomic<std::uint32_t> m_next_window_id {1};
    std::atomic<std::size_t> m_active_window_count {0};

    mutable std::mutex m_observer_mutex;
    AnyWakeableRef m_wake_target {};
    AnyLiveResizeObserverRef m_live_resize_observer {};

    EventRingBuffer m_event_ring;
    std::pmr::vector<WindowSlot> m_slots;
    platform::PlatformDisplayStorage m_platform {};

    DisplayImpl(const DisplayOptions & options, std::pmr::memory_resource & resource) :
        m_owner_thread_id(std::this_thread::get_id()),
        m_wake_target(options.getWakeTarget()),
        m_live_resize_observer(options.getLiveResizeObserver()),
        m_event_ring(
            options.getEventQueueCapacity(),
            options.getOverflowPolicy(),
            options.coalescesMouseMoves(),
            options.coalescesResizes(),
            resource),
        m_slots(options.getMaxWindows(), &resource) {}

    ~DisplayImpl() noexcept override
    {
        this->shutdownOnOwnerThread();
    }

    bool isOwnerThread() const noexcept
    {
        return std::this_thread::get_id() == m_owner_thread_id;
    }

    void shutdownOnOwnerThread() noexcept
    {
        if (m_is_shutdown.exchange(true, std::memory_order_acq_rel)) { return; }
        if (not m_platform_ready.load(std::memory_order_acquire)) { return; }

        // Destroy all remaining windows before tearing down the display connection.
        for (std::size_t i = 0; i < m_slots.size(); ++i) {
            auto & slot = m_slots[i];
            if (slot.m_active_id.exchange(0u, std::memory_order_acq_rel) != 0u) {
                platform::window_destroy(m_platform, slot.m_platform, *this);
                slot.m_state.reset();
                m_active_window_count.fetch_sub(1, std::memory_order_relaxed);
            }
        }

        platform::display_shutdown(m_platform, *this);
        m_platform_ready.store(false, std::memory_order_release);
    }

    // PlatformHost overrides
    void pushEvent(const Event & event) noexcept override
    {
        if (m_event_ring.push(event)) {
            AnyWakeableRef target {};
            {
                std::scoped_lock lock {m_observer_mutex};
                target = m_wake_target;
            }
            target.wake();
        }
    }

    void notifyLiveResize(WindowId id, const ResizeEvent & event) noexcept override
    {
        AnyLiveResizeObserverRef observer {};
        {
            std::scoped_lock lock {m_observer_mutex};
            observer = m_live_resize_observer;
        }
        observer.notify(id, event);
    }

    void storeWindowState(std::uint32_t slot_index, const WindowStateSnapshot & state) noexcept override
    {
        if (slot_index < m_slots.size()) {
            m_slots[slot_index].m_state.store(state);
        }
    }

    WindowStateSnapshot loadWindowState(std::uint32_t slot_index) const noexcept override
    {
        if (slot_index < m_slots.size()) {
            return m_slots[slot_index].m_state.load();
        }
        return {};
    }

    WindowId getSlotWindowId(std::uint32_t slot_index) const noexcept override
    {
        if (slot_index < m_slots.size()) {
            return WindowId {m_slots[slot_index].m_active_id.load(std::memory_order_acquire)};
        }
        return {};
    }

    platform::PlatformWindowStorage * getWindowStorage(std::uint32_t slot_index) noexcept override
    {
        if (slot_index < m_slots.size()) {
            return &m_slots[slot_index].m_platform;
        }
        return nullptr;
    }

    std::size_t getMaxWindowCount() const noexcept override
    {
        return m_slots.size();
    }

    bool consumeWakeFlag() noexcept override
    {
        return m_wake_pending.exchange(false, std::memory_order_acq_rel);
    }

    bool isWakeFlagSet() const noexcept override
    {
        return m_wake_pending.load(std::memory_order_acquire);
    }

    // Slot helpers
    const WindowSlot * findLiveSlot(std::uint32_t slot_index, WindowId id) const noexcept
    {
        if (not id or slot_index >= m_slots.size()) { return nullptr; }
        const auto & slot = m_slots[slot_index];
        if (slot.m_active_id.load(std::memory_order_acquire) != id.m_value) { return nullptr; }
        return &slot;
    }

    WindowSlot * findLiveSlot(std::uint32_t slot_index, WindowId id) noexcept
    {
        if (not id or slot_index >= m_slots.size()) { return nullptr; }
        auto & slot = m_slots[slot_index];
        if (slot.m_active_id.load(std::memory_order_acquire) != id.m_value) { return nullptr; }
        return &slot;
    }

    std::error_code destroySlot(std::uint32_t slot_index, WindowId id) noexcept
    {
        if (not id or slot_index >= m_slots.size()) { return {}; }
        if (m_is_shutdown.load(std::memory_order_acquire)) { return {}; }
        if (not this->isOwnerThread()) { return make_error_code(errc::wrong_thread); }
        auto & slot = m_slots[slot_index];
        std::uint32_t expected = id.m_value;
        if (not slot.m_active_id.compare_exchange_strong(expected, 0u, std::memory_order_acq_rel)) {
            return {};
        }
        platform::window_destroy(m_platform, slot.m_platform, *this);
        slot.m_state.reset();
        m_active_window_count.fetch_sub(1, std::memory_order_relaxed);
        return {};
    }

    static StorageRequirements storage_requirements(const DisplayOptions & options) noexcept
    {
        StorageRequirements req {};
        req += storage_for_shared<DisplayImpl>();
        req += EventRingBuffer::storage_requirements(options.getEventQueueCapacity());
        req += storage_for_vector<WindowSlot>(options.getMaxWindows());
        return req;
    }
};

} // namespace lcf::win::details

#pragma once

#include <window/Window.h>
#include <window/declarations/concepts.h>
#include <window/declarations/enums.h>
#include <window/declarations/structs.h>
#include <window/error.h>
#include <window/events.h>
#include <window/options.h>
#include <window/platform/WindowHandle.h>
#include <window/utils/enum_flags.h>
#include <window/utils/handle.h>
#include <window/utils/storage.h>

#include "internal/AtomicWindowState.h"
#include "internal/DisplayHost.h"
#include "internal/EventRingBuffer.h"
#include "platform/platform.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <memory_resource>
#include <mutex>
#include <span>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace lcf::win::details {

enum class EDisplayStateFlags : std::uint8_t
{
    None = 0x0u,
    Shutdown = 0x1u << 0,
    WakePending = 0x1u << 1,
};

} // namespace lcf::win::details

namespace lcf::win::utils {

template <>
inline constexpr bool is_enum_flags_v<win::details::EDisplayStateFlags> = true;

} // namespace lcf::win::utils

namespace lcf::win::details {

using live_resize_callback_t = void (*)(void *, WindowId, const ResizeEvent &) noexcept;

struct CreatedWindow
{
    WindowSlotIndex m_slot_index {};
    WindowId m_id = WindowId::Invalid;
    win::platform::WindowHandle m_native_handle {};
};

struct LiveResizeCallback
{
    void * m_context_p = nullptr;
    live_resize_callback_t m_callback_f = nullptr;

    void notify(WindowId id, const ResizeEvent & event) const noexcept
    {
        if (m_callback_f) { m_callback_f(m_context_p, id, event); }
    }
};

struct WindowSlot
{
    WindowSlot() noexcept = default;
    WindowSlot(const WindowSlot &) = delete;
    WindowSlot & operator=(const WindowSlot &) = delete;

    std::atomic<WindowId> m_active_id {WindowId::Invalid};
    AtomicWindowState m_state {};
    platform::PlatformWindowStorage m_platform_window_storage {};
};

struct DisplayImpl
{
    // Owner-thread lock-free scope guard so modal resize callbacks never touch m_wake_target_mutex.
    class ScopedLiveResizeCallback
    {
    public:
        ScopedLiveResizeCallback(DisplayImpl & impl, LiveResizeCallback callback) noexcept :
            m_impl(impl),
            m_previous(std::exchange(impl.m_live_resize_callback, callback)) {}
        ~ScopedLiveResizeCallback() noexcept { m_impl.m_live_resize_callback = m_previous; }
        ScopedLiveResizeCallback(const ScopedLiveResizeCallback &) = delete;
        ScopedLiveResizeCallback & operator=(const ScopedLiveResizeCallback &) = delete;
    private:
        DisplayImpl & m_impl;
        LiveResizeCallback m_previous {};
    };

    static constexpr errc validate_display_options(const DisplayOptions & options) noexcept;
    static constexpr bool has_valid_display_options(const DisplayOptions & options) noexcept
    { return validate_display_options(options) == errc::ok; }

    static constexpr StorageRequirements get_storage_requirements(const DisplayOptions & options) noexcept
    {
        if (not has_valid_display_options(options)) { return {}; }
        return utils::storage_requirements_of<DisplayImpl>()
            + EventRingBuffer::get_storage_requirements(options.getEventQueueCapacity())
            + utils::details::container_overhead(1u)
            + utils::storage_requirements_of<WindowSlot>(options.getMaxWindows());
    }

    static std::expected<utils::SharedHandle<DisplayImpl *>, std::error_code> create(const DisplayOptions & options) noexcept;

    DisplayImpl(const DisplayOptions & options, std::pmr::memory_resource & resource) :
        m_resource_p(std::addressof(resource)),
        m_owner_thread_id(std::this_thread::get_id()),
        m_wake_target(options.getWakeTarget()),
        m_event_ring(options.getEventQueueCapacity(), options.getOverflowPolicy(), options.getFlags(), resource),
        m_slots(options.getMaxWindows(), std::addressof(resource)) {}

    ~DisplayImpl() noexcept { (void)this->shutdownOnOwnerThread(); }
    DisplayImpl(const DisplayImpl &) = delete;
    DisplayImpl & operator=(const DisplayImpl &) = delete;

    DisplayHost host() noexcept { return DisplayHost {*this}; }
    bool isOwnerThread() const noexcept { return std::this_thread::get_id() == m_owner_thread_id; }
    bool hasStateFlag(EDisplayStateFlags flag) const noexcept
    { return utils::has_flags(static_cast<EDisplayStateFlags>(m_state_flags.load(std::memory_order_acquire)), flag); }
    bool setStateFlag(EDisplayStateFlags flag) noexcept
    {
        const auto bit = std::to_underlying(flag);
        return (m_state_flags.fetch_or(bit, std::memory_order_acq_rel) & bit) != 0u;
    }
    bool clearStateFlag(EDisplayStateFlags flag) noexcept
    {
        const auto bit = std::to_underlying(flag);
        return (m_state_flags.fetch_and(std::to_underlying(utils::bit_not(flag)), std::memory_order_acq_rel) & bit) != 0u;
    }

    std::error_code shutdownOnOwnerThread() noexcept;
    void destroyActiveSlot(WindowSlot & slot) noexcept;
    void pushEvent(const Event & event) noexcept;
    void notifyLiveResize(WindowId id, const ResizeEvent & event) const noexcept
    { m_live_resize_callback.notify(id, event); }

    bool tryPopEvent(Event & out) noexcept { return m_event_ring.tryPop(out); }
    std::span<Event> drainEvents(std::span<Event> out) noexcept { return m_event_ring.drain(out); }
    bool hasPendingEvents() const noexcept { return m_event_ring.hasPending(); }
    std::size_t getPendingEventCount() const noexcept { return m_event_ring.getPendingCount(); }
    std::uint64_t getDroppedEventCount() const noexcept { return m_event_ring.getDroppedCount(); }

    std::expected<CreatedWindow, std::error_code> createWindow(const WindowOptions & options) noexcept;
    std::error_code destroySlot(WindowSlotIndex slot_index, WindowId id) noexcept;

    template <typename Self>
    auto && slotAt(this Self && self, WindowSlotIndex slot_index) noexcept
    { return self.m_slots[std::to_underlying(slot_index)]; }

    void storeWindowState(WindowSlotIndex slot_index, const WindowStateSnapshot & state) noexcept
    { this->slotAt(slot_index).m_state.store(state); }

    platform::PlatformWindowStorage * getActiveWindowStorage(WindowSlotIndex slot_index) noexcept
    {
        auto & slot = this->slotAt(slot_index);
        if (not is_valid(slot.m_active_id.load(std::memory_order_acquire))) { return nullptr; }
        return std::addressof(slot.m_platform_window_storage);
    }

    std::uint32_t getSlotCount() const noexcept { return static_cast<std::uint32_t>(m_slots.size()); }
    std::size_t getMaxWindowCount() const noexcept { return m_slots.size(); }
    void clearWakePending() noexcept { this->clearStateFlag(EDisplayStateFlags::WakePending); }
    bool takeWakePending() noexcept { return this->clearStateFlag(EDisplayStateFlags::WakePending); }
    bool hasWakePending() const noexcept { return this->hasStateFlag(EDisplayStateFlags::WakePending); }

    template <typename Self>
    auto * findLiveSlot(this Self && self, WindowSlotIndex slot_index, WindowId id) noexcept
    {
        using SlotPtr = decltype(self.m_slots.data());
        if (not is_valid(id)) { return SlotPtr {nullptr}; }
        auto & slot = self.slotAt(slot_index);
        if (slot.m_active_id.load(std::memory_order_acquire) != id) { return SlotPtr {nullptr}; }
        return std::addressof(slot);
    }

    std::pmr::memory_resource * m_resource_p = nullptr;
    std::thread::id m_owner_thread_id {};
    std::atomic<std::uint32_t> m_ref_count {1u};
    std::atomic<std::uint32_t> m_next_window_id {1u};
    std::atomic<std::uint8_t> m_state_flags {0u};
    std::atomic<std::size_t> m_active_window_count {0u};
    mutable std::mutex m_wake_target_mutex;
    utils::AnyWakeableRef m_wake_target {};
    // Only accessed on the owner thread during dispatchOsEvents().
    LiveResizeCallback m_live_resize_callback {};
    EventRingBuffer m_event_ring;
    std::pmr::vector<WindowSlot> m_slots;
    platform::PlatformDisplayStorage m_platform_display_storage {};
};

constexpr errc DisplayImpl::validate_display_options(const DisplayOptions & options) noexcept
{
    constexpr std::size_t k_max_u32 = std::numeric_limits<std::uint32_t>::max();
    if (options.getMaxWindows() == 0u or options.getMaxWindows() > k_max_u32) { return errc::invalid_window_limit; }
    if (options.getEventQueueCapacity() == 0u or options.getEventQueueCapacity() > k_max_u32) { return errc::invalid_queue_capacity; }
    return errc::ok;
}

constexpr bool is_valid_window_mode(EWindowMode mode) noexcept
{
    switch (mode) {
        case EWindowMode::Windowed:
        case EWindowMode::Minimized:
        case EWindowMode::Maximized:
        case EWindowMode::Fullscreen:
            return true;
    }
    return false;
}

std::error_code check_owner_display(utils::BorrowedHandle<const DisplayImpl *> impl_bh) noexcept;

} // namespace lcf::win::details

#pragma once

#include <window/WindowEvent.h>
#include <window/declarations/concepts.h>
#include <window/declarations/enums.h>
#include <window/declarations/structs.h>
#include <window/utils/enum_flags.h>
#include <window/utils/storage.h>

#include <algorithm>
#include <atomic>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <memory_resource>
#include <mutex>
#include <ranges>
#include <span>
#include <type_traits>
#include <variant>
#include <vector>

namespace lcf::win::details {

namespace stdr = std::ranges;

constexpr auto & event_of(auto & event) noexcept
{
    if constexpr (std::same_as<std::remove_cvref_t<decltype(event)>, TimedEvent>) { return event.m_event; }
    else { return event; }
}

constexpr void assign_timestamp(Event &, const Event &) noexcept {}
constexpr void assign_timestamp(TimedEvent & dst, const TimedEvent & src) noexcept { dst.m_timestamp = src.m_timestamp; }

constexpr bool try_coalesce_payload(PointerMoveEvent & prev, const PointerMoveEvent & next, DisplayFlags flags) noexcept
{
    if (has_flags(flags, DisplayFlags::eNoCoalesceMouseMoves) or prev.m_buttons != next.m_buttons) { return false; }
    prev.m_x = next.m_x;
    prev.m_y = next.m_y;
    prev.m_delta_x += next.m_delta_x;
    prev.m_delta_y += next.m_delta_y;
    return true;
}

constexpr bool try_coalesce_payload(RawMouseDeltaEvent & prev, const RawMouseDeltaEvent & next, DisplayFlags flags) noexcept
{
    if (has_flags(flags, DisplayFlags::eNoCoalesceMouseMoves) or prev.m_buttons != next.m_buttons) { return false; }
    prev.m_delta_x += next.m_delta_x;
    prev.m_delta_y += next.m_delta_y;
    return true;
}

constexpr bool try_coalesce_payload(ResizeEvent & prev, const ResizeEvent & next, DisplayFlags flags) noexcept
{
    if (has_flags(flags, DisplayFlags::eNoCoalesceResizes)) { return false; }
    prev = next;
    return true;
}

template <typename PayloadT>
constexpr bool try_coalesce_payload(PayloadT &, const PayloadT &, DisplayFlags) noexcept { return false; }

template <event_type_c EventT>
class EventRingBuffer
{
public:
    using event_t = EventT;
public:
    [[nodiscard]] static constexpr StorageRequirements getStorageRequirements(std::size_t capacity) noexcept
    { return container_overhead(1u) + storage_requirements_of<EventT>(capacity); }
    EventRingBuffer(std::size_t capacity, OverflowPolicy overflow_policy, DisplayFlags flags, std::pmr::memory_resource & resource) :
        m_ring(capacity, EventT {}, std::addressof(resource)),
        m_overflow_policy(overflow_policy),
        m_flags(flags) {}
    EventRingBuffer(const EventRingBuffer &) = delete;
    EventRingBuffer & operator=(const EventRingBuffer &) = delete;
public:
    // Returns true only on an empty -> non-empty transition for edge-triggered wakeup.
    bool push(const EventT & event) noexcept
    {
        std::scoped_lock lock {m_mutex};
        if (m_ring.empty()) { m_dropped_count.fetch_add(1u, std::memory_order_relaxed); return false; }
        if (m_count > 0u and this->tryCoalesceBackLocked(event)) { return false; }
        const bool was_empty = (m_count == 0u);
        if (m_count == m_ring.size()) {
            m_dropped_count.fetch_add(1u, std::memory_order_relaxed);
            if (m_overflow_policy == OverflowPolicy::eDropNewest) { return false; }
            m_ring[m_tail] = event;
            m_tail = (m_tail + 1u) % m_ring.size();
            m_head = m_tail;
            return false;
        }
        m_ring[m_tail] = event;
        m_tail = (m_tail + 1u) % m_ring.size();
        ++m_count;
        m_pending_count.store(m_count, std::memory_order_release);
        return was_empty;
    }

    bool tryPop(EventT & out) noexcept
    {
        std::scoped_lock lock {m_mutex};
        if (m_count == 0u) { return false; }
        out = m_ring[m_head];
        m_head = (m_head + 1u) % m_ring.size();
        --m_count;
        m_pending_count.store(m_count, std::memory_order_release);
        return true;
    }

    std::span<EventT> drain(std::span<EventT> out) noexcept
    {
        if (out.empty()) { return {}; }
        std::scoped_lock lock {m_mutex};
        const std::size_t take = std::min(m_count, out.size());
        if (take == 0u) { return {}; }
        const std::span<const EventT> ring {m_ring};
        const std::size_t first_part = std::min(take, ring.size() - m_head);
        auto next_out = stdr::copy(ring.subspan(m_head, first_part), out.begin()).out;
        if (take > first_part) { stdr::copy(ring.first(take - first_part), next_out); }
        m_head = (m_head + take) % ring.size();
        m_count -= take;
        m_pending_count.store(m_count, std::memory_order_release);
        return out.first(take);
    }

    [[nodiscard]] bool hasPending() const noexcept { return m_pending_count.load(std::memory_order_acquire) != 0u; }
    [[nodiscard]] std::size_t getPendingCount() const noexcept { return m_pending_count.load(std::memory_order_acquire); }
    [[nodiscard]] std::uint64_t getDroppedCount() const noexcept { return m_dropped_count.load(std::memory_order_relaxed); }
private:
    bool tryCoalesceBackLocked(const EventT & incoming) noexcept
    {
        EventT & back_slot = m_ring[(m_tail == 0u ? m_ring.size() : m_tail) - 1u];
        Event & back = event_of(back_slot);
        const Event & next = event_of(incoming);
        if (back.m_window_id != next.m_window_id or back.m_payload.index() != next.m_payload.index()) { return false; }
        const bool merged = std::visit([&]<typename T>(T & prev) noexcept {
            return try_coalesce_payload(prev, *std::get_if<T>(&next.m_payload), m_flags);
        }, back.m_payload);
        if (merged) { assign_timestamp(back_slot, incoming); }
        return merged;
    }
private:
    mutable std::mutex m_mutex;
    std::pmr::vector<EventT> m_ring;
    std::size_t m_head = 0;
    std::size_t m_tail = 0;
    std::size_t m_count = 0;
    OverflowPolicy m_overflow_policy = OverflowPolicy::eDropOldest;
    DisplayFlags m_flags = DisplayFlags::eNone;
    std::atomic<std::size_t> m_pending_count {0};
    std::atomic<std::uint64_t> m_dropped_count {0};
};

} // namespace lcf::win::details

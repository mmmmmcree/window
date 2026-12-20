#pragma once

#include <window/declarations/enums.h>
#include <window/declarations/structs.h>
#include <window/events.h>
#include <window/utils/enum_flags.h>
#include <window/utils/storage.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <memory_resource>
#include <mutex>
#include <ranges>
#include <span>
#include <variant>
#include <vector>

namespace lcf::win::details {

namespace stdr = std::ranges;

constexpr bool try_coalesce_payload(CursorMoveEvent & prev, const CursorMoveEvent & next, EDisplayFlags flags) noexcept
{
    if (utils::has_flags(flags, EDisplayFlags::NoCoalesceCursorMoves) or prev.m_buttons != next.m_buttons) { return false; }
    prev.m_x = next.m_x;
    prev.m_y = next.m_y;
    prev.m_delta_x += next.m_delta_x;
    prev.m_delta_y += next.m_delta_y;
    return true;
}

constexpr bool try_coalesce_payload(RawMouseDeltaEvent & prev, const RawMouseDeltaEvent & next, EDisplayFlags flags) noexcept
{
    if (utils::has_flags(flags, EDisplayFlags::NoCoalesceCursorMoves) or prev.m_buttons != next.m_buttons) { return false; }
    prev.m_delta_x += next.m_delta_x;
    prev.m_delta_y += next.m_delta_y;
    return true;
}

constexpr bool try_coalesce_payload(ResizeEvent & prev, const ResizeEvent & next, EDisplayFlags flags) noexcept
{
    if (utils::has_flags(flags, EDisplayFlags::NoCoalesceResizes)) { return false; }
    prev = next;
    return true;
}

template <typename PayloadT>
constexpr bool try_coalesce_payload(PayloadT &, const PayloadT &, EDisplayFlags) noexcept { return false; }

class EventRingBuffer
{
public:
    static constexpr StorageRequirements get_storage_requirements(std::size_t capacity) noexcept
    { return utils::details::container_overhead(1u) + utils::storage_requirements_of<Event>(capacity); }
    EventRingBuffer(std::size_t capacity, EOverflowPolicy overflow_policy, EDisplayFlags flags, std::pmr::memory_resource & resource) :
        m_ring(capacity, Event {}, std::addressof(resource)),
        m_overflow_policy(overflow_policy),
        m_flags(flags) {}
    EventRingBuffer(const EventRingBuffer &) = delete;
    EventRingBuffer & operator=(const EventRingBuffer &) = delete;
public:
    // Returns true only on an empty -> non-empty transition for edge-triggered wakeup.
    bool push(const Event & event) noexcept
    {
        std::scoped_lock lock {m_mutex};
        if (m_count > 0u and this->tryCoalesceBackLocked(event)) { return false; }
        const bool was_empty = (m_count == 0u);
        if (m_count == m_ring.size()) {
            m_dropped_count.fetch_add(1u, std::memory_order_relaxed);
            if (m_overflow_policy == EOverflowPolicy::DropNewest) { return false; }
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

    bool tryPop(Event & out) noexcept
    {
        std::scoped_lock lock {m_mutex};
        if (m_count == 0u) { return false; }
        out = m_ring[m_head];
        m_head = (m_head + 1u) % m_ring.size();
        --m_count;
        m_pending_count.store(m_count, std::memory_order_release);
        return true;
    }

    std::span<Event> drain(std::span<Event> out) noexcept
    {
        if (out.empty()) { return {}; }
        std::scoped_lock lock {m_mutex};
        const std::size_t take = std::min(m_count, out.size());
        if (take == 0u) { return {}; }
        const std::span<const Event> ring {m_ring};
        const std::size_t first_part = std::min(take, ring.size() - m_head);
        auto next_out = stdr::copy(ring.subspan(m_head, first_part), out.begin()).out;
        if (take > first_part) { stdr::copy(ring.first(take - first_part), next_out); }
        m_head = (m_head + take) % ring.size();
        m_count -= take;
        m_pending_count.store(m_count, std::memory_order_release);
        return out.first(take);
    }

    bool hasPending() const noexcept { return m_pending_count.load(std::memory_order_acquire) != 0u; }
    std::size_t getPendingCount() const noexcept { return m_pending_count.load(std::memory_order_acquire); }
    std::uint64_t getDroppedCount() const noexcept { return m_dropped_count.load(std::memory_order_relaxed); }
private:
    bool tryCoalesceBackLocked(const Event & next) noexcept
    {
        std::size_t back_index = m_tail;
        if (back_index == 0u) { back_index = m_ring.size(); }
        Event & back = m_ring[back_index - 1u];
        if (back.m_window_id != next.m_window_id or back.m_payload.index() != next.m_payload.index()) { return false; }
        return std::visit([&]<typename T>(T & prev) noexcept {
            return try_coalesce_payload(prev, *std::get_if<T>(&next.m_payload), m_flags);
        }, back.m_payload);
    }
private:
    mutable std::mutex m_mutex;
    std::pmr::vector<Event> m_ring;
    std::size_t m_head = 0;
    std::size_t m_tail = 0;
    std::size_t m_count = 0;
    EOverflowPolicy m_overflow_policy = EOverflowPolicy::DropOldest;
    EDisplayFlags m_flags = EDisplayFlags::None;
    std::atomic<std::size_t> m_pending_count {0};
    std::atomic<std::uint64_t> m_dropped_count {0};
};

} // namespace lcf::win::details

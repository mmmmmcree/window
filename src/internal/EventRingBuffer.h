#pragma once

#include <window/WindowEvent.h>
#include <window/declarations/concepts.h>
#include <window/declarations/enums.h>
#include <window/declarations/structs.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <mutex>
#include <ranges>
#include <span>
#include <vector>

namespace lcf::win::details {

namespace stdr = std::ranges;

inline constexpr std::size_t k_shared_ctrl_overhead = 128;
inline constexpr std::size_t k_pmr_alloc_slack = 64;

template <typename T>
constexpr StorageRequirements storage_for_shared() noexcept
{ return StorageRequirements {sizeof(T) + k_shared_ctrl_overhead, alignof(std::max_align_t)}; }

template <typename T>
constexpr StorageRequirements storage_for_vector(std::size_t count) noexcept
{ return count == 0 ? StorageRequirements {} : StorageRequirements::for_type<T>(count) + StorageRequirements {k_pmr_alloc_slack, alignof(std::max_align_t)}; }

constexpr Event & event_of(Event & event) noexcept { return event; }
constexpr const Event & event_of(const Event & event) noexcept { return event; }
constexpr Event & event_of(TimedEvent & event) noexcept { return event.m_event; }
constexpr const Event & event_of(const TimedEvent & event) noexcept { return event.m_event; }

constexpr void assign_timestamp(Event &, const Event &) noexcept {}
constexpr void assign_timestamp(TimedEvent & dst, const TimedEvent & src) noexcept { dst.m_timestamp = src.m_timestamp; }

template <event_type_c EventT>
class EventRingBuffer
{
public:
    using event_t = EventT;
public:
    static constexpr StorageRequirements storage_requirements(std::size_t capacity) noexcept { return storage_for_vector<EventT>(capacity); }
    EventRingBuffer(std::size_t capacity, OverflowPolicy overflow_policy, bool coalesce_mouse_moves, bool coalesce_resizes, std::pmr::memory_resource & resource) :
        m_ring(&resource),
        m_overflow_policy(overflow_policy),
        m_coalesce_mouse_moves(coalesce_mouse_moves),
        m_coalesce_resizes(coalesce_resizes) { m_ring.assign(capacity, EventT {}); }
    EventRingBuffer(const EventRingBuffer &) = delete;
    EventRingBuffer & operator=(const EventRingBuffer &) = delete;
public:
    // Returns true only on an empty -> non-empty transition for edge-triggered wakeup.
    bool push(const EventT & event) noexcept
    {
        std::scoped_lock lock {m_mutex};
        if (m_ring.empty()) { m_dropped_count.fetch_add(1, std::memory_order_relaxed); return false; }
        if (m_count > 0 and this->tryCoalesceBackLocked(event)) { return false; }
        const bool was_empty = (m_count == 0);
        if (m_count == m_ring.size()) {
            m_dropped_count.fetch_add(1, std::memory_order_relaxed);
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
        if (m_count == 0) { return false; }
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

    bool hasPending() const noexcept { return m_pending_count.load(std::memory_order_acquire) != 0; }
    std::size_t getPendingCount() const noexcept { return m_pending_count.load(std::memory_order_acquire); }
    std::uint64_t getDroppedCount() const noexcept { return m_dropped_count.load(std::memory_order_relaxed); }
private:
    bool tryCoalesceBackLocked(const EventT & incoming) noexcept
    {
        const std::size_t last_idx = (m_tail == 0 ? m_ring.size() : m_tail) - 1u;
        EventT & back_slot = m_ring[last_idx];
        Event & back = event_of(back_slot);
        const Event & next_ev = event_of(incoming);
        if (back.m_window_id != next_ev.m_window_id) { return false; }
        if (m_coalesce_mouse_moves) {
            if (auto * prev = std::get_if<PointerMoveEvent>(&back.m_payload)) {
                if (const auto * next = std::get_if<PointerMoveEvent>(&next_ev.m_payload); next and prev->m_buttons == next->m_buttons) {
                    prev->m_x = next->m_x;
                    prev->m_y = next->m_y;
                    prev->m_delta_x += next->m_delta_x;
                    prev->m_delta_y += next->m_delta_y;
                    assign_timestamp(back_slot, incoming);
                    return true;
                }
            } else if (auto * prev_raw = std::get_if<RawMouseDeltaEvent>(&back.m_payload)) {
                if (const auto * next_raw = std::get_if<RawMouseDeltaEvent>(&next_ev.m_payload); next_raw and prev_raw->m_buttons == next_raw->m_buttons) {
                    prev_raw->m_delta_x += next_raw->m_delta_x;
                    prev_raw->m_delta_y += next_raw->m_delta_y;
                    assign_timestamp(back_slot, incoming);
                    return true;
                }
            }
        }
        if (m_coalesce_resizes) {
            if (auto * prev = std::get_if<ResizeEvent>(&back.m_payload)) {
                if (const auto * next = std::get_if<ResizeEvent>(&next_ev.m_payload)) {
                    *prev = *next;
                    assign_timestamp(back_slot, incoming);
                    return true;
                }
            }
        }
        return false;
    }
private:
    mutable std::mutex m_mutex;
    std::pmr::vector<EventT> m_ring;
    std::size_t m_head = 0;
    std::size_t m_tail = 0;
    std::size_t m_count = 0;
    OverflowPolicy m_overflow_policy = OverflowPolicy::eDropOldest;
    bool m_coalesce_mouse_moves = true;
    bool m_coalesce_resizes = true;
    std::atomic<std::size_t> m_pending_count {0};
    std::atomic<std::uint64_t> m_dropped_count {0};
};

} // namespace lcf::win::details

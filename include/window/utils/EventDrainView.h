#pragma once

#include <window/config/macros.h>
#include <window/declarations/concepts.h>
#include <window/events.h>

#include <concepts>
#include <cstddef>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <ranges>
#include <type_traits>

LCF_WINDOW_EXPORT
namespace lcf::win::utils {

class EventDrainView
{
    using pop_fn_t = bool (*)(void *, Event &) noexcept;
    using has_pending_fn_t = bool (*)(const void *) noexcept;

    class Iterator
    {
    public:
        using iterator_concept = std::input_iterator_tag;
        using value_type = Event;
        using difference_type = std::ptrdiff_t;
    public:
        ~Iterator() noexcept = default;
        Iterator() noexcept = default;
        Iterator(void * source_p, pop_fn_t pop_f, std::size_t remaining_count) noexcept :
            m_source_p(source_p), m_pop_f(pop_f), m_remaining_count(remaining_count) {}
        Iterator(const Iterator &) = delete;
        Iterator(Iterator &&) noexcept = default;
        Iterator & operator=(const Iterator &) = delete;
        Iterator & operator=(Iterator &&) noexcept = default;
    public:
        const Event & operator*() const noexcept { return *m_current_event; }
        const Event * operator->() const noexcept { return std::addressof(*m_current_event); }
        Iterator & operator++() noexcept
        {
            if (not m_pop_f or m_remaining_count == 0u) { m_current_event.reset(); return *this; }
            --m_remaining_count;
            if (not m_current_event) { m_current_event.emplace(); }
            if (not m_pop_f(m_source_p, *m_current_event)) { m_current_event.reset(); }
            return *this;
        }
        void operator++(int) noexcept { ++(*this); }
        bool operator==(std::default_sentinel_t) const noexcept { return not m_current_event.has_value(); }
    private:
        void * m_source_p = nullptr;
        pop_fn_t m_pop_f = nullptr;
        std::size_t m_remaining_count = 0;
        std::optional<Event> m_current_event {};
    };
public:
    ~EventDrainView() noexcept = default;
    EventDrainView() noexcept = default;
    template <event_source_c Source>
    requires (not std::same_as<std::remove_cv_t<Source>, EventDrainView>) and (not std::is_const_v<Source>)
    explicit EventDrainView(Source & source, std::size_t max_count = std::numeric_limits<std::size_t>::max()) noexcept :
        m_source_p(std::addressof(source)),
        m_pop_f([](void * source_p, Event & out_event) noexcept { return static_cast<Source *>(source_p)->tryPopEvent(out_event); }),
        m_has_pending_f([](const void * source_p) noexcept { return static_cast<const Source *>(source_p)->hasPendingEvents(); }),
        m_max_count(max_count) {}
    EventDrainView(const EventDrainView &) noexcept = default;
    EventDrainView(EventDrainView &&) noexcept = default;
    EventDrainView & operator=(const EventDrainView &) noexcept = default;
    EventDrainView & operator=(EventDrainView &&) noexcept = default;
public:
    bool empty() const noexcept { return not m_has_pending_f or m_max_count == 0u or not m_has_pending_f(m_source_p); }
    Iterator begin() const noexcept
    {
        if (not m_pop_f or m_max_count == 0u) { return Iterator {}; }
        Iterator it {m_source_p, m_pop_f, m_max_count};
        ++it;
        return it;
    }
    std::default_sentinel_t end() const noexcept { return {}; }
private:
    void * m_source_p = nullptr;
    pop_fn_t m_pop_f = nullptr;
    has_pending_fn_t m_has_pending_f = nullptr;
    std::size_t m_max_count = 0;
};

} // namespace lcf::win::utils

namespace std::ranges {

template <>
inline constexpr bool enable_view<lcf::win::utils::EventDrainView> = true;

template <>
inline constexpr bool enable_borrowed_range<lcf::win::utils::EventDrainView> = true;

} // namespace std::ranges

#pragma once

#include <window/WindowEvent.h>
#include <window/config/macros.h>
#include <window/declarations/concepts.h>

#include <concepts>
#include <cstddef>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <ranges>
#include <type_traits>

LCF_WINDOW_EXPORT
namespace lcf::win {

template <event_type_c EventT = Event>
class EventDrainView
{
    using pop_fn_t = bool (*)(void *, EventT &) noexcept;
    using has_pending_fn_t = bool (*)(const void *) noexcept;

    class Iterator
    {
    public:
        using iterator_concept = std::input_iterator_tag;
        using value_type = EventT;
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
        [[nodiscard]] const EventT & operator*() const noexcept { return *m_current_event; }
        [[nodiscard]] const EventT * operator->() const noexcept { return std::addressof(*m_current_event); }
        Iterator & operator++() noexcept
        {
            if (not m_pop_f or m_remaining_count == 0u) { m_current_event.reset(); return *this; }
            --m_remaining_count;
            if (not m_current_event) { m_current_event.emplace(); }
            if (not m_pop_f(m_source_p, *m_current_event)) { m_current_event.reset(); }
            return *this;
        }
        void operator++(int) noexcept { ++(*this); }
        [[nodiscard]] bool operator==(std::default_sentinel_t) const noexcept { return not m_current_event.has_value(); }
    private:
        void * m_source_p = nullptr;
        pop_fn_t m_pop_f = nullptr;
        std::size_t m_remaining_count = 0;
        std::optional<EventT> m_current_event {};
    };
public:
    ~EventDrainView() noexcept = default;
    EventDrainView() noexcept = default;
    template <event_source_c<EventT> Source>
    requires (not std::same_as<std::remove_cv_t<Source>, EventDrainView>) and (not std::is_const_v<Source>)
    explicit EventDrainView(Source & source, std::size_t max_count = std::numeric_limits<std::size_t>::max()) noexcept :
        m_source_p(std::addressof(source)),
        m_pop_f([](void * p, EventT & out) noexcept { return static_cast<Source *>(p)->tryPopEvent(out); }),
        m_has_pending_f([](const void * p) noexcept { return static_cast<const Source *>(p)->hasPendingEvents(); }),
        m_max_count(max_count) {}
    EventDrainView(const EventDrainView &) noexcept = default;
    EventDrainView(EventDrainView &&) noexcept = default;
    EventDrainView & operator=(const EventDrainView &) noexcept = default;
    EventDrainView & operator=(EventDrainView &&) noexcept = default;
    [[nodiscard]] explicit operator bool() const noexcept { return not this->empty(); }
public:
    [[nodiscard]] bool empty() const noexcept { return not m_has_pending_f or m_max_count == 0u or not m_has_pending_f(m_source_p); }
    [[nodiscard]] Iterator begin() const noexcept
    {
        if (not m_pop_f or m_max_count == 0u) { return Iterator {}; }
        Iterator it {m_source_p, m_pop_f, m_max_count};
        ++it;
        return it;
    }
    [[nodiscard]] std::default_sentinel_t end() const noexcept { return {}; }
private:
    void * m_source_p = nullptr;
    pop_fn_t m_pop_f = nullptr;
    has_pending_fn_t m_has_pending_f = nullptr;
    std::size_t m_max_count = 0;
};

template <typename Source>
requires requires { typename Source::event_t; } and event_source_c<Source, typename Source::event_t>
EventDrainView(Source &, std::size_t = std::numeric_limits<std::size_t>::max()) -> EventDrainView<typename Source::event_t>;

} // namespace lcf::win

namespace std::ranges {

template <lcf::win::event_type_c EventT>
inline constexpr bool enable_view<lcf::win::EventDrainView<EventT>> = true;

} // namespace std::ranges

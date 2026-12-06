#pragma once

#include <window/config/macros.h>
#include <window/declarations/structs.h>

#include <concepts>
#include <type_traits>

LCF_WINDOW_EXPORT
namespace lcf::win {

struct Event;
struct TimedEvent;
struct ResizeEvent;

template <typename T>
concept event_type_c = std::same_as<std::remove_cvref_t<T>, Event> or std::same_as<std::remove_cvref_t<T>, TimedEvent>;

template <typename Wakeable>
concept wakeable_c = requires(Wakeable & wakeable) {
    { wakeable.wake() } noexcept -> std::same_as<void>;
};

template <typename Observer>
concept live_resize_observer_c = requires(Observer & observer, WindowId window_id, const ResizeEvent & event) {
    { observer.onLiveResize(window_id, event) } noexcept -> std::same_as<void>;
};

template <typename Source, typename EventT = Event>
concept event_source_c = event_type_c<EventT> and requires(Source & source, const Source & csource, EventT & out) {
    { source.tryPopEvent(out) } noexcept -> std::same_as<bool>;
    { csource.hasPendingEvents() } noexcept -> std::same_as<bool>;
};

} // namespace lcf::win

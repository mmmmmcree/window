#pragma once

#include <window/config/macros.h>
#include <window/declarations/structs.h>

#include <concepts>
#include <optional>

LCF_WINDOW_EXPORT
namespace lcf::win {

struct Event;
struct ResizeEvent;

template <typename Wakeable>
concept wakeable_c = requires(Wakeable & wakeable) {
    { wakeable.wake() } noexcept -> std::same_as<void>;
};

template <typename Observer>
concept live_resize_observer_c = requires(Observer & observer, WindowId window_id, const ResizeEvent & event) {
    { observer.onLiveResize(window_id, event) } noexcept -> std::same_as<void>;
};

template <typename Source>
concept event_source_c = requires(Source & source, const Source & csource) {
    { source.tryPopEvent() } noexcept -> std::same_as<std::optional<Event>>;
    { csource.hasPendingEvents() } noexcept -> std::same_as<bool>;
};

} // namespace lcf::win

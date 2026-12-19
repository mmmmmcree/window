#pragma once

#include <window/config/macros.h>
#include <window/declarations/enums.h>

#include <concepts>
#include <functional>

LCF_WINDOW_EXPORT
namespace lcf::win {

struct Event;
struct ResizeEvent;

template <typename Wakeable>
concept wakeable_c = requires(Wakeable & wakeable) {
    { wakeable.wake() } noexcept -> std::same_as<void>;
};

template <typename Handler>
concept live_resize_handler_c = requires(Handler & handler, WindowId window_id, const ResizeEvent & event) {
    { std::invoke(handler, window_id, event) } noexcept -> std::same_as<void>;
};

template <typename Source>
concept event_source_c = requires(Source & source, const Source & const_source, Event & out) {
    { source.tryPopEvent(out) } noexcept -> std::same_as<bool>;
    { const_source.hasPendingEvents() } noexcept -> std::same_as<bool>;
};

} // namespace lcf::win

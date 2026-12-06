#pragma once

#include <window/config/macros.h>
#include <window/declarations/structs.h>

#include <concepts>

LCF_WINDOW_EXPORT
namespace lcf::win {

struct ResizeEvent;

// Concept for any user-provided wake target notified when OS events arrive (matches lcf::log / lcf::async).
template <typename Wakeable>
concept wakeable_c = requires(Wakeable & wakeable) {
    { wakeable.wake() } noexcept -> std::same_as<void>;
};

// Concept for an optional synchronous observer invoked during OS modal live-resize (e.g. Win32 WM_SIZE).
template <typename Observer>
concept live_resize_observer_c = requires(Observer & observer, WindowId window_id, const ResizeEvent & event) {
    { observer.onLiveResize(window_id, event) } noexcept -> std::same_as<void>;
};

} // namespace lcf::win

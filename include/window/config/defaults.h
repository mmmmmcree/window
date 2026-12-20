#pragma once

#include <window/config/macros.h>
#include <window/declarations/enums.h>
#include <window/declarations/structs.h>

#include <cstddef>
#include <string_view>

LCF_WINDOW_EXPORT
namespace lcf::win::config {

inline constexpr std::size_t k_default_max_windows = 8;
inline constexpr std::size_t k_default_event_queue_capacity = 1024;
inline constexpr EOverflowPolicy k_default_overflow_policy = EOverflowPolicy::DropOldest;
inline constexpr EDisplayFlags k_default_display_flags = EDisplayFlags::None;

inline constexpr LogicalSize k_default_window_logical_size {1280u, 720u};
inline constexpr EWindowFlags k_default_window_flags = EWindowFlags::Resizable | EWindowFlags::HighDpi;
inline constexpr EWindowMode k_default_window_mode = EWindowMode::Windowed;
inline constexpr ECursorMode k_default_cursor_mode = ECursorMode::Normal;
inline constexpr std::string_view k_default_app_id = "lcf.window";

inline constexpr PixelSize k_fallback_monitor_pixel_size {1920u, 1080u};

} // namespace lcf::win::config

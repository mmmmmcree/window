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
inline constexpr OverflowPolicy k_default_overflow_policy = OverflowPolicy::eDropOldest;
inline constexpr DisplayFlags k_default_display_flags = DisplayFlags::eNone;

inline constexpr LogicalSize k_default_window_logical_size {1280u, 720u};
inline constexpr WindowFlags k_default_window_flags = WindowFlags::eResizable | WindowFlags::eHighDpi;
inline constexpr WindowMode k_default_window_mode = WindowMode::eWindowed;
inline constexpr CursorMode k_default_cursor_mode = CursorMode::eNormal;
inline constexpr std::string_view k_default_app_id = "lcf.window";

inline constexpr PixelSize k_fallback_monitor_pixel_size {1920u, 1080u};

} // namespace lcf::win::config

module;

#include <window/window.h>

export module lcf.window;

export namespace lcf::win {

using lcf::win::version;

namespace config {
using lcf::win::config::k_default_max_windows;
using lcf::win::config::k_default_event_queue_capacity;
using lcf::win::config::k_default_overflow_policy;
using lcf::win::config::k_default_coalesce_mouse_moves;
using lcf::win::config::k_default_coalesce_resizes;
using lcf::win::config::k_default_window_logical_size;
using lcf::win::config::k_default_window_flags;
using lcf::win::config::k_default_cursor_mode;
using lcf::win::config::k_default_app_id;
using lcf::win::config::k_fallback_display_pixel_size;
} // namespace config

// Error handling
using lcf::win::errc;
using lcf::win::error_category;
using lcf::win::make_error_code;

// Bitmask enum utilities
using lcf::win::is_enum_flags_v;
using lcf::win::enum_flags_c;
using lcf::win::operator|;
using lcf::win::operator&;
using lcf::win::operator^;
using lcf::win::operator~;
using lcf::win::operator|=;
using lcf::win::operator&=;
using lcf::win::operator^=;
using lcf::win::has_flags;
using lcf::win::has_any_flag;

// Enumerations
using lcf::win::BackendKind;
using lcf::win::WindowId;
using lcf::win::is_valid;
using lcf::win::WindowFlags;
using lcf::win::WindowMode;
using lcf::win::CursorMode;
using lcf::win::StepStatus;
using lcf::win::OverflowPolicy;
using lcf::win::KeyCode;
using lcf::win::KeyModFlags;
using lcf::win::MouseButton;
using lcf::win::MouseButtonFlags;
using lcf::win::to_mouse_button_flag;
using lcf::win::ScrollMode;

// Core value structs
using lcf::win::StorageRequirements;
using lcf::win::operator+;
using lcf::win::StepReport;
using lcf::win::PixelSize;
using lcf::win::LogicalSize;
using lcf::win::Position;
using lcf::win::ContentScale;
using lcf::win::DisplayInfo;
using lcf::win::WindowStateSnapshot;

// Concepts & type-erased non-owning refs
using lcf::win::event_type_c;
using lcf::win::wakeable_c;
using lcf::win::live_resize_observer_c;
using lcf::win::event_source_c;
using lcf::win::AnyWakeableRef;
using lcf::win::AnyLiveResizeObserverRef;

// Native WSI handles
namespace win32 {
using lcf::win::win32::WindowHandle;
} // namespace win32

namespace xcb {
using lcf::win::xcb::WindowHandle;
} // namespace xcb

namespace xlib {
using lcf::win::xlib::WindowHandle;
} // namespace xlib

namespace wayland {
using lcf::win::wayland::WindowHandle;
} // namespace wayland

namespace metal {
using lcf::win::metal::WindowHandle;
} // namespace metal

using lcf::win::WindowHandle;

// Events
using lcf::win::CloseRequestedEvent;
using lcf::win::ResizeEvent;
using lcf::win::MoveEvent;
using lcf::win::DpiChangedEvent;
using lcf::win::FocusGainedEvent;
using lcf::win::FocusLostEvent;
using lcf::win::MinimizedEvent;
using lcf::win::MaximizedEvent;
using lcf::win::RestoredEvent;
using lcf::win::KeyPressedEvent;
using lcf::win::KeyRepeatEvent;
using lcf::win::KeyReleasedEvent;
using lcf::win::PointerMoveEvent;
using lcf::win::RawMouseDeltaEvent;
using lcf::win::MouseButtonPressedEvent;
using lcf::win::MouseButtonReleasedEvent;
using lcf::win::MouseScrollEvent;
using lcf::win::PointerEnterEvent;
using lcf::win::PointerLeaveEvent;
using lcf::win::CursorModeChangedEvent;
using lcf::win::EventPayload;
using lcf::win::Event;
using lcf::win::TimedEvent;

// Options & primary types
namespace platform {
using lcf::win::platform::DisplayOptions;
using lcf::win::platform::WindowOptions;
} // namespace platform

using lcf::win::DisplayOptions;
using lcf::win::WindowCreateInfo;
using lcf::win::EventDrainView;
using lcf::win::Window;
using lcf::win::BasicDisplay;
using lcf::win::Display;
using lcf::win::TimedDisplay;

} // namespace lcf::win

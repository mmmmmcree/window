module;

#include <window/Display.h>
#include <window/error.h>
#include <window/utils/handle.h>
#include <window/utils/storage.h>

export module lcf.window;

export namespace lcf::win {

namespace config {
using lcf::win::config::k_default_max_windows;
using lcf::win::config::k_default_event_queue_capacity;
using lcf::win::config::k_default_overflow_policy;
using lcf::win::config::k_default_display_flags;
using lcf::win::config::k_default_window_logical_size;
using lcf::win::config::k_default_window_flags;
using lcf::win::config::k_default_window_mode;
using lcf::win::config::k_default_cursor_mode;
using lcf::win::config::k_default_app_id;
using lcf::win::config::k_fallback_monitor_pixel_size;
} // namespace config

// Error handling
using lcf::win::errc;
using lcf::win::error_category;
using lcf::win::make_error_code;

// Public enum flag ADL operators
using lcf::win::win_enum_flags_c;
using lcf::win::operator|;
using lcf::win::operator&;
using lcf::win::operator^;
using lcf::win::operator~;
using lcf::win::operator|=;
using lcf::win::operator&=;
using lcf::win::operator^=;

// Enumerations
using lcf::win::EBackendKind;
using lcf::win::WindowId;
using lcf::win::is_valid;
using lcf::win::EDisplayFlags;
using lcf::win::EWindowFlags;
using lcf::win::EWindowMode;
using lcf::win::ECursorMode;
using lcf::win::EOverflowPolicy;
using lcf::win::EKeyCode;
using lcf::win::EKeyModifierFlags;
using lcf::win::EMouseButton;
using lcf::win::EMouseButtonFlags;
using lcf::win::to_mouse_button_flag;
using lcf::win::EScrollMode;

// Value structs
using lcf::win::StorageRequirements;
using lcf::win::PixelSize;
using lcf::win::LogicalSize;
using lcf::win::Position;
using lcf::win::ContentScale;
using lcf::win::MonitorInfo;
using lcf::win::WindowStateSnapshot;

// Concepts
using lcf::win::wakeable_c;
using lcf::win::live_resize_handler_c;
using lcf::win::event_source_c;

// Utilities
namespace utils {
using lcf::win::utils::is_enum_flags_v;
using lcf::win::utils::enum_flags_c;
using lcf::win::utils::bit_or;
using lcf::win::utils::bit_and;
using lcf::win::utils::bit_xor;
using lcf::win::utils::bit_not;
using lcf::win::utils::has_flags;
using lcf::win::utils::has_any_flags;

namespace operators {
using lcf::win::utils::operators::operator|;
using lcf::win::utils::operators::operator&;
using lcf::win::utils::operators::operator^;
using lcf::win::utils::operators::operator~;
using lcf::win::utils::operators::operator|=;
using lcf::win::utils::operators::operator&=;
using lcf::win::utils::operators::operator^=;
} // namespace operators

using lcf::win::utils::storage_requirements_of;

using lcf::win::utils::adopt_handle_t;
using lcf::win::utils::retain_handle_t;
using lcf::win::utils::adopt_handle;
using lcf::win::utils::retain_handle;
using lcf::win::utils::handle_c;
using lcf::win::utils::handle_traits;
using lcf::win::utils::handle_traits_c;
using lcf::win::utils::unique_handle_traits_c;
using lcf::win::utils::shared_handle_traits;
using lcf::win::utils::shared_handle_traits_c;
using lcf::win::utils::BorrowedHandle;
using lcf::win::utils::UniqueHandle;
using lcf::win::utils::SharedHandle;
using lcf::win::utils::is_borrowed_handle_v;
using lcf::win::utils::is_unique_handle_v;
using lcf::win::utils::is_shared_handle_v;
using lcf::win::utils::handle_wrapper_c;
using lcf::win::utils::owning_handle_wrapper_c;
using lcf::win::utils::operator==;
using lcf::win::utils::operator<=>;
using lcf::win::utils::OutHandleProxy;
using lcf::win::utils::adopt_out_t;
using lcf::win::utils::adopt_out;

using lcf::win::utils::AnyWakeableRef;
using lcf::win::utils::EventDrainView;
} // namespace utils

// Events
using lcf::win::CloseRequestedEvent;
using lcf::win::ResizeEvent;
using lcf::win::MoveEvent;
using lcf::win::DpiChangedEvent;
using lcf::win::FocusGainedEvent;
using lcf::win::FocusLostEvent;
using lcf::win::WindowModeChangedEvent;
using lcf::win::KeyPressedEvent;
using lcf::win::KeyRepeatEvent;
using lcf::win::KeyReleasedEvent;
using lcf::win::TextInputEvent;
using lcf::win::CursorMoveEvent;
using lcf::win::RawMouseDeltaEvent;
using lcf::win::MouseButtonPressedEvent;
using lcf::win::MouseButtonReleasedEvent;
using lcf::win::MouseScrollEvent;
using lcf::win::CursorEnterEvent;
using lcf::win::CursorLeaveEvent;
using lcf::win::CursorModeChangedEvent;
using lcf::win::EventPayload;
using lcf::win::Event;

// Options & primary types
namespace platform {
using lcf::win::platform::DisplayOptions;
using lcf::win::platform::WindowOptions;
#if defined(__linux__)
using lcf::win::platform::XcbWindowHandle;
using lcf::win::platform::WaylandWindowHandle;
#endif
using lcf::win::platform::WindowHandle;
using lcf::win::platform::is_valid;
} // namespace platform

using lcf::win::DisplayOptions;
using lcf::win::WindowOptions;
using lcf::win::Window;
using lcf::win::Display;
using lcf::win::make_display;

} // namespace lcf::win

#pragma once

#include <window/config/macros.h>
#include <window/declarations/enums.h>
#include <window/declarations/structs.h>

#include <chrono>
#include <cstdint>
#include <utility>
#include <variant>

LCF_WINDOW_EXPORT
namespace lcf::win {

struct CloseRequestedEvent {};

struct ResizeEvent
{
    PixelSize m_pixel_size {};
    LogicalSize m_logical_size {};
    std::uint64_t m_epoch = 0;
};

struct MoveEvent { Position m_position {}; };

struct DpiChangedEvent
{
    ContentScale m_scale {};
    PixelSize m_pixel_size {};
    LogicalSize m_logical_size {};
};

struct FocusEvent { bool m_focused = false; };
struct MinimizeEvent { bool m_minimized = false; };
struct MaximizeEvent { bool m_maximized = false; };

struct KeyEvent
{
    KeyCode m_key = KeyCode::eUnknown;
    std::uint32_t m_native_scancode = 0;
    KeyModFlags m_mods = KeyModFlags::eNone;
    bool m_pressed = false;
    bool m_repeat = false;
};

struct MouseMoveEvent
{
    float m_x = 0.0f;
    float m_y = 0.0f;
    float m_delta_x = 0.0f; // Raw unaccelerated counts when m_is_relative is true.
    float m_delta_y = 0.0f;
    MouseButtonFlags m_buttons = MouseButtonFlags::eNone;
    bool m_is_relative = false;
};

struct MouseButtonEvent
{
    MouseButton m_button = MouseButton::eLeft;
    float m_x = 0.0f;
    float m_y = 0.0f;
    KeyModFlags m_mods = KeyModFlags::eNone;
    MouseButtonFlags m_buttons = MouseButtonFlags::eNone;
    bool m_pressed = false;
};

struct MouseScrollEvent
{
    float m_delta_x = 0.0f; // +X = right, +Y = up/forward.
    float m_delta_y = 0.0f;
    ScrollMode m_mode = ScrollMode::eLines;
    KeyModFlags m_mods = KeyModFlags::eNone;
};

struct MouseEnterLeaveEvent { bool m_entered = false; };
struct CursorModeChangedEvent { CursorMode m_mode = CursorMode::eNormal; };

using EventPayload = std::variant<
    CloseRequestedEvent,
    ResizeEvent,
    MoveEvent,
    DpiChangedEvent,
    FocusEvent,
    MinimizeEvent,
    MaximizeEvent,
    KeyEvent,
    MouseMoveEvent,
    MouseButtonEvent,
    MouseScrollEvent,
    MouseEnterLeaveEvent,
    CursorModeChangedEvent>;

struct Event
{
    using clock_t = std::chrono::steady_clock;

    WindowId m_window_id {};
    clock_t::time_point m_timestamp {};
    EventPayload m_payload {};

    template <typename Payload>
    constexpr bool is() const noexcept { return std::holds_alternative<Payload>(m_payload); }
    template <typename Payload>
    constexpr const Payload * getIf() const noexcept { return std::get_if<Payload>(&m_payload); }
    template <typename Visitor>
    constexpr decltype(auto) visit(Visitor && visitor) const { return std::visit(std::forward<Visitor>(visitor), m_payload); }
};

} // namespace lcf::win

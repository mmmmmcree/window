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
    constexpr PixelSize getPixelSize() const noexcept { return m_pixel_size; }
    constexpr LogicalSize getLogicalSize() const noexcept { return m_logical_size; }
    constexpr std::uint64_t getEpoch() const noexcept { return m_epoch; }

    PixelSize m_pixel_size {};
    LogicalSize m_logical_size {};
    std::uint64_t m_epoch = 0;
};

struct MoveEvent
{
    constexpr Position getPosition() const noexcept { return m_position; }

    Position m_position {};
};

struct DpiChangedEvent
{
    constexpr ContentScale getScale() const noexcept { return m_scale; }
    constexpr PixelSize getPixelSize() const noexcept { return m_pixel_size; }
    constexpr LogicalSize getLogicalSize() const noexcept { return m_logical_size; }

    ContentScale m_scale {};
    PixelSize m_pixel_size {};
    LogicalSize m_logical_size {};
};

struct FocusEvent
{
    constexpr bool isFocused() const noexcept { return m_focused; }

    bool m_focused = false;
};

struct MinimizeEvent
{
    constexpr bool isMinimized() const noexcept { return m_minimized; }

    bool m_minimized = false;
};

struct MaximizeEvent
{
    constexpr bool isMaximized() const noexcept { return m_maximized; }

    bool m_maximized = false;
};

struct KeyEvent
{
    constexpr KeyCode getKey() const noexcept { return m_key; }
    constexpr std::uint32_t getNativeScancode() const noexcept { return m_native_scancode; }
    constexpr KeyModFlags getMods() const noexcept { return m_mods; }
    constexpr bool isPressed() const noexcept { return m_pressed; }
    constexpr bool isRepeat() const noexcept { return m_repeat; }

    KeyCode m_key = KeyCode::eUnknown;
    std::uint32_t m_native_scancode = 0;
    KeyModFlags m_mods = KeyModFlags::eNone;
    bool m_pressed = false;
    bool m_repeat = false;
};

struct MouseMoveEvent
{
    constexpr float getX() const noexcept { return m_x; }
    constexpr float getY() const noexcept { return m_y; }
    constexpr float getDeltaX() const noexcept { return m_delta_x; }
    constexpr float getDeltaY() const noexcept { return m_delta_y; }
    constexpr MouseButtonFlags getButtons() const noexcept { return m_buttons; }
    constexpr bool isRelative() const noexcept { return m_is_relative; }

    float m_x = 0.0f;
    float m_y = 0.0f;
    float m_delta_x = 0.0f; // Raw unaccelerated counts when m_is_relative is true.
    float m_delta_y = 0.0f;
    MouseButtonFlags m_buttons = MouseButtonFlags::eNone;
    bool m_is_relative = false;
};

struct MouseButtonEvent
{
    constexpr MouseButton getButton() const noexcept { return m_button; }
    constexpr float getX() const noexcept { return m_x; }
    constexpr float getY() const noexcept { return m_y; }
    constexpr KeyModFlags getMods() const noexcept { return m_mods; }
    constexpr MouseButtonFlags getButtons() const noexcept { return m_buttons; }
    constexpr bool isPressed() const noexcept { return m_pressed; }

    MouseButton m_button = MouseButton::eLeft;
    float m_x = 0.0f;
    float m_y = 0.0f;
    KeyModFlags m_mods = KeyModFlags::eNone;
    MouseButtonFlags m_buttons = MouseButtonFlags::eNone;
    bool m_pressed = false;
};

struct MouseScrollEvent
{
    constexpr float getDeltaX() const noexcept { return m_delta_x; }
    constexpr float getDeltaY() const noexcept { return m_delta_y; }
    constexpr ScrollMode getMode() const noexcept { return m_mode; }
    constexpr KeyModFlags getMods() const noexcept { return m_mods; }

    float m_delta_x = 0.0f; // +X = right, +Y = up/forward.
    float m_delta_y = 0.0f;
    ScrollMode m_mode = ScrollMode::eLines;
    KeyModFlags m_mods = KeyModFlags::eNone;
};

struct MouseEnterLeaveEvent
{
    constexpr bool isEntered() const noexcept { return m_entered; }

    bool m_entered = false;
};

struct CursorModeChangedEvent
{
    constexpr CursorMode getMode() const noexcept { return m_mode; }

    CursorMode m_mode = CursorMode::eNormal;
};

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

    constexpr WindowId getWindowId() const noexcept { return m_window_id; }
    constexpr clock_t::time_point getTimestamp() const noexcept { return m_timestamp; }
    constexpr const EventPayload & getPayload() const noexcept { return m_payload; }
    template <typename Payload>
    constexpr bool is() const noexcept { return std::holds_alternative<Payload>(m_payload); }
    template <typename Payload>
    constexpr const Payload * getIf() const noexcept { return std::get_if<Payload>(&m_payload); }
    template <typename Visitor>
    constexpr decltype(auto) visit(Visitor && visitor) const { return std::visit(std::forward<Visitor>(visitor), m_payload); }

    WindowId m_window_id = WindowId::eInvalid;
    clock_t::time_point m_timestamp {};
    EventPayload m_payload {};
};

} // namespace lcf::win

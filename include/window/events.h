#pragma once

#include <window/config/macros.h>
#include <window/declarations/enums.h>
#include <window/declarations/structs.h>

#include <array>
#include <cstdint>
#include <string_view>
#include <variant>

LCF_WINDOW_EXPORT
namespace lcf::win {

struct CloseRequestedEvent { constexpr bool operator==(const CloseRequestedEvent &) const noexcept = default; };
struct FocusGainedEvent { constexpr bool operator==(const FocusGainedEvent &) const noexcept = default; };
struct FocusLostEvent { constexpr bool operator==(const FocusLostEvent &) const noexcept = default; };
struct CursorEnterEvent { constexpr bool operator==(const CursorEnterEvent &) const noexcept = default; };
struct CursorLeaveEvent { constexpr bool operator==(const CursorLeaveEvent &) const noexcept = default; };

struct ResizeEvent
{
    constexpr PixelSize getPixelSize() const noexcept { return m_pixel_size; }
    constexpr LogicalSize getLogicalSize() const noexcept { return m_logical_size; }
    constexpr std::uint64_t getResizeEpoch() const noexcept { return m_resize_epoch; }
    constexpr bool operator==(const ResizeEvent &) const noexcept = default;

    PixelSize m_pixel_size {};
    LogicalSize m_logical_size {};
    std::uint64_t m_resize_epoch = 0;
};

struct MoveEvent
{
    constexpr Position getPosition() const noexcept { return m_position; }
    constexpr bool operator==(const MoveEvent &) const noexcept = default;

    Position m_position {};
};

struct DpiChangedEvent
{
    constexpr ContentScale getContentScale() const noexcept { return m_scale; }
    constexpr PixelSize getPixelSize() const noexcept { return m_pixel_size; }
    constexpr LogicalSize getLogicalSize() const noexcept { return m_logical_size; }
    constexpr bool operator==(const DpiChangedEvent &) const noexcept = default;

    ContentScale m_scale {};
    PixelSize m_pixel_size {};
    LogicalSize m_logical_size {};
};

struct KeyPressedEvent
{
    constexpr EKeyCode getKey() const noexcept { return m_key; }
    constexpr std::uint32_t getNativeScancode() const noexcept { return m_native_scancode; }
    constexpr EKeyModifierFlags getModifiers() const noexcept { return m_modifiers; }
    constexpr bool operator==(const KeyPressedEvent &) const noexcept = default;

    std::uint32_t m_native_scancode = 0;
    EKeyCode m_key = EKeyCode::Unknown;
    EKeyModifierFlags m_modifiers = EKeyModifierFlags::None;
};

struct KeyRepeatEvent
{
    constexpr EKeyCode getKey() const noexcept { return m_key; }
    constexpr std::uint32_t getNativeScancode() const noexcept { return m_native_scancode; }
    constexpr EKeyModifierFlags getModifiers() const noexcept { return m_modifiers; }
    constexpr bool operator==(const KeyRepeatEvent &) const noexcept = default;

    std::uint32_t m_native_scancode = 0;
    EKeyCode m_key = EKeyCode::Unknown;
    EKeyModifierFlags m_modifiers = EKeyModifierFlags::None;
};

struct KeyReleasedEvent
{
    constexpr EKeyCode getKey() const noexcept { return m_key; }
    constexpr std::uint32_t getNativeScancode() const noexcept { return m_native_scancode; }
    constexpr EKeyModifierFlags getModifiers() const noexcept { return m_modifiers; }
    constexpr bool operator==(const KeyReleasedEvent &) const noexcept = default;

    std::uint32_t m_native_scancode = 0;
    EKeyCode m_key = EKeyCode::Unknown;
    EKeyModifierFlags m_modifiers = EKeyModifierFlags::None;
};

struct TextInputEvent
{
    constexpr std::string_view getText() const noexcept { return {m_utf8.data(), m_length}; }
    constexpr std::uint8_t getLength() const noexcept { return m_length; }
    constexpr bool operator==(const TextInputEvent & other) const noexcept { return this->getText() == other.getText(); }

    std::array<char, 23> m_utf8 {};
    std::uint8_t m_length = 0;
};

struct CursorMoveEvent
{
    constexpr float getX() const noexcept { return m_x; }
    constexpr float getY() const noexcept { return m_y; }
    constexpr float getDeltaX() const noexcept { return m_delta_x; }
    constexpr float getDeltaY() const noexcept { return m_delta_y; }
    constexpr EMouseButtonFlags getButtons() const noexcept { return m_buttons; }
    constexpr bool operator==(const CursorMoveEvent &) const noexcept = default;

    float m_x = 0.0f;
    float m_y = 0.0f;
    float m_delta_x = 0.0f;
    float m_delta_y = 0.0f;
    EMouseButtonFlags m_buttons = EMouseButtonFlags::None;
};

// Unaccelerated hardware relative motion emitted in ECursorMode::Locked (e.g. Win32 Raw Input).
struct RawMouseDeltaEvent
{
    constexpr float getDeltaX() const noexcept { return m_delta_x; }
    constexpr float getDeltaY() const noexcept { return m_delta_y; }
    constexpr EMouseButtonFlags getButtons() const noexcept { return m_buttons; }
    constexpr bool operator==(const RawMouseDeltaEvent &) const noexcept = default;

    float m_delta_x = 0.0f;
    float m_delta_y = 0.0f;
    EMouseButtonFlags m_buttons = EMouseButtonFlags::None;
};

struct MouseButtonPressedEvent
{
    constexpr EMouseButton getButton() const noexcept { return m_button; }
    constexpr float getX() const noexcept { return m_x; }
    constexpr float getY() const noexcept { return m_y; }
    constexpr EKeyModifierFlags getModifiers() const noexcept { return m_modifiers; }
    constexpr EMouseButtonFlags getButtons() const noexcept { return m_buttons; }
    constexpr bool operator==(const MouseButtonPressedEvent &) const noexcept = default;

    float m_x = 0.0f;
    float m_y = 0.0f;
    EKeyModifierFlags m_modifiers = EKeyModifierFlags::None;
    EMouseButton m_button = EMouseButton::Left;
    EMouseButtonFlags m_buttons = EMouseButtonFlags::None;
};

struct MouseButtonReleasedEvent
{
    constexpr EMouseButton getButton() const noexcept { return m_button; }
    constexpr float getX() const noexcept { return m_x; }
    constexpr float getY() const noexcept { return m_y; }
    constexpr EKeyModifierFlags getModifiers() const noexcept { return m_modifiers; }
    constexpr EMouseButtonFlags getButtons() const noexcept { return m_buttons; }
    constexpr bool operator==(const MouseButtonReleasedEvent &) const noexcept = default;

    float m_x = 0.0f;
    float m_y = 0.0f;
    EKeyModifierFlags m_modifiers = EKeyModifierFlags::None;
    EMouseButton m_button = EMouseButton::Left;
    EMouseButtonFlags m_buttons = EMouseButtonFlags::None;
};

struct MouseScrollEvent
{
    constexpr float getDeltaX() const noexcept { return m_delta_x; }
    constexpr float getDeltaY() const noexcept { return m_delta_y; }
    constexpr EScrollMode getMode() const noexcept { return m_mode; }
    constexpr EKeyModifierFlags getModifiers() const noexcept { return m_modifiers; }
    constexpr bool operator==(const MouseScrollEvent &) const noexcept = default;

    float m_delta_x = 0.0f; // +X = right, +Y = up/forward.
    float m_delta_y = 0.0f;
    EKeyModifierFlags m_modifiers = EKeyModifierFlags::None;
    EScrollMode m_mode = EScrollMode::Lines;
};

struct WindowModeChangedEvent
{
    constexpr EWindowMode getMode() const noexcept { return m_mode; }
    constexpr bool operator==(const WindowModeChangedEvent &) const noexcept = default;

    EWindowMode m_mode = EWindowMode::Windowed;
};

struct CursorModeChangedEvent
{
    constexpr ECursorMode getMode() const noexcept { return m_mode; }
    constexpr bool operator==(const CursorModeChangedEvent &) const noexcept = default;

    ECursorMode m_mode = ECursorMode::Normal;
};

using EventPayload = std::variant<
    CloseRequestedEvent,
    ResizeEvent,
    MoveEvent,
    DpiChangedEvent,
    FocusGainedEvent,
    FocusLostEvent,
    WindowModeChangedEvent,
    KeyPressedEvent,
    KeyRepeatEvent,
    KeyReleasedEvent,
    TextInputEvent,
    CursorMoveEvent,
    RawMouseDeltaEvent,
    MouseButtonPressedEvent,
    MouseButtonReleasedEvent,
    MouseScrollEvent,
    CursorEnterEvent,
    CursorLeaveEvent,
    CursorModeChangedEvent>;

struct Event
{
    constexpr WindowId getWindowId() const noexcept { return m_window_id; }
    constexpr const EventPayload & getPayload() const noexcept { return m_payload; }
    constexpr bool operator==(const Event &) const noexcept = default;

    WindowId m_window_id = WindowId::Invalid;
    EventPayload m_payload {};
};

} // namespace lcf::win

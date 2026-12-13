#pragma once

#include <window/config/macros.h>
#include <window/declarations/enums.h>
#include <window/declarations/structs.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <string_view>
#include <variant>

LCF_WINDOW_EXPORT
namespace lcf::win {

struct CloseRequestedEvent { constexpr bool operator==(const CloseRequestedEvent &) const noexcept = default; };
struct FocusGainedEvent { constexpr bool operator==(const FocusGainedEvent &) const noexcept = default; };
struct FocusLostEvent { constexpr bool operator==(const FocusLostEvent &) const noexcept = default; };
struct MinimizedEvent { constexpr bool operator==(const MinimizedEvent &) const noexcept = default; };
struct MaximizedEvent { constexpr bool operator==(const MaximizedEvent &) const noexcept = default; };
struct RestoredEvent { constexpr bool operator==(const RestoredEvent &) const noexcept = default; };
struct PointerEnterEvent { constexpr bool operator==(const PointerEnterEvent &) const noexcept = default; };
struct PointerLeaveEvent { constexpr bool operator==(const PointerLeaveEvent &) const noexcept = default; };

struct ResizeEvent
{
    constexpr PixelSize getPixelSize() const noexcept { return m_pixel_size; }
    constexpr LogicalSize getLogicalSize() const noexcept { return m_logical_size; }
    constexpr std::uint64_t getEpoch() const noexcept { return m_epoch; }
    constexpr bool operator==(const ResizeEvent &) const noexcept = default;

    PixelSize m_pixel_size {};
    LogicalSize m_logical_size {};
    std::uint64_t m_epoch = 0;
};

struct MoveEvent
{
    constexpr Position getPosition() const noexcept { return m_position; }
    constexpr bool operator==(const MoveEvent &) const noexcept = default;

    Position m_position {};
};

struct DpiChangedEvent
{
    constexpr ContentScale getScale() const noexcept { return m_scale; }
    constexpr PixelSize getPixelSize() const noexcept { return m_pixel_size; }
    constexpr LogicalSize getLogicalSize() const noexcept { return m_logical_size; }
    constexpr bool operator==(const DpiChangedEvent &) const noexcept = default;

    ContentScale m_scale {};
    PixelSize m_pixel_size {};
    LogicalSize m_logical_size {};
};

struct KeyPressedEvent
{
    constexpr KeyCode getKey() const noexcept { return m_key; }
    constexpr std::uint32_t getNativeScancode() const noexcept { return m_native_scancode; }
    constexpr KeyModFlags getMods() const noexcept { return m_mods; }
    constexpr bool operator==(const KeyPressedEvent &) const noexcept = default;

    std::uint32_t m_native_scancode = 0;
    KeyCode m_key = KeyCode::eUnknown;
    KeyModFlags m_mods = KeyModFlags::eNone;
};

struct KeyRepeatEvent
{
    constexpr KeyCode getKey() const noexcept { return m_key; }
    constexpr std::uint32_t getNativeScancode() const noexcept { return m_native_scancode; }
    constexpr KeyModFlags getMods() const noexcept { return m_mods; }
    constexpr bool operator==(const KeyRepeatEvent &) const noexcept = default;

    std::uint32_t m_native_scancode = 0;
    KeyCode m_key = KeyCode::eUnknown;
    KeyModFlags m_mods = KeyModFlags::eNone;
};

struct KeyReleasedEvent
{
    constexpr KeyCode getKey() const noexcept { return m_key; }
    constexpr std::uint32_t getNativeScancode() const noexcept { return m_native_scancode; }
    constexpr KeyModFlags getMods() const noexcept { return m_mods; }
    constexpr bool operator==(const KeyReleasedEvent &) const noexcept = default;

    std::uint32_t m_native_scancode = 0;
    KeyCode m_key = KeyCode::eUnknown;
    KeyModFlags m_mods = KeyModFlags::eNone;
};

struct TextInputEvent
{
    constexpr std::string_view getText() const noexcept { return {m_utf8.data(), m_length}; }
    constexpr std::uint8_t getLength() const noexcept { return m_length; }
    constexpr bool operator==(const TextInputEvent & other) const noexcept { return this->getText() == other.getText(); }

    std::array<char, 23> m_utf8 {};
    std::uint8_t m_length = 0;
};

struct PointerMoveEvent
{
    constexpr float getX() const noexcept { return m_x; }
    constexpr float getY() const noexcept { return m_y; }
    constexpr float getDeltaX() const noexcept { return m_delta_x; }
    constexpr float getDeltaY() const noexcept { return m_delta_y; }
    constexpr MouseButtonFlags getButtons() const noexcept { return m_buttons; }
    constexpr bool operator==(const PointerMoveEvent &) const noexcept = default;

    float m_x = 0.0f;
    float m_y = 0.0f;
    float m_delta_x = 0.0f;
    float m_delta_y = 0.0f;
    MouseButtonFlags m_buttons = MouseButtonFlags::eNone;
};

// Unaccelerated hardware relative motion emitted in CursorMode::eLocked (e.g. Win32 Raw Input).
struct RawMouseDeltaEvent
{
    constexpr float getDeltaX() const noexcept { return m_delta_x; }
    constexpr float getDeltaY() const noexcept { return m_delta_y; }
    constexpr MouseButtonFlags getButtons() const noexcept { return m_buttons; }
    constexpr bool operator==(const RawMouseDeltaEvent &) const noexcept = default;

    float m_delta_x = 0.0f;
    float m_delta_y = 0.0f;
    MouseButtonFlags m_buttons = MouseButtonFlags::eNone;
};

struct MouseButtonPressedEvent
{
    constexpr MouseButton getButton() const noexcept { return m_button; }
    constexpr float getX() const noexcept { return m_x; }
    constexpr float getY() const noexcept { return m_y; }
    constexpr KeyModFlags getMods() const noexcept { return m_mods; }
    constexpr MouseButtonFlags getButtons() const noexcept { return m_buttons; }
    constexpr bool operator==(const MouseButtonPressedEvent &) const noexcept = default;

    float m_x = 0.0f;
    float m_y = 0.0f;
    KeyModFlags m_mods = KeyModFlags::eNone;
    MouseButton m_button = MouseButton::eLeft;
    MouseButtonFlags m_buttons = MouseButtonFlags::eNone;
};

struct MouseButtonReleasedEvent
{
    constexpr MouseButton getButton() const noexcept { return m_button; }
    constexpr float getX() const noexcept { return m_x; }
    constexpr float getY() const noexcept { return m_y; }
    constexpr KeyModFlags getMods() const noexcept { return m_mods; }
    constexpr MouseButtonFlags getButtons() const noexcept { return m_buttons; }
    constexpr bool operator==(const MouseButtonReleasedEvent &) const noexcept = default;

    float m_x = 0.0f;
    float m_y = 0.0f;
    KeyModFlags m_mods = KeyModFlags::eNone;
    MouseButton m_button = MouseButton::eLeft;
    MouseButtonFlags m_buttons = MouseButtonFlags::eNone;
};

struct MouseScrollEvent
{
    constexpr float getDeltaX() const noexcept { return m_delta_x; }
    constexpr float getDeltaY() const noexcept { return m_delta_y; }
    constexpr ScrollMode getMode() const noexcept { return m_mode; }
    constexpr KeyModFlags getMods() const noexcept { return m_mods; }
    constexpr bool operator==(const MouseScrollEvent &) const noexcept = default;

    float m_delta_x = 0.0f; // +X = right, +Y = up/forward.
    float m_delta_y = 0.0f;
    KeyModFlags m_mods = KeyModFlags::eNone;
    ScrollMode m_mode = ScrollMode::eLines;
};

struct CursorModeChangedEvent
{
    constexpr CursorMode getMode() const noexcept { return m_mode; }
    constexpr bool operator==(const CursorModeChangedEvent &) const noexcept = default;

    CursorMode m_mode = CursorMode::eNormal;
};

using EventPayload = std::variant<
    CloseRequestedEvent,
    ResizeEvent,
    MoveEvent,
    DpiChangedEvent,
    FocusGainedEvent,
    FocusLostEvent,
    MinimizedEvent,
    MaximizedEvent,
    RestoredEvent,
    KeyPressedEvent,
    KeyRepeatEvent,
    KeyReleasedEvent,
    TextInputEvent,
    PointerMoveEvent,
    RawMouseDeltaEvent,
    MouseButtonPressedEvent,
    MouseButtonReleasedEvent,
    MouseScrollEvent,
    PointerEnterEvent,
    PointerLeaveEvent,
    CursorModeChangedEvent>;

struct Event
{
    constexpr WindowId getWindowId() const noexcept { return m_window_id; }
    constexpr const EventPayload & getPayload() const noexcept { return m_payload; }
    constexpr bool operator==(const Event &) const noexcept = default;

    WindowId m_window_id = WindowId::eInvalid;
    EventPayload m_payload {};
};

struct TimedEvent
{
    using clock_t = std::chrono::steady_clock;

    constexpr const Event & getEvent() const noexcept { return m_event; }
    constexpr WindowId getWindowId() const noexcept { return m_event.getWindowId(); }
    constexpr const EventPayload & getPayload() const noexcept { return m_event.getPayload(); }
    constexpr clock_t::time_point getTimestamp() const noexcept { return m_timestamp; }
    constexpr bool operator==(const TimedEvent &) const noexcept = default;

    Event m_event {};
    clock_t::time_point m_timestamp {};
};

} // namespace lcf::win

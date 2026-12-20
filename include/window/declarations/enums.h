#pragma once

#include <window/config/macros.h>
#include <window/utils/enum_flags.h>

#include <concepts>
#include <cstdint>

LCF_WINDOW_EXPORT
namespace lcf::win {

enum class EBackendKind : std::uint8_t
{
    Unknown = 0,
    Win32,
    Xcb,
    Wayland,
    Cocoa,
};

enum class WindowId : std::uint32_t { Invalid = 0 };

constexpr bool is_valid(WindowId id) noexcept { return id != WindowId::Invalid; }

enum class EDisplayFlags : std::uint8_t
{
    None = 0x0u,
    NoCoalesceCursorMoves = 0x1u << 0,
    NoCoalesceResizes = 0x1u << 1,
};

enum class EWindowFlags : std::uint32_t
{
    None = 0x0u,
    Resizable = 0x1u << 0,
    Borderless = 0x1u << 1,
    Hidden = 0x1u << 2,
    HighDpi = 0x1u << 3,
};

enum class EWindowMode : std::uint8_t
{
    Windowed = 0,
    Minimized,
    Maximized,
    Fullscreen,
};

enum class ECursorMode : std::uint8_t
{
    Normal = 0,
    Hidden,
    Confined,
    Locked, // Hidden + confined + raw relative deltas.
};

enum class EOverflowPolicy : std::uint8_t { DropOldest = 0, DropNewest };

// Physical layout-independent key codes (USB HID Usage Page 0x07 / SDL3 scancode model).
enum class EKeyCode : std::uint16_t
{
    Unknown = 0,
    A, B, C, D, E, F, G, H, I, J, K, L, M,
    N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    Digit0, Digit1, Digit2, Digit3, Digit4,
    Digit5, Digit6, Digit7, Digit8, Digit9,
    F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
    F13, F14, F15, F16, F17, F18, F19, F20, F21, F22, F23, F24,
    Escape, Enter, Tab, Backspace, Space,
    Insert, Delete, Home, End, PageUp, PageDown,
    PrintScreen, Pause,
    Left, Right, Up, Down,
    Minus, Equal, LeftBracket, RightBracket, Backslash,
    Semicolon, Apostrophe, Grave, Comma, Period, Slash,
    CapsLock, ScrollLock, NumLock,
    LeftShift, RightShift, LeftControl, RightControl,
    LeftAlt, RightAlt, LeftSuper, RightSuper, Menu,
    Kp0, Kp1, Kp2, Kp3, Kp4, Kp5, Kp6, Kp7, Kp8, Kp9,
    KpDecimal, KpDivide, KpMultiply, KpSubtract, KpAdd, KpEnter, KpEqual,
};

enum class EKeyModifierFlags : std::uint16_t
{
    None = 0x0u,
    Shift = 0x1u << 0,
    Control = 0x1u << 1,
    Alt = 0x1u << 2,
    Super = 0x1u << 3,
    CapsLock = 0x1u << 4,
    NumLock = 0x1u << 5,
};

enum class EMouseButton : std::uint8_t { Left = 0, Right, Middle, X1, X2 };

enum class EMouseButtonFlags : std::uint8_t
{
    None = 0x0u,
    Left = 0x1u << 0,
    Right = 0x1u << 1,
    Middle = 0x1u << 2,
    X1 = 0x1u << 3,
    X2 = 0x1u << 4,
};

constexpr EMouseButtonFlags to_mouse_button_flag(EMouseButton button) noexcept
{
    switch (button) {
        case EMouseButton::Left: return EMouseButtonFlags::Left;
        case EMouseButton::Right: return EMouseButtonFlags::Right;
        case EMouseButton::Middle: return EMouseButtonFlags::Middle;
        case EMouseButton::X1: return EMouseButtonFlags::X1;
        case EMouseButton::X2: return EMouseButtonFlags::X2;
    }
    return EMouseButtonFlags::None;
}

enum class EScrollMode : std::uint8_t { Lines = 0, Pixels };

template <typename Enum>
concept win_enum_flags_c =
    std::same_as<Enum, EDisplayFlags> or std::same_as<Enum, EWindowFlags>
    or std::same_as<Enum, EKeyModifierFlags> or std::same_as<Enum, EMouseButtonFlags>;

} // namespace lcf::win

LCF_WINDOW_EXPORT
namespace lcf::win::utils {

template <win_enum_flags_c Enum>
inline constexpr bool is_enum_flags_v<Enum> = true;

} // namespace lcf::win::utils

LCF_WINDOW_EXPORT
namespace lcf::win {

template <win_enum_flags_c Enum> constexpr Enum operator|(Enum lhs, Enum rhs) noexcept { return utils::bit_or(lhs, rhs); }
template <win_enum_flags_c Enum> constexpr Enum operator&(Enum lhs, Enum rhs) noexcept { return utils::bit_and(lhs, rhs); }
template <win_enum_flags_c Enum> constexpr Enum operator^(Enum lhs, Enum rhs) noexcept { return utils::bit_xor(lhs, rhs); }
template <win_enum_flags_c Enum> constexpr Enum operator~(Enum value) noexcept { return utils::bit_not(value); }
template <win_enum_flags_c Enum> constexpr Enum & operator|=(Enum & lhs, Enum rhs) noexcept { return lhs = utils::bit_or(lhs, rhs); }
template <win_enum_flags_c Enum> constexpr Enum & operator&=(Enum & lhs, Enum rhs) noexcept { return lhs = utils::bit_and(lhs, rhs); }
template <win_enum_flags_c Enum> constexpr Enum & operator^=(Enum & lhs, Enum rhs) noexcept { return lhs = utils::bit_xor(lhs, rhs); }

} // namespace lcf::win

#pragma once

#include <window/config/macros.h>

#include <cstdint>
#include <type_traits>
#include <utility>

LCF_WINDOW_EXPORT
namespace lcf::win {

template <typename Enum>
inline constexpr bool is_enum_flags_v = false;

template <typename Enum>
concept enum_flags_c = std::is_enum_v<Enum> and is_enum_flags_v<Enum>;

template <enum_flags_c Enum>
constexpr Enum operator|(Enum lhs, Enum rhs) noexcept
{
    return static_cast<Enum>(std::to_underlying(lhs) | std::to_underlying(rhs));
}

template <enum_flags_c Enum>
constexpr Enum operator&(Enum lhs, Enum rhs) noexcept
{
    return static_cast<Enum>(std::to_underlying(lhs) & std::to_underlying(rhs));
}

template <enum_flags_c Enum>
constexpr Enum operator^(Enum lhs, Enum rhs) noexcept
{
    return static_cast<Enum>(std::to_underlying(lhs) ^ std::to_underlying(rhs));
}

template <enum_flags_c Enum>
constexpr Enum operator~(Enum value) noexcept
{
    return static_cast<Enum>(~std::to_underlying(value));
}

template <enum_flags_c Enum>
constexpr Enum & operator|=(Enum & lhs, Enum rhs) noexcept
{
    lhs = lhs | rhs;
    return lhs;
}

template <enum_flags_c Enum>
constexpr Enum & operator&=(Enum & lhs, Enum rhs) noexcept
{
    lhs = lhs & rhs;
    return lhs;
}

template <enum_flags_c Enum>
constexpr Enum & operator^=(Enum & lhs, Enum rhs) noexcept
{
    lhs = lhs ^ rhs;
    return lhs;
}

template <enum_flags_c Enum>
constexpr bool has_flags(Enum value, Enum flags) noexcept
{
    return (std::to_underlying(value) & std::to_underlying(flags)) == std::to_underlying(flags);
}

template <enum_flags_c Enum>
constexpr bool has_any_flag(Enum value, Enum flags) noexcept
{
    return (std::to_underlying(value) & std::to_underlying(flags)) != 0;
}

enum class BackendKind : std::uint8_t
{
    eUnknown = 0,
    eWin32,
    eXcb,
    eXlib,
    eWayland,
    eCocoa,
};

enum class WindowFlags : std::uint32_t
{
    eNone       = 0x0u,
    eResizable  = 0x1u << 0,
    eBorderless = 0x1u << 1,
    eHidden     = 0x1u << 2,
    eFullscreen = 0x1u << 3,
    eMaximized  = 0x1u << 4,
    eMinimized  = 0x1u << 5,
    eHighDpi    = 0x1u << 6,
};

template <>
inline constexpr bool is_enum_flags_v<WindowFlags> = true;

enum class WindowMode : std::uint8_t
{
    eWindowed = 0,
    eBorderlessFullscreen,
};

enum class CursorMode : std::uint8_t
{
    eNormal = 0,   // Visible and unconstrained.
    eHidden,       // Hidden inside client area, unconstrained.
    eConfined,     // Visible and confined to client area.
    eLocked,       // Hidden, confined, and emitting relative raw pointer deltas.
};

enum class StepStatus : std::uint8_t
{
    eIdle = 0,
    eSucceeded,
    eStopped,
    eFailed,
};

enum class OverflowPolicy : std::uint8_t
{
    eDropOldest = 0,
    eDropNewest,
};

// Layout-independent physical key codes modeled after USB HID Usage Page 0x07 / SDL3 scancodes.
enum class KeyCode : std::uint16_t
{
    eUnknown = 0,

    // Letters
    eA, eB, eC, eD, eE, eF, eG, eH, eI, eJ, eK, eL, eM,
    eN, eO, eP, eQ, eR, eS, eT, eU, eV, eW, eX, eY, eZ,

    // Top-row digits
    eDigit0, eDigit1, eDigit2, eDigit3, eDigit4,
    eDigit5, eDigit6, eDigit7, eDigit8, eDigit9,

    // Function keys
    eF1,  eF2,  eF3,  eF4,  eF5,  eF6,  eF7,  eF8,  eF9,  eF10, eF11, eF12,
    eF13, eF14, eF15, eF16, eF17, eF18, eF19, eF20, eF21, eF22, eF23, eF24,

    // Control & editing
    eEscape,
    eEnter,
    eTab,
    eBackspace,
    eSpace,
    eInsert,
    eDelete,
    eHome,
    eEnd,
    ePageUp,
    ePageDown,
    ePrintScreen,
    ePause,

    // Navigation arrows
    eLeft,
    eRight,
    eUp,
    eDown,

    // Punctuation & symbols (US ANSI physical positions)
    eMinus,
    eEqual,
    eLeftBracket,
    eRightBracket,
    eBackslash,
    eSemicolon,
    eApostrophe,
    eGrave,
    eComma,
    ePeriod,
    eSlash,

    // Locks
    eCapsLock,
    eScrollLock,
    eNumLock,

    // Modifiers (left and right explicitly distinguished)
    eLeftShift,
    eRightShift,
    eLeftControl,
    eRightControl,
    eLeftAlt,
    eRightAlt,
    eLeftSuper,
    eRightSuper,
    eMenu,

    // Numpad
    eKp0, eKp1, eKp2, eKp3, eKp4, eKp5, eKp6, eKp7, eKp8, eKp9,
    eKpDecimal,
    eKpDivide,
    eKpMultiply,
    eKpSubtract,
    eKpAdd,
    eKpEnter,
    eKpEqual,
};

enum class KeyModFlags : std::uint16_t
{
    eNone     = 0x0u,
    eShift    = 0x1u << 0,
    eControl  = 0x1u << 1,
    eAlt      = 0x1u << 2,
    eSuper    = 0x1u << 3,
    eCapsLock = 0x1u << 4,
    eNumLock  = 0x1u << 5,
};

template <>
inline constexpr bool is_enum_flags_v<KeyModFlags> = true;

enum class MouseButton : std::uint8_t
{
    eLeft = 0,
    eRight,
    eMiddle,
    eX1,
    eX2,
};

enum class MouseButtonFlags : std::uint8_t
{
    eNone   = 0x0u,
    eLeft   = 0x1u << 0,
    eRight  = 0x1u << 1,
    eMiddle = 0x1u << 2,
    eX1     = 0x1u << 3,
    eX2     = 0x1u << 4,
};

template <>
inline constexpr bool is_enum_flags_v<MouseButtonFlags> = true;

constexpr MouseButtonFlags to_mouse_button_flag(MouseButton button) noexcept
{
    switch (button) {
        case MouseButton::eLeft:   return MouseButtonFlags::eLeft;
        case MouseButton::eRight:  return MouseButtonFlags::eRight;
        case MouseButton::eMiddle: return MouseButtonFlags::eMiddle;
        case MouseButton::eX1:     return MouseButtonFlags::eX1;
        case MouseButton::eX2:     return MouseButtonFlags::eX2;
    }
    return MouseButtonFlags::eNone;
}

enum class ScrollMode : std::uint8_t
{
    eLines = 0,  // Discrete mouse wheel notches (normalized to 1.0 per detent).
    ePixels,     // Precision touchpad / pixel-based smooth scroll.
};

} // namespace lcf::win

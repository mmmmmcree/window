#pragma once

#include <window/config/macros.h>
#include <window/utils/enum_flags.h>

#include <concepts>
#include <cstdint>

LCF_WINDOW_EXPORT
namespace lcf::win {

enum class BackendKind : std::uint8_t
{
    eUnknown = 0,
    eWin32,
    eXcb,
    eWayland,
    eCocoa,
};

enum class WindowId : std::uint32_t { eInvalid = 0 };

constexpr bool is_valid(WindowId id) noexcept { return id != WindowId::eInvalid; }

enum class DisplayFlags : std::uint8_t
{
    eNone = 0x0u,
    eNoCoalesceCursorMoves = 0x1u << 0,
    eNoCoalesceResizes = 0x1u << 1,
};

enum class WindowFlags : std::uint32_t
{
    eNone = 0x0u,
    eResizable = 0x1u << 0,
    eBorderless = 0x1u << 1,
    eHidden = 0x1u << 2,
    eHighDpi = 0x1u << 3,
};

enum class WindowMode : std::uint8_t
{
    eWindowed = 0,
    eMinimized,
    eMaximized,
    eFullscreen,
};

enum class CursorMode : std::uint8_t
{
    eNormal = 0,
    eHidden,
    eConfined,
    eLocked, // Hidden + confined + raw relative deltas.
};

enum class OverflowPolicy : std::uint8_t { eDropOldest = 0, eDropNewest };

// Physical layout-independent key codes (USB HID Usage Page 0x07 / SDL3 scancode model).
enum class KeyCode : std::uint16_t
{
    eUnknown = 0,
    eA, eB, eC, eD, eE, eF, eG, eH, eI, eJ, eK, eL, eM,
    eN, eO, eP, eQ, eR, eS, eT, eU, eV, eW, eX, eY, eZ,
    eDigit0, eDigit1, eDigit2, eDigit3, eDigit4,
    eDigit5, eDigit6, eDigit7, eDigit8, eDigit9,
    eF1, eF2, eF3, eF4, eF5, eF6, eF7, eF8, eF9, eF10, eF11, eF12,
    eF13, eF14, eF15, eF16, eF17, eF18, eF19, eF20, eF21, eF22, eF23, eF24,
    eEscape, eEnter, eTab, eBackspace, eSpace,
    eInsert, eDelete, eHome, eEnd, ePageUp, ePageDown,
    ePrintScreen, ePause,
    eLeft, eRight, eUp, eDown,
    eMinus, eEqual, eLeftBracket, eRightBracket, eBackslash,
    eSemicolon, eApostrophe, eGrave, eComma, ePeriod, eSlash,
    eCapsLock, eScrollLock, eNumLock,
    eLeftShift, eRightShift, eLeftControl, eRightControl,
    eLeftAlt, eRightAlt, eLeftSuper, eRightSuper, eMenu,
    eKp0, eKp1, eKp2, eKp3, eKp4, eKp5, eKp6, eKp7, eKp8, eKp9,
    eKpDecimal, eKpDivide, eKpMultiply, eKpSubtract, eKpAdd, eKpEnter, eKpEqual,
};

enum class KeyModifierFlags : std::uint16_t
{
    eNone = 0x0u,
    eShift = 0x1u << 0,
    eControl = 0x1u << 1,
    eAlt = 0x1u << 2,
    eSuper = 0x1u << 3,
    eCapsLock = 0x1u << 4,
    eNumLock = 0x1u << 5,
};

enum class MouseButton : std::uint8_t { eLeft = 0, eRight, eMiddle, eX1, eX2 };

enum class MouseButtonFlags : std::uint8_t
{
    eNone = 0x0u,
    eLeft = 0x1u << 0,
    eRight = 0x1u << 1,
    eMiddle = 0x1u << 2,
    eX1 = 0x1u << 3,
    eX2 = 0x1u << 4,
};

constexpr MouseButtonFlags to_mouse_button_flag(MouseButton button) noexcept
{
    switch (button) {
        case MouseButton::eLeft: return MouseButtonFlags::eLeft;
        case MouseButton::eRight: return MouseButtonFlags::eRight;
        case MouseButton::eMiddle: return MouseButtonFlags::eMiddle;
        case MouseButton::eX1: return MouseButtonFlags::eX1;
        case MouseButton::eX2: return MouseButtonFlags::eX2;
    }
    return MouseButtonFlags::eNone;
}

enum class ScrollMode : std::uint8_t { eLines = 0, ePixels };

template <typename Enum>
concept win_enum_flags_c =
    std::same_as<Enum, DisplayFlags> or std::same_as<Enum, WindowFlags>
    or std::same_as<Enum, KeyModifierFlags> or std::same_as<Enum, MouseButtonFlags>;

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

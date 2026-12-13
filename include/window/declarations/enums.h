#pragma once

#include <window/config/macros.h>
#include <window/utils/enum_flags.h>

#include <array>
#include <cstdint>
#include <utility>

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

enum class WindowId : std::uint32_t
{
    eInvalid = 0,
};

[[nodiscard]] constexpr bool is_valid(WindowId id) noexcept { return id != WindowId::eInvalid; }

enum class DisplayFlags : std::uint8_t
{
    eNone = 0x0u,
    eNoCoalesceMouseMoves = 0x1u << 0,
    eNoCoalesceResizes = 0x1u << 1,
};

template <>
inline constexpr bool is_enum_flags_v<DisplayFlags> = true;

enum class WindowFlags : std::uint32_t
{
    eNone = 0x0u,
    eResizable = 0x1u << 0,
    eBorderless = 0x1u << 1,
    eHidden = 0x1u << 2,
    eFullscreen = 0x1u << 3,
    eMaximized = 0x1u << 4,
    eMinimized = 0x1u << 5,
    eHighDpi = 0x1u << 6,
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
    eNormal = 0,
    eHidden,
    eConfined,
    eLocked, // Hidden + confined + raw relative deltas.
};

enum class OverflowPolicy : std::uint8_t
{
    eDropOldest = 0,
    eDropNewest,
};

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

enum class KeyModFlags : std::uint16_t
{
    eNone = 0x0u,
    eShift = 0x1u << 0,
    eControl = 0x1u << 1,
    eAlt = 0x1u << 2,
    eSuper = 0x1u << 3,
    eCapsLock = 0x1u << 4,
    eNumLock = 0x1u << 5,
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
    eNone = 0x0u,
    eLeft = 0x1u << 0,
    eRight = 0x1u << 1,
    eMiddle = 0x1u << 2,
    eX1 = 0x1u << 3,
    eX2 = 0x1u << 4,
};

template <>
inline constexpr bool is_enum_flags_v<MouseButtonFlags> = true;

[[nodiscard]] constexpr MouseButtonFlags to_mouse_button_flag(MouseButton button) noexcept
{
    constexpr std::array<MouseButtonFlags, 5> k_table {
        MouseButtonFlags::eLeft,
        MouseButtonFlags::eRight,
        MouseButtonFlags::eMiddle,
        MouseButtonFlags::eX1,
        MouseButtonFlags::eX2,
    };
    const auto idx = static_cast<std::size_t>(std::to_underlying(button));
    return idx < k_table.size() ? k_table[idx] : MouseButtonFlags::eNone;
}

enum class ScrollMode : std::uint8_t
{
    eLines = 0,
    ePixels,
};

} // namespace lcf::win

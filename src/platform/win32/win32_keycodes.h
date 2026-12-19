#pragma once

#include <window/declarations/enums.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <array>
#include <cstdint>
#include <utility>

namespace lcf::win::details::platform::win32_detail {

consteval std::array<KeyCode, 128> make_normal_scancode_table() noexcept
{
    std::array<KeyCode, 128> table {};
    table[0x01] = KeyCode::eEscape;
    table[0x02] = KeyCode::eDigit1; table[0x03] = KeyCode::eDigit2; table[0x04] = KeyCode::eDigit3;
    table[0x05] = KeyCode::eDigit4; table[0x06] = KeyCode::eDigit5; table[0x07] = KeyCode::eDigit6;
    table[0x08] = KeyCode::eDigit7; table[0x09] = KeyCode::eDigit8; table[0x0A] = KeyCode::eDigit9;
    table[0x0B] = KeyCode::eDigit0; table[0x0C] = KeyCode::eMinus; table[0x0D] = KeyCode::eEqual;
    table[0x0E] = KeyCode::eBackspace; table[0x0F] = KeyCode::eTab;
    table[0x10] = KeyCode::eQ; table[0x11] = KeyCode::eW; table[0x12] = KeyCode::eE;
    table[0x13] = KeyCode::eR; table[0x14] = KeyCode::eT; table[0x15] = KeyCode::eY;
    table[0x16] = KeyCode::eU; table[0x17] = KeyCode::eI; table[0x18] = KeyCode::eO;
    table[0x19] = KeyCode::eP; table[0x1A] = KeyCode::eLeftBracket; table[0x1B] = KeyCode::eRightBracket;
    table[0x1C] = KeyCode::eEnter; table[0x1D] = KeyCode::eLeftControl;
    table[0x1E] = KeyCode::eA; table[0x1F] = KeyCode::eS; table[0x20] = KeyCode::eD;
    table[0x21] = KeyCode::eF; table[0x22] = KeyCode::eG; table[0x23] = KeyCode::eH;
    table[0x24] = KeyCode::eJ; table[0x25] = KeyCode::eK; table[0x26] = KeyCode::eL;
    table[0x27] = KeyCode::eSemicolon; table[0x28] = KeyCode::eApostrophe; table[0x29] = KeyCode::eGrave;
    table[0x2A] = KeyCode::eLeftShift; table[0x2B] = KeyCode::eBackslash;
    table[0x2C] = KeyCode::eZ; table[0x2D] = KeyCode::eX; table[0x2E] = KeyCode::eC;
    table[0x2F] = KeyCode::eV; table[0x30] = KeyCode::eB; table[0x31] = KeyCode::eN;
    table[0x32] = KeyCode::eM; table[0x33] = KeyCode::eComma; table[0x34] = KeyCode::ePeriod;
    table[0x35] = KeyCode::eSlash; table[0x36] = KeyCode::eRightShift; table[0x37] = KeyCode::eKpMultiply;
    table[0x38] = KeyCode::eLeftAlt; table[0x39] = KeyCode::eSpace; table[0x3A] = KeyCode::eCapsLock;
    table[0x3B] = KeyCode::eF1; table[0x3C] = KeyCode::eF2; table[0x3D] = KeyCode::eF3;
    table[0x3E] = KeyCode::eF4; table[0x3F] = KeyCode::eF5; table[0x40] = KeyCode::eF6;
    table[0x41] = KeyCode::eF7; table[0x42] = KeyCode::eF8; table[0x43] = KeyCode::eF9;
    table[0x44] = KeyCode::eF10; table[0x45] = KeyCode::ePause; table[0x46] = KeyCode::eScrollLock;
    table[0x47] = KeyCode::eKp7; table[0x48] = KeyCode::eKp8; table[0x49] = KeyCode::eKp9;
    table[0x4A] = KeyCode::eKpSubtract; table[0x4B] = KeyCode::eKp4; table[0x4C] = KeyCode::eKp5;
    table[0x4D] = KeyCode::eKp6; table[0x4E] = KeyCode::eKpAdd; table[0x4F] = KeyCode::eKp1;
    table[0x50] = KeyCode::eKp2; table[0x51] = KeyCode::eKp3; table[0x52] = KeyCode::eKp0;
    table[0x53] = KeyCode::eKpDecimal; table[0x57] = KeyCode::eF11; table[0x58] = KeyCode::eF12;
    table[0x59] = KeyCode::eKpEqual;
    table[0x64] = KeyCode::eF13; table[0x65] = KeyCode::eF14; table[0x66] = KeyCode::eF15;
    table[0x67] = KeyCode::eF16; table[0x68] = KeyCode::eF17; table[0x69] = KeyCode::eF18;
    table[0x6A] = KeyCode::eF19; table[0x6B] = KeyCode::eF20; table[0x6C] = KeyCode::eF21;
    table[0x6D] = KeyCode::eF22; table[0x6E] = KeyCode::eF23; table[0x76] = KeyCode::eF24;
    return table;
}

consteval std::array<KeyCode, 128> make_extended_scancode_table() noexcept
{
    std::array<KeyCode, 128> table {};
    table[0x1C] = KeyCode::eKpEnter; table[0x1D] = KeyCode::eRightControl; table[0x35] = KeyCode::eKpDivide;
    table[0x36] = KeyCode::eRightShift; table[0x37] = KeyCode::ePrintScreen; table[0x38] = KeyCode::eRightAlt;
    table[0x45] = KeyCode::eNumLock; table[0x46] = KeyCode::ePause;
    table[0x47] = KeyCode::eHome; table[0x48] = KeyCode::eUp; table[0x49] = KeyCode::ePageUp;
    table[0x4B] = KeyCode::eLeft; table[0x4D] = KeyCode::eRight;
    table[0x4F] = KeyCode::eEnd; table[0x50] = KeyCode::eDown; table[0x51] = KeyCode::ePageDown;
    table[0x52] = KeyCode::eInsert; table[0x53] = KeyCode::eDelete;
    table[0x5B] = KeyCode::eLeftSuper; table[0x5C] = KeyCode::eRightSuper; table[0x5D] = KeyCode::eMenu;
    return table;
}

inline constexpr auto k_normal_scancodes = make_normal_scancode_table();
inline constexpr auto k_extended_scancodes = make_extended_scancode_table();

constexpr KeyCode lookup_scancode(std::uint16_t raw_scancode, bool extended) noexcept
{
    if (raw_scancode >= 128u) { return KeyCode::eUnknown; }
    if (extended) { return k_extended_scancodes[raw_scancode]; }
    return k_normal_scancodes[raw_scancode];
}

inline KeyCode translate_scancode(WPARAM wparam, LPARAM lparam, std::uint32_t & out_scancode) noexcept
{
    const auto raw_scancode = static_cast<std::uint16_t>((static_cast<std::uint64_t>(lparam) >> 16u) & 0xFFu);
    const bool extended = (static_cast<std::uint64_t>(lparam) & (1ull << 24u)) != 0u;
    out_scancode = raw_scancode;
    if (extended) { out_scancode |= 0xE000u; }
    if (wparam == VK_PAUSE) { return KeyCode::ePause; }
    if (wparam == VK_SNAPSHOT) { return KeyCode::ePrintScreen; }
    return lookup_scancode(raw_scancode, extended);
}

inline KeyModifierFlags query_key_modifiers() noexcept
{
    constexpr std::array<std::pair<int, KeyModifierFlags>, 3> k_pressed_modifiers {{
        {VK_SHIFT, KeyModifierFlags::eShift},
        {VK_CONTROL, KeyModifierFlags::eControl},
        {VK_MENU, KeyModifierFlags::eAlt},
    }};
    constexpr std::array<std::pair<int, KeyModifierFlags>, 2> k_toggle_modifiers {{
        {VK_CAPITAL, KeyModifierFlags::eCapsLock},
        {VK_NUMLOCK, KeyModifierFlags::eNumLock},
    }};
    KeyModifierFlags modifiers = KeyModifierFlags::eNone;
    for (const auto & [virtual_key, bit] : k_pressed_modifiers) {
        if ((GetKeyState(virtual_key) & 0x8000) != 0) { modifiers |= bit; }
    }
    if (((GetKeyState(VK_LWIN) | GetKeyState(VK_RWIN)) & 0x8000) != 0) { modifiers |= KeyModifierFlags::eSuper; }
    for (const auto & [virtual_key, bit] : k_toggle_modifiers) {
        if ((GetKeyState(virtual_key) & 0x0001) != 0) { modifiers |= bit; }
    }
    return modifiers;
}

} // namespace lcf::win::details::platform::win32_detail

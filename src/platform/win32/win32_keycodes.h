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
    std::array<KeyCode, 128> t {};
    t[0x01] = KeyCode::eEscape;
    t[0x02] = KeyCode::eDigit1; t[0x03] = KeyCode::eDigit2; t[0x04] = KeyCode::eDigit3;
    t[0x05] = KeyCode::eDigit4; t[0x06] = KeyCode::eDigit5; t[0x07] = KeyCode::eDigit6;
    t[0x08] = KeyCode::eDigit7; t[0x09] = KeyCode::eDigit8; t[0x0A] = KeyCode::eDigit9;
    t[0x0B] = KeyCode::eDigit0; t[0x0C] = KeyCode::eMinus; t[0x0D] = KeyCode::eEqual;
    t[0x0E] = KeyCode::eBackspace; t[0x0F] = KeyCode::eTab;
    t[0x10] = KeyCode::eQ; t[0x11] = KeyCode::eW; t[0x12] = KeyCode::eE;
    t[0x13] = KeyCode::eR; t[0x14] = KeyCode::eT; t[0x15] = KeyCode::eY;
    t[0x16] = KeyCode::eU; t[0x17] = KeyCode::eI; t[0x18] = KeyCode::eO;
    t[0x19] = KeyCode::eP; t[0x1A] = KeyCode::eLeftBracket; t[0x1B] = KeyCode::eRightBracket;
    t[0x1C] = KeyCode::eEnter; t[0x1D] = KeyCode::eLeftControl;
    t[0x1E] = KeyCode::eA; t[0x1F] = KeyCode::eS; t[0x20] = KeyCode::eD;
    t[0x21] = KeyCode::eF; t[0x22] = KeyCode::eG; t[0x23] = KeyCode::eH;
    t[0x24] = KeyCode::eJ; t[0x25] = KeyCode::eK; t[0x26] = KeyCode::eL;
    t[0x27] = KeyCode::eSemicolon; t[0x28] = KeyCode::eApostrophe; t[0x29] = KeyCode::eGrave;
    t[0x2A] = KeyCode::eLeftShift; t[0x2B] = KeyCode::eBackslash;
    t[0x2C] = KeyCode::eZ; t[0x2D] = KeyCode::eX; t[0x2E] = KeyCode::eC;
    t[0x2F] = KeyCode::eV; t[0x30] = KeyCode::eB; t[0x31] = KeyCode::eN;
    t[0x32] = KeyCode::eM; t[0x33] = KeyCode::eComma; t[0x34] = KeyCode::ePeriod;
    t[0x35] = KeyCode::eSlash; t[0x36] = KeyCode::eRightShift; t[0x37] = KeyCode::eKpMultiply;
    t[0x38] = KeyCode::eLeftAlt; t[0x39] = KeyCode::eSpace; t[0x3A] = KeyCode::eCapsLock;
    t[0x3B] = KeyCode::eF1; t[0x3C] = KeyCode::eF2; t[0x3D] = KeyCode::eF3;
    t[0x3E] = KeyCode::eF4; t[0x3F] = KeyCode::eF5; t[0x40] = KeyCode::eF6;
    t[0x41] = KeyCode::eF7; t[0x42] = KeyCode::eF8; t[0x43] = KeyCode::eF9;
    t[0x44] = KeyCode::eF10; t[0x45] = KeyCode::ePause; t[0x46] = KeyCode::eScrollLock;
    t[0x47] = KeyCode::eKp7; t[0x48] = KeyCode::eKp8; t[0x49] = KeyCode::eKp9;
    t[0x4A] = KeyCode::eKpSubtract; t[0x4B] = KeyCode::eKp4; t[0x4C] = KeyCode::eKp5;
    t[0x4D] = KeyCode::eKp6; t[0x4E] = KeyCode::eKpAdd; t[0x4F] = KeyCode::eKp1;
    t[0x50] = KeyCode::eKp2; t[0x51] = KeyCode::eKp3; t[0x52] = KeyCode::eKp0;
    t[0x53] = KeyCode::eKpDecimal; t[0x57] = KeyCode::eF11; t[0x58] = KeyCode::eF12;
    t[0x59] = KeyCode::eKpEqual;
    t[0x64] = KeyCode::eF13; t[0x65] = KeyCode::eF14; t[0x66] = KeyCode::eF15;
    t[0x67] = KeyCode::eF16; t[0x68] = KeyCode::eF17; t[0x69] = KeyCode::eF18;
    t[0x6A] = KeyCode::eF19; t[0x6B] = KeyCode::eF20; t[0x6C] = KeyCode::eF21;
    t[0x6D] = KeyCode::eF22; t[0x6E] = KeyCode::eF23; t[0x76] = KeyCode::eF24;
    return t;
}

consteval std::array<KeyCode, 128> make_extended_scancode_table() noexcept
{
    std::array<KeyCode, 128> t {};
    t[0x1C] = KeyCode::eKpEnter; t[0x1D] = KeyCode::eRightControl; t[0x35] = KeyCode::eKpDivide;
    t[0x36] = KeyCode::eRightShift; t[0x37] = KeyCode::ePrintScreen; t[0x38] = KeyCode::eRightAlt;
    t[0x45] = KeyCode::eNumLock; t[0x46] = KeyCode::ePause;
    t[0x47] = KeyCode::eHome; t[0x48] = KeyCode::eUp; t[0x49] = KeyCode::ePageUp;
    t[0x4B] = KeyCode::eLeft; t[0x4D] = KeyCode::eRight;
    t[0x4F] = KeyCode::eEnd; t[0x50] = KeyCode::eDown; t[0x51] = KeyCode::ePageDown;
    t[0x52] = KeyCode::eInsert; t[0x53] = KeyCode::eDelete;
    t[0x5B] = KeyCode::eLeftSuper; t[0x5C] = KeyCode::eRightSuper; t[0x5D] = KeyCode::eMenu;
    return t;
}

inline constexpr auto k_normal_scancodes = make_normal_scancode_table();
inline constexpr auto k_extended_scancodes = make_extended_scancode_table();

constexpr KeyCode lookup_scancode(std::uint16_t raw_sc, bool extended) noexcept
{
    if (raw_sc >= 128u) { return KeyCode::eUnknown; }
    return extended ? k_extended_scancodes[raw_sc] : k_normal_scancodes[raw_sc];
}

inline KeyCode translate_scancode(WPARAM wparam, LPARAM lparam, std::uint32_t & out_scancode) noexcept
{
    const auto raw_sc = static_cast<std::uint16_t>((static_cast<std::uint64_t>(lparam) >> 16u) & 0xFFu);
    const bool extended = (static_cast<std::uint64_t>(lparam) & (1ull << 24u)) != 0u;
    out_scancode = extended ? (0xE000u | raw_sc) : raw_sc;
    if (wparam == VK_PAUSE) { return KeyCode::ePause; }
    if (wparam == VK_SNAPSHOT) { return KeyCode::ePrintScreen; }
    return lookup_scancode(raw_sc, extended);
}

inline KeyModFlags query_key_mods() noexcept
{
    constexpr std::array<std::pair<int, KeyModFlags>, 3> k_pressed_mods {{
        {VK_SHIFT, KeyModFlags::eShift},
        {VK_CONTROL, KeyModFlags::eControl},
        {VK_MENU, KeyModFlags::eAlt},
    }};
    constexpr std::array<std::pair<int, KeyModFlags>, 2> k_toggle_mods {{
        {VK_CAPITAL, KeyModFlags::eCapsLock},
        {VK_NUMLOCK, KeyModFlags::eNumLock},
    }};
    KeyModFlags mods = KeyModFlags::eNone;
    for (const auto & [vk, bit] : k_pressed_mods) {
        if ((GetKeyState(vk) & 0x8000) != 0) { mods |= bit; }
    }
    if (((GetKeyState(VK_LWIN) | GetKeyState(VK_RWIN)) & 0x8000) != 0) { mods |= KeyModFlags::eSuper; }
    for (const auto & [vk, bit] : k_toggle_mods) {
        if ((GetKeyState(vk) & 0x0001) != 0) { mods |= bit; }
    }
    return mods;
}

} // namespace lcf::win::details::platform::win32_detail

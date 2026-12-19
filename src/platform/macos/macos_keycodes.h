#pragma once

#include <window/declarations/enums.h>

#include <array>
#include <cstdint>

namespace lcf::win::details::platform::macos_detail {

// macOS ANSI virtual keycodes (matching HIToolbox/Events.h kVK_* without linking Carbon).
consteval std::array<KeyCode, 128> make_macos_key_table() noexcept
{
    std::array<KeyCode, 128> table {};
    table[0x00] = KeyCode::eA; table[0x01] = KeyCode::eS; table[0x02] = KeyCode::eD;
    table[0x03] = KeyCode::eF; table[0x04] = KeyCode::eH; table[0x05] = KeyCode::eG;
    table[0x06] = KeyCode::eZ; table[0x07] = KeyCode::eX; table[0x08] = KeyCode::eC;
    table[0x09] = KeyCode::eV; table[0x0B] = KeyCode::eB; table[0x0C] = KeyCode::eQ;
    table[0x0D] = KeyCode::eW; table[0x0E] = KeyCode::eE; table[0x0F] = KeyCode::eR;
    table[0x10] = KeyCode::eY; table[0x11] = KeyCode::eT;
    table[0x12] = KeyCode::eDigit1; table[0x13] = KeyCode::eDigit2; table[0x14] = KeyCode::eDigit3;
    table[0x15] = KeyCode::eDigit4; table[0x16] = KeyCode::eDigit6; table[0x17] = KeyCode::eDigit5;
    table[0x18] = KeyCode::eEqual; table[0x19] = KeyCode::eDigit9; table[0x1A] = KeyCode::eDigit7;
    table[0x1B] = KeyCode::eMinus; table[0x1C] = KeyCode::eDigit8; table[0x1D] = KeyCode::eDigit0;
    table[0x1E] = KeyCode::eRightBracket; table[0x1F] = KeyCode::eO; table[0x20] = KeyCode::eU;
    table[0x21] = KeyCode::eLeftBracket; table[0x22] = KeyCode::eI; table[0x23] = KeyCode::eP;
    table[0x24] = KeyCode::eEnter; table[0x25] = KeyCode::eL; table[0x26] = KeyCode::eJ;
    table[0x27] = KeyCode::eApostrophe; table[0x28] = KeyCode::eK; table[0x29] = KeyCode::eSemicolon;
    table[0x2A] = KeyCode::eBackslash; table[0x2B] = KeyCode::eComma; table[0x2C] = KeyCode::eSlash;
    table[0x2D] = KeyCode::eN; table[0x2E] = KeyCode::eM; table[0x2F] = KeyCode::ePeriod;
    table[0x30] = KeyCode::eTab; table[0x31] = KeyCode::eSpace; table[0x32] = KeyCode::eGrave;
    table[0x33] = KeyCode::eBackspace; table[0x35] = KeyCode::eEscape;
    table[0x36] = KeyCode::eRightSuper; table[0x37] = KeyCode::eLeftSuper;
    table[0x38] = KeyCode::eLeftShift; table[0x39] = KeyCode::eCapsLock;
    table[0x3A] = KeyCode::eLeftAlt; table[0x3B] = KeyCode::eLeftControl;
    table[0x3C] = KeyCode::eRightShift; table[0x3D] = KeyCode::eRightAlt;
    table[0x3E] = KeyCode::eRightControl;
    table[0x41] = KeyCode::eKpDecimal; table[0x43] = KeyCode::eKpMultiply;
    table[0x45] = KeyCode::eKpAdd; table[0x47] = KeyCode::eNumLock;
    table[0x4B] = KeyCode::eKpDivide; table[0x4C] = KeyCode::eKpEnter;
    table[0x4E] = KeyCode::eKpSubtract; table[0x51] = KeyCode::eKpEqual;
    table[0x52] = KeyCode::eKp0; table[0x53] = KeyCode::eKp1; table[0x54] = KeyCode::eKp2;
    table[0x55] = KeyCode::eKp3; table[0x56] = KeyCode::eKp4; table[0x57] = KeyCode::eKp5;
    table[0x58] = KeyCode::eKp6; table[0x59] = KeyCode::eKp7;
    table[0x5B] = KeyCode::eKp8; table[0x5C] = KeyCode::eKp9;
    table[0x60] = KeyCode::eF5; table[0x61] = KeyCode::eF6; table[0x62] = KeyCode::eF7;
    table[0x63] = KeyCode::eF3; table[0x64] = KeyCode::eF8; table[0x65] = KeyCode::eF9;
    table[0x67] = KeyCode::eF11; table[0x69] = KeyCode::eF13; table[0x6B] = KeyCode::eF14;
    table[0x6D] = KeyCode::eF10; table[0x6F] = KeyCode::eF12; table[0x71] = KeyCode::eF15;
    table[0x72] = KeyCode::eInsert; table[0x73] = KeyCode::eHome; table[0x74] = KeyCode::ePageUp;
    table[0x75] = KeyCode::eDelete; table[0x76] = KeyCode::eF4; table[0x77] = KeyCode::eEnd;
    table[0x78] = KeyCode::eF2; table[0x79] = KeyCode::ePageDown; table[0x7A] = KeyCode::eF1;
    table[0x7B] = KeyCode::eLeft; table[0x7C] = KeyCode::eRight;
    table[0x7D] = KeyCode::eDown; table[0x7E] = KeyCode::eUp;
    return table;
}

inline constexpr auto k_macos_key_table = make_macos_key_table();

constexpr KeyCode macos_keycode_to_key_code(std::uint16_t keycode) noexcept
{
    if (keycode < k_macos_key_table.size()) { return k_macos_key_table[keycode]; }
    return KeyCode::eUnknown;
}

} // namespace lcf::win::details::platform::macos_detail

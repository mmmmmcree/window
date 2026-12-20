#pragma once

#include <window/declarations/enums.h>

#include <array>
#include <cstdint>

namespace lcf::win::details::platform::macos_detail {

// macOS ANSI virtual keycodes (matching HIToolbox/Events.h kVK_* without linking Carbon).
consteval std::array<EKeyCode, 128> make_macos_key_table() noexcept
{
    std::array<EKeyCode, 128> table {};
    table[0x00] = EKeyCode::A; table[0x01] = EKeyCode::S; table[0x02] = EKeyCode::D;
    table[0x03] = EKeyCode::F; table[0x04] = EKeyCode::H; table[0x05] = EKeyCode::G;
    table[0x06] = EKeyCode::Z; table[0x07] = EKeyCode::X; table[0x08] = EKeyCode::C;
    table[0x09] = EKeyCode::V; table[0x0B] = EKeyCode::B; table[0x0C] = EKeyCode::Q;
    table[0x0D] = EKeyCode::W; table[0x0E] = EKeyCode::E; table[0x0F] = EKeyCode::R;
    table[0x10] = EKeyCode::Y; table[0x11] = EKeyCode::T;
    table[0x12] = EKeyCode::Digit1; table[0x13] = EKeyCode::Digit2; table[0x14] = EKeyCode::Digit3;
    table[0x15] = EKeyCode::Digit4; table[0x16] = EKeyCode::Digit6; table[0x17] = EKeyCode::Digit5;
    table[0x18] = EKeyCode::Equal; table[0x19] = EKeyCode::Digit9; table[0x1A] = EKeyCode::Digit7;
    table[0x1B] = EKeyCode::Minus; table[0x1C] = EKeyCode::Digit8; table[0x1D] = EKeyCode::Digit0;
    table[0x1E] = EKeyCode::RightBracket; table[0x1F] = EKeyCode::O; table[0x20] = EKeyCode::U;
    table[0x21] = EKeyCode::LeftBracket; table[0x22] = EKeyCode::I; table[0x23] = EKeyCode::P;
    table[0x24] = EKeyCode::Enter; table[0x25] = EKeyCode::L; table[0x26] = EKeyCode::J;
    table[0x27] = EKeyCode::Apostrophe; table[0x28] = EKeyCode::K; table[0x29] = EKeyCode::Semicolon;
    table[0x2A] = EKeyCode::Backslash; table[0x2B] = EKeyCode::Comma; table[0x2C] = EKeyCode::Slash;
    table[0x2D] = EKeyCode::N; table[0x2E] = EKeyCode::M; table[0x2F] = EKeyCode::Period;
    table[0x30] = EKeyCode::Tab; table[0x31] = EKeyCode::Space; table[0x32] = EKeyCode::Grave;
    table[0x33] = EKeyCode::Backspace; table[0x35] = EKeyCode::Escape;
    table[0x36] = EKeyCode::RightSuper; table[0x37] = EKeyCode::LeftSuper;
    table[0x38] = EKeyCode::LeftShift; table[0x39] = EKeyCode::CapsLock;
    table[0x3A] = EKeyCode::LeftAlt; table[0x3B] = EKeyCode::LeftControl;
    table[0x3C] = EKeyCode::RightShift; table[0x3D] = EKeyCode::RightAlt;
    table[0x3E] = EKeyCode::RightControl;
    table[0x41] = EKeyCode::KpDecimal; table[0x43] = EKeyCode::KpMultiply;
    table[0x45] = EKeyCode::KpAdd; table[0x47] = EKeyCode::NumLock;
    table[0x4B] = EKeyCode::KpDivide; table[0x4C] = EKeyCode::KpEnter;
    table[0x4E] = EKeyCode::KpSubtract; table[0x51] = EKeyCode::KpEqual;
    table[0x52] = EKeyCode::Kp0; table[0x53] = EKeyCode::Kp1; table[0x54] = EKeyCode::Kp2;
    table[0x55] = EKeyCode::Kp3; table[0x56] = EKeyCode::Kp4; table[0x57] = EKeyCode::Kp5;
    table[0x58] = EKeyCode::Kp6; table[0x59] = EKeyCode::Kp7;
    table[0x5B] = EKeyCode::Kp8; table[0x5C] = EKeyCode::Kp9;
    table[0x60] = EKeyCode::F5; table[0x61] = EKeyCode::F6; table[0x62] = EKeyCode::F7;
    table[0x63] = EKeyCode::F3; table[0x64] = EKeyCode::F8; table[0x65] = EKeyCode::F9;
    table[0x67] = EKeyCode::F11; table[0x69] = EKeyCode::F13; table[0x6B] = EKeyCode::F14;
    table[0x6D] = EKeyCode::F10; table[0x6F] = EKeyCode::F12; table[0x71] = EKeyCode::F15;
    table[0x72] = EKeyCode::Insert; table[0x73] = EKeyCode::Home; table[0x74] = EKeyCode::PageUp;
    table[0x75] = EKeyCode::Delete; table[0x76] = EKeyCode::F4; table[0x77] = EKeyCode::End;
    table[0x78] = EKeyCode::F2; table[0x79] = EKeyCode::PageDown; table[0x7A] = EKeyCode::F1;
    table[0x7B] = EKeyCode::Left; table[0x7C] = EKeyCode::Right;
    table[0x7D] = EKeyCode::Down; table[0x7E] = EKeyCode::Up;
    return table;
}

inline constexpr auto k_macos_key_table = make_macos_key_table();

constexpr EKeyCode macos_keycode_to_key_code(std::uint16_t keycode) noexcept
{
    if (keycode < k_macos_key_table.size()) { return k_macos_key_table[keycode]; }
    return EKeyCode::Unknown;
}

} // namespace lcf::win::details::platform::macos_detail

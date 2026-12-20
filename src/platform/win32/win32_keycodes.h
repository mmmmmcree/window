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

consteval std::array<EKeyCode, 128> make_normal_scancode_table() noexcept
{
    std::array<EKeyCode, 128> table {};
    table[0x01] = EKeyCode::Escape;
    table[0x02] = EKeyCode::Digit1; table[0x03] = EKeyCode::Digit2; table[0x04] = EKeyCode::Digit3;
    table[0x05] = EKeyCode::Digit4; table[0x06] = EKeyCode::Digit5; table[0x07] = EKeyCode::Digit6;
    table[0x08] = EKeyCode::Digit7; table[0x09] = EKeyCode::Digit8; table[0x0A] = EKeyCode::Digit9;
    table[0x0B] = EKeyCode::Digit0; table[0x0C] = EKeyCode::Minus; table[0x0D] = EKeyCode::Equal;
    table[0x0E] = EKeyCode::Backspace; table[0x0F] = EKeyCode::Tab;
    table[0x10] = EKeyCode::Q; table[0x11] = EKeyCode::W; table[0x12] = EKeyCode::E;
    table[0x13] = EKeyCode::R; table[0x14] = EKeyCode::T; table[0x15] = EKeyCode::Y;
    table[0x16] = EKeyCode::U; table[0x17] = EKeyCode::I; table[0x18] = EKeyCode::O;
    table[0x19] = EKeyCode::P; table[0x1A] = EKeyCode::LeftBracket; table[0x1B] = EKeyCode::RightBracket;
    table[0x1C] = EKeyCode::Enter; table[0x1D] = EKeyCode::LeftControl;
    table[0x1E] = EKeyCode::A; table[0x1F] = EKeyCode::S; table[0x20] = EKeyCode::D;
    table[0x21] = EKeyCode::F; table[0x22] = EKeyCode::G; table[0x23] = EKeyCode::H;
    table[0x24] = EKeyCode::J; table[0x25] = EKeyCode::K; table[0x26] = EKeyCode::L;
    table[0x27] = EKeyCode::Semicolon; table[0x28] = EKeyCode::Apostrophe; table[0x29] = EKeyCode::Grave;
    table[0x2A] = EKeyCode::LeftShift; table[0x2B] = EKeyCode::Backslash;
    table[0x2C] = EKeyCode::Z; table[0x2D] = EKeyCode::X; table[0x2E] = EKeyCode::C;
    table[0x2F] = EKeyCode::V; table[0x30] = EKeyCode::B; table[0x31] = EKeyCode::N;
    table[0x32] = EKeyCode::M; table[0x33] = EKeyCode::Comma; table[0x34] = EKeyCode::Period;
    table[0x35] = EKeyCode::Slash; table[0x36] = EKeyCode::RightShift; table[0x37] = EKeyCode::KpMultiply;
    table[0x38] = EKeyCode::LeftAlt; table[0x39] = EKeyCode::Space; table[0x3A] = EKeyCode::CapsLock;
    table[0x3B] = EKeyCode::F1; table[0x3C] = EKeyCode::F2; table[0x3D] = EKeyCode::F3;
    table[0x3E] = EKeyCode::F4; table[0x3F] = EKeyCode::F5; table[0x40] = EKeyCode::F6;
    table[0x41] = EKeyCode::F7; table[0x42] = EKeyCode::F8; table[0x43] = EKeyCode::F9;
    table[0x44] = EKeyCode::F10; table[0x45] = EKeyCode::Pause; table[0x46] = EKeyCode::ScrollLock;
    table[0x47] = EKeyCode::Kp7; table[0x48] = EKeyCode::Kp8; table[0x49] = EKeyCode::Kp9;
    table[0x4A] = EKeyCode::KpSubtract; table[0x4B] = EKeyCode::Kp4; table[0x4C] = EKeyCode::Kp5;
    table[0x4D] = EKeyCode::Kp6; table[0x4E] = EKeyCode::KpAdd; table[0x4F] = EKeyCode::Kp1;
    table[0x50] = EKeyCode::Kp2; table[0x51] = EKeyCode::Kp3; table[0x52] = EKeyCode::Kp0;
    table[0x53] = EKeyCode::KpDecimal; table[0x57] = EKeyCode::F11; table[0x58] = EKeyCode::F12;
    table[0x59] = EKeyCode::KpEqual;
    table[0x64] = EKeyCode::F13; table[0x65] = EKeyCode::F14; table[0x66] = EKeyCode::F15;
    table[0x67] = EKeyCode::F16; table[0x68] = EKeyCode::F17; table[0x69] = EKeyCode::F18;
    table[0x6A] = EKeyCode::F19; table[0x6B] = EKeyCode::F20; table[0x6C] = EKeyCode::F21;
    table[0x6D] = EKeyCode::F22; table[0x6E] = EKeyCode::F23; table[0x76] = EKeyCode::F24;
    return table;
}

consteval std::array<EKeyCode, 128> make_extended_scancode_table() noexcept
{
    std::array<EKeyCode, 128> table {};
    table[0x1C] = EKeyCode::KpEnter; table[0x1D] = EKeyCode::RightControl; table[0x35] = EKeyCode::KpDivide;
    table[0x36] = EKeyCode::RightShift; table[0x37] = EKeyCode::PrintScreen; table[0x38] = EKeyCode::RightAlt;
    table[0x45] = EKeyCode::NumLock; table[0x46] = EKeyCode::Pause;
    table[0x47] = EKeyCode::Home; table[0x48] = EKeyCode::Up; table[0x49] = EKeyCode::PageUp;
    table[0x4B] = EKeyCode::Left; table[0x4D] = EKeyCode::Right;
    table[0x4F] = EKeyCode::End; table[0x50] = EKeyCode::Down; table[0x51] = EKeyCode::PageDown;
    table[0x52] = EKeyCode::Insert; table[0x53] = EKeyCode::Delete;
    table[0x5B] = EKeyCode::LeftSuper; table[0x5C] = EKeyCode::RightSuper; table[0x5D] = EKeyCode::Menu;
    return table;
}

inline constexpr auto k_normal_scancodes = make_normal_scancode_table();
inline constexpr auto k_extended_scancodes = make_extended_scancode_table();

constexpr EKeyCode lookup_scancode(std::uint16_t raw_scancode, bool extended) noexcept
{
    if (raw_scancode >= 128u) { return EKeyCode::Unknown; }
    if (extended) { return k_extended_scancodes[raw_scancode]; }
    return k_normal_scancodes[raw_scancode];
}

inline EKeyCode translate_scancode(WPARAM wparam, LPARAM lparam, std::uint32_t & out_scancode) noexcept
{
    const auto raw_scancode = static_cast<std::uint16_t>((static_cast<std::uint64_t>(lparam) >> 16u) & 0xFFu);
    const bool extended = (static_cast<std::uint64_t>(lparam) & (1ull << 24u)) != 0u;
    out_scancode = raw_scancode;
    if (extended) { out_scancode |= 0xE000u; }
    if (wparam == VK_PAUSE) { return EKeyCode::Pause; }
    if (wparam == VK_SNAPSHOT) { return EKeyCode::PrintScreen; }
    return lookup_scancode(raw_scancode, extended);
}

inline EKeyModifierFlags query_key_modifiers() noexcept
{
    constexpr std::array<std::pair<int, EKeyModifierFlags>, 3> k_pressed_modifiers {{
        {VK_SHIFT, EKeyModifierFlags::Shift},
        {VK_CONTROL, EKeyModifierFlags::Control},
        {VK_MENU, EKeyModifierFlags::Alt},
    }};
    constexpr std::array<std::pair<int, EKeyModifierFlags>, 2> k_toggle_modifiers {{
        {VK_CAPITAL, EKeyModifierFlags::CapsLock},
        {VK_NUMLOCK, EKeyModifierFlags::NumLock},
    }};
    EKeyModifierFlags modifiers = EKeyModifierFlags::None;
    for (const auto & [virtual_key, bit] : k_pressed_modifiers) {
        if (GetKeyState(virtual_key) & 0x8000) { modifiers |= bit; }
    }
    if ((GetKeyState(VK_LWIN) | GetKeyState(VK_RWIN)) & 0x8000) { modifiers |= EKeyModifierFlags::Super; }
    for (const auto & [virtual_key, bit] : k_toggle_modifiers) {
        if (GetKeyState(virtual_key) & 0x0001) { modifiers |= bit; }
    }
    return modifiers;
}

} // namespace lcf::win::details::platform::win32_detail

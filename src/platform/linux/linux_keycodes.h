#pragma once

#include <window/declarations/enums.h>

#include <array>
#include <cstdint>

#include <linux/input-event-codes.h>

namespace lcf::win::details::platform::linux_detail {

consteval std::array<EKeyCode, 256> make_evdev_key_table() noexcept
{
    std::array<EKeyCode, 256> table {};
    table[KEY_ESC] = EKeyCode::Escape;
    table[KEY_1] = EKeyCode::Digit1; table[KEY_2] = EKeyCode::Digit2; table[KEY_3] = EKeyCode::Digit3;
    table[KEY_4] = EKeyCode::Digit4; table[KEY_5] = EKeyCode::Digit5; table[KEY_6] = EKeyCode::Digit6;
    table[KEY_7] = EKeyCode::Digit7; table[KEY_8] = EKeyCode::Digit8; table[KEY_9] = EKeyCode::Digit9;
    table[KEY_0] = EKeyCode::Digit0;
    table[KEY_MINUS] = EKeyCode::Minus; table[KEY_EQUAL] = EKeyCode::Equal;
    table[KEY_BACKSPACE] = EKeyCode::Backspace; table[KEY_TAB] = EKeyCode::Tab;
    table[KEY_Q] = EKeyCode::Q; table[KEY_W] = EKeyCode::W; table[KEY_E] = EKeyCode::E;
    table[KEY_R] = EKeyCode::R; table[KEY_T] = EKeyCode::T; table[KEY_Y] = EKeyCode::Y;
    table[KEY_U] = EKeyCode::U; table[KEY_I] = EKeyCode::I; table[KEY_O] = EKeyCode::O;
    table[KEY_P] = EKeyCode::P; table[KEY_LEFTBRACE] = EKeyCode::LeftBracket;
    table[KEY_RIGHTBRACE] = EKeyCode::RightBracket; table[KEY_ENTER] = EKeyCode::Enter;
    table[KEY_LEFTCTRL] = EKeyCode::LeftControl;
    table[KEY_A] = EKeyCode::A; table[KEY_S] = EKeyCode::S; table[KEY_D] = EKeyCode::D;
    table[KEY_F] = EKeyCode::F; table[KEY_G] = EKeyCode::G; table[KEY_H] = EKeyCode::H;
    table[KEY_J] = EKeyCode::J; table[KEY_K] = EKeyCode::K; table[KEY_L] = EKeyCode::L;
    table[KEY_SEMICOLON] = EKeyCode::Semicolon; table[KEY_APOSTROPHE] = EKeyCode::Apostrophe;
    table[KEY_GRAVE] = EKeyCode::Grave; table[KEY_LEFTSHIFT] = EKeyCode::LeftShift;
    table[KEY_BACKSLASH] = EKeyCode::Backslash;
    table[KEY_Z] = EKeyCode::Z; table[KEY_X] = EKeyCode::X; table[KEY_C] = EKeyCode::C;
    table[KEY_V] = EKeyCode::V; table[KEY_B] = EKeyCode::B; table[KEY_N] = EKeyCode::N;
    table[KEY_M] = EKeyCode::M; table[KEY_COMMA] = EKeyCode::Comma; table[KEY_DOT] = EKeyCode::Period;
    table[KEY_SLASH] = EKeyCode::Slash; table[KEY_RIGHTSHIFT] = EKeyCode::RightShift;
    table[KEY_KPASTERISK] = EKeyCode::KpMultiply; table[KEY_LEFTALT] = EKeyCode::LeftAlt;
    table[KEY_SPACE] = EKeyCode::Space; table[KEY_CAPSLOCK] = EKeyCode::CapsLock;
    table[KEY_F1] = EKeyCode::F1; table[KEY_F2] = EKeyCode::F2; table[KEY_F3] = EKeyCode::F3;
    table[KEY_F4] = EKeyCode::F4; table[KEY_F5] = EKeyCode::F5; table[KEY_F6] = EKeyCode::F6;
    table[KEY_F7] = EKeyCode::F7; table[KEY_F8] = EKeyCode::F8; table[KEY_F9] = EKeyCode::F9;
    table[KEY_F10] = EKeyCode::F10; table[KEY_NUMLOCK] = EKeyCode::NumLock;
    table[KEY_SCROLLLOCK] = EKeyCode::ScrollLock;
    table[KEY_KP7] = EKeyCode::Kp7; table[KEY_KP8] = EKeyCode::Kp8; table[KEY_KP9] = EKeyCode::Kp9;
    table[KEY_KPMINUS] = EKeyCode::KpSubtract;
    table[KEY_KP4] = EKeyCode::Kp4; table[KEY_KP5] = EKeyCode::Kp5; table[KEY_KP6] = EKeyCode::Kp6;
    table[KEY_KPPLUS] = EKeyCode::KpAdd;
    table[KEY_KP1] = EKeyCode::Kp1; table[KEY_KP2] = EKeyCode::Kp2; table[KEY_KP3] = EKeyCode::Kp3;
    table[KEY_KP0] = EKeyCode::Kp0; table[KEY_KPDOT] = EKeyCode::KpDecimal;
    table[KEY_F11] = EKeyCode::F11; table[KEY_F12] = EKeyCode::F12;
    table[KEY_KPENTER] = EKeyCode::KpEnter; table[KEY_RIGHTCTRL] = EKeyCode::RightControl;
    table[KEY_KPSLASH] = EKeyCode::KpDivide; table[KEY_SYSRQ] = EKeyCode::PrintScreen;
    table[KEY_RIGHTALT] = EKeyCode::RightAlt; table[KEY_HOME] = EKeyCode::Home;
    table[KEY_UP] = EKeyCode::Up; table[KEY_PAGEUP] = EKeyCode::PageUp;
    table[KEY_LEFT] = EKeyCode::Left; table[KEY_RIGHT] = EKeyCode::Right;
    table[KEY_END] = EKeyCode::End; table[KEY_DOWN] = EKeyCode::Down;
    table[KEY_PAGEDOWN] = EKeyCode::PageDown; table[KEY_INSERT] = EKeyCode::Insert;
    table[KEY_DELETE] = EKeyCode::Delete; table[KEY_KPEQUAL] = EKeyCode::KpEqual;
    table[KEY_PAUSE] = EKeyCode::Pause;
    table[KEY_LEFTMETA] = EKeyCode::LeftSuper; table[KEY_RIGHTMETA] = EKeyCode::RightSuper;
    table[KEY_COMPOSE] = EKeyCode::Menu;
    table[KEY_F13] = EKeyCode::F13; table[KEY_F14] = EKeyCode::F14; table[KEY_F15] = EKeyCode::F15;
    table[KEY_F16] = EKeyCode::F16; table[KEY_F17] = EKeyCode::F17; table[KEY_F18] = EKeyCode::F18;
    table[KEY_F19] = EKeyCode::F19; table[KEY_F20] = EKeyCode::F20; table[KEY_F21] = EKeyCode::F21;
    table[KEY_F22] = EKeyCode::F22; table[KEY_F23] = EKeyCode::F23; table[KEY_F24] = EKeyCode::F24;
    return table;
}

inline constexpr auto k_evdev_key_table = make_evdev_key_table();

constexpr EKeyCode evdev_to_key_code(std::uint32_t evdev_code) noexcept
{
    if (evdev_code < k_evdev_key_table.size()) { return k_evdev_key_table[evdev_code]; }
    return EKeyCode::Unknown;
}

constexpr EKeyModifierFlags key_code_to_mod_flag(EKeyCode key) noexcept
{
    switch (key) {
        case EKeyCode::LeftShift:
        case EKeyCode::RightShift: { return EKeyModifierFlags::Shift; }
        case EKeyCode::LeftControl:
        case EKeyCode::RightControl: { return EKeyModifierFlags::Control; }
        case EKeyCode::LeftAlt:
        case EKeyCode::RightAlt: { return EKeyModifierFlags::Alt; }
        case EKeyCode::LeftSuper:
        case EKeyCode::RightSuper: { return EKeyModifierFlags::Super; }
        default: { return EKeyModifierFlags::None; }
    }
}

} // namespace lcf::win::details::platform::linux_detail

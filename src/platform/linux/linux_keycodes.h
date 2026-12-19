#pragma once

#include <window/declarations/enums.h>

#include <array>
#include <cstdint>

#include <linux/input-event-codes.h>

namespace lcf::win::details::platform::linux_detail {

consteval std::array<KeyCode, 256> make_evdev_key_table() noexcept
{
    std::array<KeyCode, 256> table {};
    table[KEY_ESC] = KeyCode::eEscape;
    table[KEY_1] = KeyCode::eDigit1; table[KEY_2] = KeyCode::eDigit2; table[KEY_3] = KeyCode::eDigit3;
    table[KEY_4] = KeyCode::eDigit4; table[KEY_5] = KeyCode::eDigit5; table[KEY_6] = KeyCode::eDigit6;
    table[KEY_7] = KeyCode::eDigit7; table[KEY_8] = KeyCode::eDigit8; table[KEY_9] = KeyCode::eDigit9;
    table[KEY_0] = KeyCode::eDigit0;
    table[KEY_MINUS] = KeyCode::eMinus; table[KEY_EQUAL] = KeyCode::eEqual;
    table[KEY_BACKSPACE] = KeyCode::eBackspace; table[KEY_TAB] = KeyCode::eTab;
    table[KEY_Q] = KeyCode::eQ; table[KEY_W] = KeyCode::eW; table[KEY_E] = KeyCode::eE;
    table[KEY_R] = KeyCode::eR; table[KEY_T] = KeyCode::eT; table[KEY_Y] = KeyCode::eY;
    table[KEY_U] = KeyCode::eU; table[KEY_I] = KeyCode::eI; table[KEY_O] = KeyCode::eO;
    table[KEY_P] = KeyCode::eP; table[KEY_LEFTBRACE] = KeyCode::eLeftBracket;
    table[KEY_RIGHTBRACE] = KeyCode::eRightBracket; table[KEY_ENTER] = KeyCode::eEnter;
    table[KEY_LEFTCTRL] = KeyCode::eLeftControl;
    table[KEY_A] = KeyCode::eA; table[KEY_S] = KeyCode::eS; table[KEY_D] = KeyCode::eD;
    table[KEY_F] = KeyCode::eF; table[KEY_G] = KeyCode::eG; table[KEY_H] = KeyCode::eH;
    table[KEY_J] = KeyCode::eJ; table[KEY_K] = KeyCode::eK; table[KEY_L] = KeyCode::eL;
    table[KEY_SEMICOLON] = KeyCode::eSemicolon; table[KEY_APOSTROPHE] = KeyCode::eApostrophe;
    table[KEY_GRAVE] = KeyCode::eGrave; table[KEY_LEFTSHIFT] = KeyCode::eLeftShift;
    table[KEY_BACKSLASH] = KeyCode::eBackslash;
    table[KEY_Z] = KeyCode::eZ; table[KEY_X] = KeyCode::eX; table[KEY_C] = KeyCode::eC;
    table[KEY_V] = KeyCode::eV; table[KEY_B] = KeyCode::eB; table[KEY_N] = KeyCode::eN;
    table[KEY_M] = KeyCode::eM; table[KEY_COMMA] = KeyCode::eComma; table[KEY_DOT] = KeyCode::ePeriod;
    table[KEY_SLASH] = KeyCode::eSlash; table[KEY_RIGHTSHIFT] = KeyCode::eRightShift;
    table[KEY_KPASTERISK] = KeyCode::eKpMultiply; table[KEY_LEFTALT] = KeyCode::eLeftAlt;
    table[KEY_SPACE] = KeyCode::eSpace; table[KEY_CAPSLOCK] = KeyCode::eCapsLock;
    table[KEY_F1] = KeyCode::eF1; table[KEY_F2] = KeyCode::eF2; table[KEY_F3] = KeyCode::eF3;
    table[KEY_F4] = KeyCode::eF4; table[KEY_F5] = KeyCode::eF5; table[KEY_F6] = KeyCode::eF6;
    table[KEY_F7] = KeyCode::eF7; table[KEY_F8] = KeyCode::eF8; table[KEY_F9] = KeyCode::eF9;
    table[KEY_F10] = KeyCode::eF10; table[KEY_NUMLOCK] = KeyCode::eNumLock;
    table[KEY_SCROLLLOCK] = KeyCode::eScrollLock;
    table[KEY_KP7] = KeyCode::eKp7; table[KEY_KP8] = KeyCode::eKp8; table[KEY_KP9] = KeyCode::eKp9;
    table[KEY_KPMINUS] = KeyCode::eKpSubtract;
    table[KEY_KP4] = KeyCode::eKp4; table[KEY_KP5] = KeyCode::eKp5; table[KEY_KP6] = KeyCode::eKp6;
    table[KEY_KPPLUS] = KeyCode::eKpAdd;
    table[KEY_KP1] = KeyCode::eKp1; table[KEY_KP2] = KeyCode::eKp2; table[KEY_KP3] = KeyCode::eKp3;
    table[KEY_KP0] = KeyCode::eKp0; table[KEY_KPDOT] = KeyCode::eKpDecimal;
    table[KEY_F11] = KeyCode::eF11; table[KEY_F12] = KeyCode::eF12;
    table[KEY_KPENTER] = KeyCode::eKpEnter; table[KEY_RIGHTCTRL] = KeyCode::eRightControl;
    table[KEY_KPSLASH] = KeyCode::eKpDivide; table[KEY_SYSRQ] = KeyCode::ePrintScreen;
    table[KEY_RIGHTALT] = KeyCode::eRightAlt; table[KEY_HOME] = KeyCode::eHome;
    table[KEY_UP] = KeyCode::eUp; table[KEY_PAGEUP] = KeyCode::ePageUp;
    table[KEY_LEFT] = KeyCode::eLeft; table[KEY_RIGHT] = KeyCode::eRight;
    table[KEY_END] = KeyCode::eEnd; table[KEY_DOWN] = KeyCode::eDown;
    table[KEY_PAGEDOWN] = KeyCode::ePageDown; table[KEY_INSERT] = KeyCode::eInsert;
    table[KEY_DELETE] = KeyCode::eDelete; table[KEY_KPEQUAL] = KeyCode::eKpEqual;
    table[KEY_PAUSE] = KeyCode::ePause;
    table[KEY_LEFTMETA] = KeyCode::eLeftSuper; table[KEY_RIGHTMETA] = KeyCode::eRightSuper;
    table[KEY_COMPOSE] = KeyCode::eMenu;
    table[KEY_F13] = KeyCode::eF13; table[KEY_F14] = KeyCode::eF14; table[KEY_F15] = KeyCode::eF15;
    table[KEY_F16] = KeyCode::eF16; table[KEY_F17] = KeyCode::eF17; table[KEY_F18] = KeyCode::eF18;
    table[KEY_F19] = KeyCode::eF19; table[KEY_F20] = KeyCode::eF20; table[KEY_F21] = KeyCode::eF21;
    table[KEY_F22] = KeyCode::eF22; table[KEY_F23] = KeyCode::eF23; table[KEY_F24] = KeyCode::eF24;
    return table;
}

inline constexpr auto k_evdev_key_table = make_evdev_key_table();

constexpr KeyCode evdev_to_key_code(std::uint32_t evdev_code) noexcept
{
    if (evdev_code < k_evdev_key_table.size()) { return k_evdev_key_table[evdev_code]; }
    return KeyCode::eUnknown;
}

constexpr KeyModifierFlags key_code_to_mod_flag(KeyCode key) noexcept
{
    switch (key) {
        case KeyCode::eLeftShift:
        case KeyCode::eRightShift: { return KeyModifierFlags::eShift; }
        case KeyCode::eLeftControl:
        case KeyCode::eRightControl: { return KeyModifierFlags::eControl; }
        case KeyCode::eLeftAlt:
        case KeyCode::eRightAlt: { return KeyModifierFlags::eAlt; }
        case KeyCode::eLeftSuper:
        case KeyCode::eRightSuper: { return KeyModifierFlags::eSuper; }
        default: { return KeyModifierFlags::eNone; }
    }
}

} // namespace lcf::win::details::platform::linux_detail

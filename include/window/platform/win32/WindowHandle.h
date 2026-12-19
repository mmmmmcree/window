#pragma once

#include <window/config/macros.h>

LCF_WINDOW_EXPORT
namespace lcf::win::platform {

struct WindowHandle
{
    constexpr bool operator==(const WindowHandle &) const noexcept = default;
    constexpr explicit operator bool() const noexcept { return this->isValid(); }
    constexpr bool isValid() const noexcept { return m_hwnd != nullptr; }
    constexpr void * getHInstance() const noexcept { return m_hinstance; }
    constexpr void * getHwnd() const noexcept { return m_hwnd; }

    void * m_hinstance = nullptr;
    void * m_hwnd = nullptr;
};

constexpr bool is_valid(const WindowHandle & handle) noexcept { return handle.isValid(); }

} // namespace lcf::win::platform

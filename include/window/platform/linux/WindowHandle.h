#pragma once

#include <window/config/macros.h>

#include <cstdint>
#include <variant>

LCF_WINDOW_EXPORT
namespace lcf::win::platform {

struct XcbWindowHandle
{
    constexpr bool operator==(const XcbWindowHandle &) const noexcept = default;
    constexpr explicit operator bool() const noexcept { return this->isValid(); }
    constexpr bool isValid() const noexcept { return m_connection != nullptr and m_window != 0u; }
    constexpr void * getConnection() const noexcept { return m_connection; }
    constexpr std::uint32_t getWindow() const noexcept { return m_window; }

    void * m_connection = nullptr;
    std::uint32_t m_window = 0u;
};

struct WaylandWindowHandle
{
    constexpr bool operator==(const WaylandWindowHandle &) const noexcept = default;
    constexpr explicit operator bool() const noexcept { return this->isValid(); }
    constexpr bool isValid() const noexcept { return m_display != nullptr and m_surface != nullptr; }
    constexpr void * getDisplay() const noexcept { return m_display; }
    constexpr void * getSurface() const noexcept { return m_surface; }

    void * m_display = nullptr;
    void * m_surface = nullptr;
};

using WindowHandle = std::variant<XcbWindowHandle, WaylandWindowHandle>;

constexpr bool is_valid(const WindowHandle & handle) noexcept
{ return std::visit([](const auto & native) noexcept { return native.isValid(); }, handle); }

} // namespace lcf::win::platform

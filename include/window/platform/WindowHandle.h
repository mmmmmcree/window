#pragma once

#include <window/config/macros.h>

#include <cstdint>
#if defined(__linux__)
#include <variant>
#endif

LCF_WINDOW_EXPORT
namespace lcf::win::platform {

#if defined(_WIN32)

struct WindowHandle
{
    [[nodiscard]] constexpr bool operator==(const WindowHandle &) const noexcept = default;
    [[nodiscard]] constexpr explicit operator bool() const noexcept { return this->isValid(); }
    [[nodiscard]] constexpr bool isValid() const noexcept { return m_hwnd != nullptr; }
    [[nodiscard]] constexpr void * getHInstance() const noexcept { return m_hinstance; }
    [[nodiscard]] constexpr void * getHwnd() const noexcept { return m_hwnd; }

    void * m_hinstance = nullptr;
    void * m_hwnd = nullptr;
};

[[nodiscard]] constexpr bool is_valid(const WindowHandle & handle) noexcept { return handle.isValid(); }

#elif defined(__APPLE__)

struct WindowHandle
{
    [[nodiscard]] constexpr bool operator==(const WindowHandle &) const noexcept = default;
    [[nodiscard]] constexpr explicit operator bool() const noexcept { return this->isValid(); }
    [[nodiscard]] constexpr bool isValid() const noexcept { return m_ns_window != nullptr; }
    [[nodiscard]] constexpr const void * getLayer() const noexcept { return m_layer; }
    [[nodiscard]] constexpr void * getNsWindow() const noexcept { return m_ns_window; }
    [[nodiscard]] constexpr void * getNsView() const noexcept { return m_ns_view; }

    const void * m_layer = nullptr; // CAMetalLayer*
    void * m_ns_window = nullptr; // NSWindow*
    void * m_ns_view = nullptr; // NSView*
};

[[nodiscard]] constexpr bool is_valid(const WindowHandle & handle) noexcept { return handle.isValid(); }

#elif defined(__linux__)

struct XcbWindowHandle
{
    [[nodiscard]] constexpr bool operator==(const XcbWindowHandle &) const noexcept = default;
    [[nodiscard]] constexpr explicit operator bool() const noexcept { return this->isValid(); }
    [[nodiscard]] constexpr bool isValid() const noexcept { return m_connection != nullptr and m_window != 0u; }
    [[nodiscard]] constexpr void * getConnection() const noexcept { return m_connection; }
    [[nodiscard]] constexpr std::uint32_t getWindow() const noexcept { return m_window; }

    void * m_connection = nullptr;
    std::uint32_t m_window = 0u;
};

struct WaylandWindowHandle
{
    [[nodiscard]] constexpr bool operator==(const WaylandWindowHandle &) const noexcept = default;
    [[nodiscard]] constexpr explicit operator bool() const noexcept { return this->isValid(); }
    [[nodiscard]] constexpr bool isValid() const noexcept { return m_display != nullptr and m_surface != nullptr; }
    [[nodiscard]] constexpr void * getDisplay() const noexcept { return m_display; }
    [[nodiscard]] constexpr void * getSurface() const noexcept { return m_surface; }

    void * m_display = nullptr;
    void * m_surface = nullptr;
};

using WindowHandle = std::variant<XcbWindowHandle, WaylandWindowHandle>;

[[nodiscard]] constexpr bool is_valid(const WindowHandle & handle) noexcept
{ return std::visit([](const auto & h) noexcept { return h.isValid(); }, handle); }

#else

struct WindowHandle
{
    [[nodiscard]] constexpr bool operator==(const WindowHandle &) const noexcept = default;
    [[nodiscard]] constexpr explicit operator bool() const noexcept { return false; }
    [[nodiscard]] constexpr bool isValid() const noexcept { return false; }
};

[[nodiscard]] constexpr bool is_valid(const WindowHandle &) noexcept { return false; }

#endif

} // namespace lcf::win::platform

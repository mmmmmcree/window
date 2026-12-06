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
    constexpr bool operator==(const WindowHandle &) const noexcept = default;
    constexpr explicit operator bool() const noexcept { return this->isValid(); }
    constexpr bool isValid() const noexcept { return m_hwnd != nullptr; }
    constexpr void * getHInstance() const noexcept { return m_hinstance; }
    constexpr void * getHwnd() const noexcept { return m_hwnd; }

    void * m_hinstance = nullptr;
    void * m_hwnd = nullptr;
};

constexpr bool is_valid(const WindowHandle & handle) noexcept { return handle.isValid(); }

#elif defined(__APPLE__)

struct WindowHandle
{
    constexpr bool operator==(const WindowHandle &) const noexcept = default;
    constexpr explicit operator bool() const noexcept { return this->isValid(); }
    constexpr bool isValid() const noexcept { return m_ns_window != nullptr; }
    constexpr const void * getLayer() const noexcept { return m_layer; }
    constexpr void * getNsWindow() const noexcept { return m_ns_window; }
    constexpr void * getNsView() const noexcept { return m_ns_view; }

    const void * m_layer = nullptr; // CAMetalLayer*
    void * m_ns_window = nullptr; // NSWindow*
    void * m_ns_view = nullptr; // NSView*
};

constexpr bool is_valid(const WindowHandle & handle) noexcept { return handle.isValid(); }

#elif defined(__linux__)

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
{ return std::visit([](const auto & h) noexcept { return h.isValid(); }, handle); }

#else

struct WindowHandle
{
    constexpr bool operator==(const WindowHandle &) const noexcept = default;
    constexpr explicit operator bool() const noexcept { return false; }
    constexpr bool isValid() const noexcept { return false; }
};

constexpr bool is_valid(const WindowHandle &) noexcept { return false; }

#endif

} // namespace lcf::win::platform

#pragma once

#include <window/config/macros.h>

#include <cstdint>
#include <variant>

LCF_WINDOW_EXPORT
namespace lcf::win {

namespace win32 {
struct WindowHandle
{
    constexpr void * getHInstance() const noexcept { return m_hinstance; }
    constexpr void * getHwnd() const noexcept { return m_hwnd; }
    constexpr bool operator==(const WindowHandle &) const noexcept = default;

    void * m_hinstance = nullptr;
    void * m_hwnd = nullptr;
};
} // namespace win32

namespace xcb {
struct WindowHandle
{
    constexpr void * getConnection() const noexcept { return m_connection; }
    constexpr std::uint32_t getWindow() const noexcept { return m_window; }
    constexpr bool operator==(const WindowHandle &) const noexcept = default;

    void * m_connection = nullptr;
    std::uint32_t m_window = 0;
};
} // namespace xcb

namespace xlib {
struct WindowHandle
{
    constexpr void * getDisplay() const noexcept { return m_display; }
    constexpr std::uint64_t getWindow() const noexcept { return m_window; }
    constexpr bool operator==(const WindowHandle &) const noexcept = default;

    void * m_display = nullptr;
    std::uint64_t m_window = 0;
};
} // namespace xlib

namespace wayland {
struct WindowHandle
{
    constexpr void * getDisplay() const noexcept { return m_display; }
    constexpr void * getSurface() const noexcept { return m_surface; }
    constexpr bool operator==(const WindowHandle &) const noexcept = default;

    void * m_display = nullptr;
    void * m_surface = nullptr;
};
} // namespace wayland

namespace metal {
struct WindowHandle
{
    constexpr const void * getLayer() const noexcept { return m_layer; }
    constexpr void * getNsWindow() const noexcept { return m_ns_window; }
    constexpr void * getNsView() const noexcept { return m_ns_view; }
    constexpr bool operator==(const WindowHandle &) const noexcept = default;

    const void * m_layer = nullptr; // CAMetalLayer*
    void * m_ns_window = nullptr; // NSWindow*
    void * m_ns_view = nullptr; // NSView*
};
} // namespace metal

using WindowHandle = std::variant<
    win32::WindowHandle,
    xcb::WindowHandle,
    xlib::WindowHandle,
    wayland::WindowHandle,
    metal::WindowHandle>;

} // namespace lcf::win

#pragma once

#include <window/config/macros.h>

#include <cstdint>
#include <variant>

LCF_WINDOW_EXPORT
namespace lcf::win {

namespace win32 {

struct WindowHandle
{
    void * m_hinstance = nullptr;
    void * m_hwnd = nullptr;

    constexpr bool operator==(const WindowHandle &) const noexcept = default;
};

} // namespace win32

namespace xcb {

struct WindowHandle
{
    void * m_connection = nullptr;
    std::uint32_t m_window = 0;

    constexpr bool operator==(const WindowHandle &) const noexcept = default;
};

} // namespace xcb

namespace xlib {

struct WindowHandle
{
    void * m_display = nullptr;
    std::uint64_t m_window = 0;

    constexpr bool operator==(const WindowHandle &) const noexcept = default;
};

} // namespace xlib

namespace wayland {

struct WindowHandle
{
    void * m_display = nullptr;
    void * m_surface = nullptr;

    constexpr bool operator==(const WindowHandle &) const noexcept = default;
};

} // namespace wayland

namespace metal {

struct WindowHandle
{
    const void * m_layer = nullptr;     // CAMetalLayer* (primary handle for Vulkan / Metal / WebGPU)
    void * m_ns_window = nullptr;       // NSWindow* (optional Cocoa interop)
    void * m_ns_view = nullptr;         // NSView* (optional Cocoa interop)

    constexpr bool operator==(const WindowHandle &) const noexcept = default;
};

} // namespace metal

using WindowHandle = std::variant<
    win32::WindowHandle,
    xcb::WindowHandle,
    xlib::WindowHandle,
    wayland::WindowHandle,
    metal::WindowHandle>;

} // namespace lcf::win

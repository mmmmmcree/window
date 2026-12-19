#pragma once

#include <window/config/macros.h>

LCF_WINDOW_EXPORT
namespace lcf::win::platform {

struct WindowHandle
{
    constexpr bool operator==(const WindowHandle &) const noexcept = default;
    constexpr explicit operator bool() const noexcept { return this->isValid(); }
    constexpr bool isValid() const noexcept { return m_ns_window != nullptr; }
    constexpr const void * getMetalLayer() const noexcept { return m_metal_layer; }
    constexpr void * getNsWindow() const noexcept { return m_ns_window; }
    constexpr void * getNsView() const noexcept { return m_ns_view; }

    const void * m_metal_layer = nullptr; // CAMetalLayer*
    void * m_ns_window = nullptr; // NSWindow*
    void * m_ns_view = nullptr; // NSView*
};

constexpr bool is_valid(const WindowHandle & handle) noexcept { return handle.isValid(); }

} // namespace lcf::win::platform

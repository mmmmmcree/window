#pragma once

#include <window/config/macros.h>
#include <window/declarations/enums.h>
#include <window/declarations/structs.h>
#include <window/export.h>
#include <window/platform/WindowHandle.h>

#include <cstdint>
#include <memory>
#include <string_view>
#include <system_error>

LCF_WINDOW_EXPORT
namespace lcf::win {

namespace details {
struct DisplayImpl;
class DisplayCore;
} // namespace details

// Graphics API surfaces/swapchains created from getNativeHandle() must be destroyed before Window/Display.
// Mutators require the owning Display thread (errc::wrong_thread otherwise); queries are thread-safe.
class Window
{
    friend class details::DisplayCore;
public:
    LCF_WINDOW_API ~Window() noexcept;
    Window() noexcept = default;
    Window(const Window &) = delete;
    LCF_WINDOW_API Window(Window && other) noexcept;
    Window & operator=(const Window &) = delete;
    LCF_WINDOW_API Window & operator=(Window && other) noexcept;
    [[nodiscard]] LCF_WINDOW_API explicit operator bool() const noexcept;
public:
    [[nodiscard]] WindowId getId() const noexcept { return m_id; }
    [[nodiscard]] LCF_WINDOW_API platform::WindowHandle getNativeHandle() const noexcept;
    [[nodiscard]] LCF_WINDOW_API WindowStateSnapshot getStateSnapshot() const noexcept;
    [[nodiscard]] LCF_WINDOW_API PixelSize getPixelSize() const noexcept;
    [[nodiscard]] LCF_WINDOW_API LogicalSize getLogicalSize() const noexcept;
    [[nodiscard]] LCF_WINDOW_API Position getPosition() const noexcept;
    [[nodiscard]] LCF_WINDOW_API ContentScale getContentScale() const noexcept;
    [[nodiscard]] LCF_WINDOW_API std::uint64_t getResizeEpoch() const noexcept;
    [[nodiscard]] LCF_WINDOW_API CursorMode getCursorMode() const noexcept;
    [[nodiscard]] LCF_WINDOW_API bool isVisible() const noexcept;
    [[nodiscard]] LCF_WINDOW_API bool isFocused() const noexcept;
    [[nodiscard]] LCF_WINDOW_API bool isMinimized() const noexcept;
    [[nodiscard]] LCF_WINDOW_API bool isMaximized() const noexcept;
    [[nodiscard]] LCF_WINDOW_API bool isFullscreen() const noexcept;
    [[nodiscard]] LCF_WINDOW_API bool isCloseRequested() const noexcept;
    [[nodiscard]] LCF_WINDOW_API std::error_code show() noexcept;
    [[nodiscard]] LCF_WINDOW_API std::error_code hide() noexcept;
    [[nodiscard]] LCF_WINDOW_API std::error_code focus() noexcept;
    [[nodiscard]] LCF_WINDOW_API std::error_code setTitle(std::string_view utf8_title) noexcept;
    [[nodiscard]] LCF_WINDOW_API std::error_code setLogicalSize(LogicalSize size) noexcept;
    [[nodiscard]] LCF_WINDOW_API std::error_code setPosition(Position position) noexcept;
    [[nodiscard]] LCF_WINDOW_API std::error_code setWindowMode(WindowMode mode) noexcept;
    [[nodiscard]] LCF_WINDOW_API std::error_code setResizable(bool resizable) noexcept;
    [[nodiscard]] LCF_WINDOW_API std::error_code setBorderless(bool borderless) noexcept;
    [[nodiscard]] LCF_WINDOW_API std::error_code setCursorMode(CursorMode mode) noexcept;
    [[nodiscard]] LCF_WINDOW_API std::error_code destroy() noexcept;
private:
    Window(std::weak_ptr<details::DisplayImpl> display_impl_wp, std::uint32_t slot_index, WindowId id) noexcept :
        m_display_impl_wp(std::move(display_impl_wp)), m_slot_index(slot_index), m_id(id) {}
private:
    std::weak_ptr<details::DisplayImpl> m_display_impl_wp {};
    std::uint32_t m_slot_index = 0;
    WindowId m_id = WindowId::eInvalid;
};

} // namespace lcf::win

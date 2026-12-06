#pragma once

#include <window/WindowHandle.h>
#include <window/config/macros.h>
#include <window/declarations/enums.h>
#include <window/declarations/structs.h>
#include <window/export.h>

#include <cstdint>
#include <expected>
#include <memory>
#include <string_view>
#include <system_error>

LCF_WINDOW_EXPORT
namespace lcf::win {

class Display;

namespace details {
struct DisplayImpl;
} // namespace details

// RAII window handle owned by a Display.
// - Read-only state queries and getNativeHandle() are thread-safe (safe from render / async worker threads).
// - Mutating methods must be called on the owning Display's thread (returns errc::wrong_thread otherwise).
// - Graphics API surfaces / swapchains created from getNativeHandle() must be destroyed before Window / Display.
class Window
{
    friend class Display;
public:
    LCF_WINDOW_API ~Window() noexcept;
    Window() noexcept = default;
    Window(const Window &) = delete;
    LCF_WINDOW_API Window(Window && other) noexcept;
    Window & operator=(const Window &) = delete;
    LCF_WINDOW_API Window & operator=(Window && other) noexcept;
public:
    LCF_WINDOW_API explicit operator bool() const noexcept;
    WindowId getId() const noexcept { return m_id; }

    // Thread-safe queries (lock-free torn-free snapshot; safe to call from render threads).
    LCF_WINDOW_API std::expected<WindowHandle, std::error_code> getNativeHandle() const noexcept;
    LCF_WINDOW_API WindowStateSnapshot getStateSnapshot() const noexcept;
    LCF_WINDOW_API PixelSize getPixelSize() const noexcept;
    LCF_WINDOW_API LogicalSize getLogicalSize() const noexcept;
    LCF_WINDOW_API Position getPosition() const noexcept;
    LCF_WINDOW_API ContentScale getContentScale() const noexcept;
    LCF_WINDOW_API std::uint64_t getResizeEpoch() const noexcept;
    LCF_WINDOW_API CursorMode getCursorMode() const noexcept;
    LCF_WINDOW_API bool isVisible() const noexcept;
    LCF_WINDOW_API bool isFocused() const noexcept;
    LCF_WINDOW_API bool isMinimized() const noexcept;
    LCF_WINDOW_API bool isMaximized() const noexcept;
    LCF_WINDOW_API bool isFullscreen() const noexcept;
    LCF_WINDOW_API bool isCloseRequested() const noexcept;

    // Owner-thread mutations.
    LCF_WINDOW_API std::error_code show() noexcept;
    LCF_WINDOW_API std::error_code hide() noexcept;
    LCF_WINDOW_API std::error_code focus() noexcept;
    LCF_WINDOW_API std::error_code setTitle(std::string_view utf8_title) noexcept;
    LCF_WINDOW_API std::error_code setLogicalSize(LogicalSize size) noexcept;
    LCF_WINDOW_API std::error_code setPosition(Position position) noexcept;
    LCF_WINDOW_API std::error_code setWindowMode(WindowMode mode) noexcept;
    LCF_WINDOW_API std::error_code setResizable(bool resizable) noexcept;
    LCF_WINDOW_API std::error_code setBorderless(bool borderless) noexcept;
    LCF_WINDOW_API std::error_code setCursorMode(CursorMode mode) noexcept;
    LCF_WINDOW_API std::error_code destroy() noexcept;
private:
    Window(std::weak_ptr<details::DisplayImpl> display_wp, std::uint32_t slot_index, WindowId id) noexcept :
        m_display_wp(std::move(display_wp)), m_slot_index(slot_index), m_id(id) {}
private:
    std::weak_ptr<details::DisplayImpl> m_display_wp {};
    std::uint32_t m_slot_index = 0;
    WindowId m_id {};
};

} // namespace lcf::win

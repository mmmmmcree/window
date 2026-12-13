#pragma once

#include <window/config/macros.h>
#include <window/declarations/concepts.h>
#include <window/declarations/enums.h>
#include <window/declarations/structs.h>
#include <window/details/DisplayHandle.h>
#include <window/platform/WindowHandle.h>

#include <cstdint>
#include <string_view>
#include <system_error>
#include <utility>

LCF_WINDOW_EXPORT
namespace lcf::win {

// Graphics API surfaces/swapchains created from getNativeHandle() must be destroyed before Window/Display.
// Mutators require the owning Display thread (errc::wrong_thread otherwise); queries are thread-safe.
class Window
{
    template <event_type_c EventT>
    friend class BasicDisplay;
public:
    ~Window() noexcept { (void)this->destroy(); }
    Window() noexcept = default;
    Window(const Window &) = delete;
    Window(Window && other) noexcept :
        m_display_handle(std::move(other.m_display_handle)),
        m_slot_index(std::exchange(other.m_slot_index, 0u)),
        m_id(std::exchange(other.m_id, WindowId::eInvalid)),
        m_native_handle(std::exchange(other.m_native_handle, {})) {}
    Window & operator=(const Window &) = delete;
    Window & operator=(Window && other) noexcept
    {
        if (this != &other) {
            (void)this->destroy();
            m_display_handle = std::move(other.m_display_handle);
            m_slot_index = std::exchange(other.m_slot_index, 0u);
            m_id = std::exchange(other.m_id, WindowId::eInvalid);
            m_native_handle = std::exchange(other.m_native_handle, {});
        }
        return *this;
    }
    [[nodiscard]] explicit operator bool() const noexcept { return m_display_handle.isWindowAlive(m_slot_index, m_id); }
public:
    [[nodiscard]] WindowId getId() const noexcept { return m_id; }
    [[nodiscard]] platform::WindowHandle getNativeHandle() const noexcept { return static_cast<bool>(*this) ? m_native_handle : platform::WindowHandle {}; }
    [[nodiscard]] WindowStateSnapshot getStateSnapshot() const noexcept { return m_display_handle.getWindowState(m_slot_index, m_id); }
    [[nodiscard]] PixelSize getPixelSize() const noexcept { return this->getStateSnapshot().getPixelSize(); }
    [[nodiscard]] LogicalSize getLogicalSize() const noexcept { return this->getStateSnapshot().getLogicalSize(); }
    [[nodiscard]] Position getPosition() const noexcept { return this->getStateSnapshot().getPosition(); }
    [[nodiscard]] ContentScale getContentScale() const noexcept { return this->getStateSnapshot().getScale(); }
    [[nodiscard]] std::uint64_t getResizeEpoch() const noexcept { return this->getStateSnapshot().getResizeEpoch(); }
    [[nodiscard]] CursorMode getCursorMode() const noexcept { return this->getStateSnapshot().getCursorMode(); }
    [[nodiscard]] bool isVisible() const noexcept { return this->getStateSnapshot().isVisible(); }
    [[nodiscard]] bool isFocused() const noexcept { return this->getStateSnapshot().isFocused(); }
    [[nodiscard]] bool isMinimized() const noexcept { return this->getStateSnapshot().isMinimized(); }
    [[nodiscard]] bool isMaximized() const noexcept { return this->getStateSnapshot().isMaximized(); }
    [[nodiscard]] bool isFullscreen() const noexcept { return this->getStateSnapshot().isFullscreen(); }
    [[nodiscard]] bool isCloseRequested() const noexcept { return this->getStateSnapshot().isCloseRequested(); }
    [[nodiscard]] std::error_code show() noexcept { return m_display_handle.showWindow(m_slot_index, m_id); }
    [[nodiscard]] std::error_code hide() noexcept { return m_display_handle.hideWindow(m_slot_index, m_id); }
    [[nodiscard]] std::error_code focus() noexcept { return m_display_handle.focusWindow(m_slot_index, m_id); }
    [[nodiscard]] std::error_code setTitle(std::string_view utf8_title) noexcept { return m_display_handle.setWindowTitle(m_slot_index, m_id, utf8_title); }
    [[nodiscard]] std::error_code setLogicalSize(LogicalSize size) noexcept { return m_display_handle.setWindowLogicalSize(m_slot_index, m_id, size); }
    [[nodiscard]] std::error_code setPosition(Position position) noexcept { return m_display_handle.setWindowPosition(m_slot_index, m_id, position); }
    [[nodiscard]] std::error_code setWindowMode(WindowMode mode) noexcept { return m_display_handle.setWindowMode(m_slot_index, m_id, mode); }
    [[nodiscard]] std::error_code setResizable(bool resizable) noexcept { return m_display_handle.setWindowResizable(m_slot_index, m_id, resizable); }
    [[nodiscard]] std::error_code setBorderless(bool borderless) noexcept { return m_display_handle.setWindowBorderless(m_slot_index, m_id, borderless); }
    [[nodiscard]] std::error_code setCursorMode(CursorMode mode) noexcept { return m_display_handle.setWindowCursorMode(m_slot_index, m_id, mode); }
    [[nodiscard]] std::error_code destroy() noexcept
    {
        if (not is_valid(m_id)) { return {}; }
        const auto ec = m_display_handle.destroyWindow(m_slot_index, m_id);
        if (not ec) {
            m_id = WindowId::eInvalid;
            m_slot_index = 0u;
            m_native_handle = {};
            m_display_handle = {};
        }
        return ec;
    }
private:
    Window(details::DisplayHandle display_handle, details::CreatedWindow created) noexcept :
        m_display_handle(std::move(display_handle)),
        m_slot_index(created.m_slot_index),
        m_id(created.m_id),
        m_native_handle(created.m_native_handle) {}
private:
    details::DisplayHandle m_display_handle {};
    std::uint32_t m_slot_index = 0;
    WindowId m_id = WindowId::eInvalid;
    platform::WindowHandle m_native_handle {};
};

} // namespace lcf::win

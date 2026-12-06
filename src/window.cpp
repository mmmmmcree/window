#include <window/window.h>

#include "internal/DisplayImpl.h"

#include <utility>

namespace lcf::win {

int version() noexcept
{
    return 1;
}

Window::~Window() noexcept
{
    (void)this->destroy();
}

Window::Window(Window && other) noexcept :
    m_display_wp(std::move(other.m_display_wp)),
    m_slot_index(std::exchange(other.m_slot_index, 0u)),
    m_id(std::exchange(other.m_id, WindowId {})) {}

Window & Window::operator=(Window && other) noexcept
{
    if (this != &other) {
        (void)this->destroy();
        m_display_wp = std::move(other.m_display_wp);
        m_slot_index = std::exchange(other.m_slot_index, 0u);
        m_id = std::exchange(other.m_id, WindowId {});
    }
    return *this;
}

Window::operator bool() const noexcept
{
    if (not m_id) { return false; }
    const auto display_sp = m_display_wp.lock();
    return display_sp and display_sp->findLiveSlot(m_slot_index, m_id) != nullptr;
}

std::expected<WindowHandle, std::error_code> Window::getNativeHandle() const noexcept
{
    const auto display_sp = m_display_wp.lock();
    if (not display_sp) { return std::unexpected(make_error_code(errc::window_not_created)); }
    const auto * slot_p = display_sp->findLiveSlot(m_slot_index, m_id);
    if (not slot_p) { return std::unexpected(make_error_code(errc::window_not_created)); }
    return slot_p->m_native_handle;
}

WindowStateSnapshot Window::getStateSnapshot() const noexcept
{
    const auto display_sp = m_display_wp.lock();
    if (not display_sp) { return {}; }
    const auto * slot_p = display_sp->findLiveSlot(m_slot_index, m_id);
    if (not slot_p) { return {}; }
    return slot_p->m_state.load();
}

PixelSize Window::getPixelSize() const noexcept { return this->getStateSnapshot().m_pixel_size; }
LogicalSize Window::getLogicalSize() const noexcept { return this->getStateSnapshot().m_logical_size; }
Position Window::getPosition() const noexcept { return this->getStateSnapshot().m_position; }
ContentScale Window::getContentScale() const noexcept { return this->getStateSnapshot().m_scale; }
std::uint64_t Window::getResizeEpoch() const noexcept { return this->getStateSnapshot().m_resize_epoch; }
CursorMode Window::getCursorMode() const noexcept { return this->getStateSnapshot().m_cursor_mode; }
bool Window::isVisible() const noexcept { return this->getStateSnapshot().m_visible; }
bool Window::isFocused() const noexcept { return this->getStateSnapshot().m_focused; }
bool Window::isMinimized() const noexcept { return this->getStateSnapshot().m_minimized; }
bool Window::isMaximized() const noexcept { return this->getStateSnapshot().m_maximized; }
bool Window::isFullscreen() const noexcept { return this->getStateSnapshot().m_fullscreen; }
bool Window::isCloseRequested() const noexcept { return this->getStateSnapshot().m_close_requested; }

namespace {

template <typename Fn>
std::error_code mutate_window(
    const std::weak_ptr<details::DisplayImpl> & display_wp,
    std::uint32_t slot_index,
    WindowId id,
    Fn && fn) noexcept
{
    const auto display_sp = display_wp.lock();
    if (not display_sp) { return make_error_code(errc::window_not_created); }
    if (not display_sp->isOwnerThread()) { return make_error_code(errc::wrong_thread); }
    auto * slot_p = display_sp->findLiveSlot(slot_index, id);
    if (not slot_p) { return make_error_code(errc::window_not_created); }
    return fn(display_sp->m_platform, slot_p->m_platform);
}

} // namespace

std::error_code Window::show() noexcept
{
    return mutate_window(m_display_wp, m_slot_index, m_id, [](auto & disp, auto & win) noexcept {
        return platform::window_show(disp, win);
    });
}

std::error_code Window::hide() noexcept
{
    return mutate_window(m_display_wp, m_slot_index, m_id, [](auto & disp, auto & win) noexcept {
        return platform::window_hide(disp, win);
    });
}

std::error_code Window::focus() noexcept
{
    return mutate_window(m_display_wp, m_slot_index, m_id, [](auto & disp, auto & win) noexcept {
        return platform::window_focus(disp, win);
    });
}

std::error_code Window::setTitle(std::string_view utf8_title) noexcept
{
    return mutate_window(m_display_wp, m_slot_index, m_id, [utf8_title](auto & disp, auto & win) noexcept {
        return platform::window_set_title(disp, win, utf8_title);
    });
}

std::error_code Window::setLogicalSize(LogicalSize size) noexcept
{
    if (size.isEmpty()) { return make_error_code(errc::invalid_argument); }
    return mutate_window(m_display_wp, m_slot_index, m_id, [size](auto & disp, auto & win) noexcept {
        return platform::window_set_logical_size(disp, win, size);
    });
}

std::error_code Window::setPosition(Position position) noexcept
{
    return mutate_window(m_display_wp, m_slot_index, m_id, [position](auto & disp, auto & win) noexcept {
        return platform::window_set_position(disp, win, position);
    });
}

std::error_code Window::setWindowMode(WindowMode mode) noexcept
{
    return mutate_window(m_display_wp, m_slot_index, m_id, [mode](auto & disp, auto & win) noexcept {
        return platform::window_set_mode(disp, win, mode);
    });
}

std::error_code Window::setResizable(bool resizable) noexcept
{
    return mutate_window(m_display_wp, m_slot_index, m_id, [resizable](auto & disp, auto & win) noexcept {
        return platform::window_set_resizable(disp, win, resizable);
    });
}

std::error_code Window::setBorderless(bool borderless) noexcept
{
    return mutate_window(m_display_wp, m_slot_index, m_id, [borderless](auto & disp, auto & win) noexcept {
        return platform::window_set_borderless(disp, win, borderless);
    });
}

std::error_code Window::setCursorMode(CursorMode mode) noexcept
{
    return mutate_window(m_display_wp, m_slot_index, m_id, [mode](auto & disp, auto & win) noexcept {
        return platform::window_set_cursor_mode(disp, win, mode);
    });
}

std::error_code Window::destroy() noexcept
{
    if (not m_id) { return {}; }
    const auto display_sp = m_display_wp.lock();
    if (not display_sp) {
        m_id = {};
        m_slot_index = 0u;
        m_display_wp.reset();
        return {};
    }
    const auto ec = display_sp->destroySlot(m_slot_index, m_id);
    if (not ec) {
        m_id = {};
        m_slot_index = 0u;
        m_display_wp.reset();
    }
    return ec;
}

} // namespace lcf::win

#include <window/Window.h>
#include <window/error.h>

#include "internal/DisplayImpl.h"

#include <utility>

namespace lcf::win {

namespace {

template <typename Fn, typename... Args>
std::error_code mutate_window(
    utils::BorrowedHandle<details::DisplayImpl *> display_impl_bh,
    details::WindowSlotIndex slot_index,
    WindowId id,
    Fn fn,
    Args &&... args) noexcept
{
    if (not display_impl_bh) { return make_error_code(errc::window_not_alive); }
    if (not display_impl_bh->isOwnerThread()) { return make_error_code(errc::wrong_thread); }
    auto * slot_p = display_impl_bh->findLiveSlot(slot_index, id);
    if (not slot_p) { return make_error_code(errc::window_not_alive); }
    return fn(display_impl_bh->m_platform_display_storage, slot_p->m_platform_window_storage, std::forward<Args>(args)...);
}

} // namespace

Window::operator bool() const noexcept
{
    return m_display_impl_sh and m_display_impl_sh->findLiveSlot(m_slot_index, m_id) != nullptr;
}

WindowStateSnapshot Window::getStateSnapshot() const noexcept
{
    if (not m_display_impl_sh) { return {}; }
    const auto * slot_p = m_display_impl_sh->findLiveSlot(m_slot_index, m_id);
    if (not slot_p) { return {}; }
    return slot_p->m_state.load();
}

std::error_code Window::show() noexcept
{ return mutate_window(m_display_impl_sh.borrow(), m_slot_index, m_id, &details::platform::window_show); }

std::error_code Window::hide() noexcept
{ return mutate_window(m_display_impl_sh.borrow(), m_slot_index, m_id, &details::platform::window_hide); }

std::error_code Window::focus() noexcept
{ return mutate_window(m_display_impl_sh.borrow(), m_slot_index, m_id, &details::platform::window_focus); }

std::error_code Window::setTitle(std::string_view utf8_title) noexcept
{ return mutate_window(m_display_impl_sh.borrow(), m_slot_index, m_id, &details::platform::window_set_title, utf8_title); }

std::error_code Window::setLogicalSize(LogicalSize size) noexcept
{
    if (size.isEmpty()) { return make_error_code(errc::invalid_argument); }
    return mutate_window(m_display_impl_sh.borrow(), m_slot_index, m_id, &details::platform::window_set_logical_size, size);
}

std::error_code Window::setPosition(Position position) noexcept
{ return mutate_window(m_display_impl_sh.borrow(), m_slot_index, m_id, &details::platform::window_set_position, position); }

std::error_code Window::setMode(WindowMode mode) noexcept
{
    switch (mode) {
        case WindowMode::eWindowed:
        case WindowMode::eMinimized:
        case WindowMode::eMaximized:
        case WindowMode::eFullscreen:
            break;
        default:
            return make_error_code(errc::invalid_argument);
    }
    return mutate_window(m_display_impl_sh.borrow(), m_slot_index, m_id, &details::platform::window_set_mode, mode);
}

std::error_code Window::setResizable(bool resizable) noexcept
{ return mutate_window(m_display_impl_sh.borrow(), m_slot_index, m_id, &details::platform::window_set_resizable, resizable); }

std::error_code Window::setBorderless(bool borderless) noexcept
{ return mutate_window(m_display_impl_sh.borrow(), m_slot_index, m_id, &details::platform::window_set_borderless, borderless); }

std::error_code Window::setCursorMode(CursorMode mode) noexcept
{ return mutate_window(m_display_impl_sh.borrow(), m_slot_index, m_id, &details::platform::window_set_cursor_mode, mode); }

std::error_code Window::destroy() noexcept
{
    if (not m_display_impl_sh) { return {}; }
    const auto ec = m_display_impl_sh->destroySlot(m_slot_index, m_id);
    if (not ec) {
        m_id = WindowId::eInvalid;
        m_slot_index = {};
        m_native_handle = {};
        m_display_impl_sh.reset();
    }
    return ec;
}

} // namespace lcf::win

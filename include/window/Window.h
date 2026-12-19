#pragma once

#include <window/config/macros.h>
#include <window/declarations/enums.h>
#include <window/declarations/structs.h>
#include <window/export.h>
#include <window/platform/WindowHandle.h>
#include <window/utils/handle/SharedHandle.h>

#include <cstdint>
#include <string_view>
#include <system_error>
#include <utility>

LCF_WINDOW_EXPORT
namespace lcf::win::details {

struct DisplayImpl;

enum class WindowSlotIndex : std::uint32_t {};

} // namespace lcf::win::details

LCF_WINDOW_EXPORT
namespace lcf::win::utils {

template <>
struct shared_handle_traits<win::details::DisplayImpl *>
{
    LCF_WINDOW_API static void retain(win::details::DisplayImpl * impl_p) noexcept;
    LCF_WINDOW_API static void release(win::details::DisplayImpl * impl_p) noexcept;
};

} // namespace lcf::win::utils

LCF_WINDOW_EXPORT
namespace lcf::win {

class Display;

class Window
{
    friend class Display;
public:
    ~Window() noexcept { (void)this->destroy(); }
    Window() noexcept = default;
    Window(const Window &) = delete;
    Window(Window && other) noexcept :
        m_display_impl_sh(std::move(other.m_display_impl_sh)),
        m_slot_index(std::exchange(other.m_slot_index, {})),
        m_id(std::exchange(other.m_id, WindowId::eInvalid)),
        m_native_handle(std::exchange(other.m_native_handle, {})) {}
    Window & operator=(const Window &) = delete;
    Window & operator=(Window && other) noexcept
    {
        if (this != &other) {
            (void)this->destroy();
            m_display_impl_sh = std::move(other.m_display_impl_sh);
            m_slot_index = std::exchange(other.m_slot_index, {});
            m_id = std::exchange(other.m_id, WindowId::eInvalid);
            m_native_handle = std::exchange(other.m_native_handle, {});
        }
        return *this;
    }
    LCF_WINDOW_API explicit operator bool() const noexcept;
public:
    WindowId getId() const noexcept { return m_id; }
    platform::WindowHandle getNativeHandle() const noexcept { if (not *this) { return {}; } return m_native_handle; }
    LCF_WINDOW_API WindowStateSnapshot getStateSnapshot() const noexcept;
    LCF_WINDOW_API std::error_code show() noexcept;
    LCF_WINDOW_API std::error_code hide() noexcept;
    LCF_WINDOW_API std::error_code focus() noexcept;
    LCF_WINDOW_API std::error_code setTitle(std::string_view utf8_title) noexcept;
    LCF_WINDOW_API std::error_code setLogicalSize(LogicalSize size) noexcept;
    LCF_WINDOW_API std::error_code setPosition(Position position) noexcept;
    LCF_WINDOW_API std::error_code setMode(WindowMode mode) noexcept;
    LCF_WINDOW_API std::error_code setResizable(bool resizable) noexcept;
    LCF_WINDOW_API std::error_code setBorderless(bool borderless) noexcept;
    LCF_WINDOW_API std::error_code setCursorMode(CursorMode mode) noexcept;
    LCF_WINDOW_API std::error_code destroy() noexcept;
private:
    Window(
        utils::SharedHandle<details::DisplayImpl *> display_impl_sh,
        details::WindowSlotIndex slot_index, WindowId id,
        platform::WindowHandle native_handle) noexcept :
        m_display_impl_sh(std::move(display_impl_sh)),
        m_slot_index(slot_index),
        m_id(id),
        m_native_handle(native_handle) {}
private:
    utils::SharedHandle<details::DisplayImpl *> m_display_impl_sh {};
    details::WindowSlotIndex m_slot_index {};
    WindowId m_id = WindowId::eInvalid;
    platform::WindowHandle m_native_handle {};
};

} // namespace lcf::win

#pragma once

#include <window/WindowEvent.h>
#include <window/config/macros.h>
#include <window/declarations/concepts.h>
#include <window/declarations/structs.h>

#include <concepts>
#include <cstddef>
#include <memory>
#include <type_traits>

LCF_WINDOW_EXPORT
namespace lcf::win {

// Invoked synchronously inside OS modal live-resize (e.g. Win32 WndProc).
// Keep callbacks lock-free to avoid WndProc <-> GPU driver SendMessage deadlocks.
class AnyLiveResizeObserverRef
{
public:
    using callback_t = void (*)(void *, WindowId, const ResizeEvent &) noexcept;
public:
    constexpr ~AnyLiveResizeObserverRef() noexcept = default;
    constexpr AnyLiveResizeObserverRef() noexcept = default;
    constexpr AnyLiveResizeObserverRef(std::nullptr_t) noexcept {}
    constexpr AnyLiveResizeObserverRef(void * context_p, callback_t callback_f) noexcept :
        m_context_p(context_p), m_callback_f(callback_f) {}
    template <live_resize_observer_c Observer>
    requires (not std::same_as<std::remove_cv_t<Observer>, AnyLiveResizeObserverRef>) and (not std::is_const_v<Observer>)
    constexpr AnyLiveResizeObserverRef(Observer & observer) noexcept :
        m_context_p(std::addressof(observer)),
        m_callback_f([](void * context_p, WindowId window_id, const ResizeEvent & event) noexcept {
            static_cast<Observer *>(context_p)->onLiveResize(window_id, event);
        }) {}
    constexpr AnyLiveResizeObserverRef(const AnyLiveResizeObserverRef &) noexcept = default;
    constexpr AnyLiveResizeObserverRef(AnyLiveResizeObserverRef &&) noexcept = default;
    constexpr AnyLiveResizeObserverRef & operator=(const AnyLiveResizeObserverRef &) noexcept = default;
    constexpr AnyLiveResizeObserverRef & operator=(AnyLiveResizeObserverRef &&) noexcept = default;
    [[nodiscard]] constexpr explicit operator bool() const noexcept { return m_callback_f != nullptr; }
    [[nodiscard]] constexpr bool operator==(const AnyLiveResizeObserverRef &) const noexcept = default;
public:
    constexpr void reset() noexcept { m_context_p = nullptr; m_callback_f = nullptr; }
    void notify(WindowId window_id, const ResizeEvent & event) const noexcept { if (m_callback_f) { m_callback_f(m_context_p, window_id, event); } }
private:
    void * m_context_p = nullptr;
    callback_t m_callback_f = nullptr;
};

} // namespace lcf::win

#pragma once

#include <window/config/macros.h>
#include <window/declarations/concepts.h>
#include <window/declarations/enums.h>
#include <window/declarations/structs.h>

#include <chrono>
#include <concepts>
#include <cstdint>
#include <memory>
#include <type_traits>
#include <utility>
#include <variant>

LCF_WINDOW_EXPORT
namespace lcf::win {

struct CloseRequestedEvent {};

struct ResizeEvent
{
    PixelSize m_pixel_size {};
    LogicalSize m_logical_size {};
    std::uint64_t m_epoch = 0;
};

struct MoveEvent
{
    Position m_position {};
};

struct DpiChangedEvent
{
    ContentScale m_scale {};
    PixelSize m_pixel_size {};
    LogicalSize m_logical_size {};
};

struct FocusEvent
{
    bool m_focused = false;
};

struct MinimizeEvent
{
    bool m_minimized = false;
};

struct MaximizeEvent
{
    bool m_maximized = false;
};

struct KeyEvent
{
    KeyCode m_key = KeyCode::eUnknown;
    std::uint32_t m_native_scancode = 0;
    KeyModFlags m_mods = KeyModFlags::eNone;
    bool m_pressed = false;
    bool m_repeat = false;
};

struct MouseMoveEvent
{
    float m_x = 0.0f;           // Client-area pixel X (last known when m_is_relative is true).
    float m_y = 0.0f;           // Client-area pixel Y (last known when m_is_relative is true).
    float m_delta_x = 0.0f;     // Motion delta X (raw unaccelerated counts when m_is_relative is true).
    float m_delta_y = 0.0f;     // Motion delta Y (raw unaccelerated counts when m_is_relative is true).
    MouseButtonFlags m_buttons = MouseButtonFlags::eNone;
    bool m_is_relative = false;
};

struct MouseButtonEvent
{
    MouseButton m_button = MouseButton::eLeft;
    float m_x = 0.0f;
    float m_y = 0.0f;
    KeyModFlags m_mods = KeyModFlags::eNone;
    MouseButtonFlags m_buttons = MouseButtonFlags::eNone;
    bool m_pressed = false;
};

struct MouseScrollEvent
{
    float m_delta_x = 0.0f;     // Positive = scroll right.
    float m_delta_y = 0.0f;     // Positive = scroll up / forward.
    ScrollMode m_mode = ScrollMode::eLines;
    KeyModFlags m_mods = KeyModFlags::eNone;
};

struct MouseEnterLeaveEvent
{
    bool m_entered = false;
};

struct CursorModeChangedEvent
{
    CursorMode m_mode = CursorMode::eNormal;
};

using EventPayload = std::variant<
    CloseRequestedEvent,
    ResizeEvent,
    MoveEvent,
    DpiChangedEvent,
    FocusEvent,
    MinimizeEvent,
    MaximizeEvent,
    KeyEvent,
    MouseMoveEvent,
    MouseButtonEvent,
    MouseScrollEvent,
    MouseEnterLeaveEvent,
    CursorModeChangedEvent>;

struct Event
{
    using clock_t = std::chrono::steady_clock;

    WindowId m_window_id {};
    clock_t::time_point m_timestamp {};
    EventPayload m_payload {};

    template <typename Payload>
    constexpr bool is() const noexcept
    {
        return std::holds_alternative<Payload>(m_payload);
    }

    template <typename Payload>
    constexpr const Payload * getIf() const noexcept
    {
        return std::get_if<Payload>(&m_payload);
    }

    template <typename Visitor>
    constexpr decltype(auto) visit(Visitor && visitor) const
    {
        return std::visit(std::forward<Visitor>(visitor), m_payload);
    }
};

// Non-owning zero-allocation observer invoked synchronously during OS modal live-resize.
// Keep callbacks lock-free and fast (e.g. wake render thread / publish epoch) to avoid
// Win32 WndProc <-> GPU driver SendMessage deadlocks.
class AnyLiveResizeObserverRef
{
public:
    using callback_t = void (*)(void *, WindowId, const ResizeEvent &) noexcept;
public:
    ~AnyLiveResizeObserverRef() noexcept = default;
    AnyLiveResizeObserverRef() noexcept = default;
    AnyLiveResizeObserverRef(void * context_p, callback_t callback_f) noexcept :
        m_context_p(context_p), m_callback_f(callback_f) {}
    template <live_resize_observer_c Observer>
    requires (not std::same_as<std::remove_cv_t<Observer>, AnyLiveResizeObserverRef>)
         and (not std::is_const_v<Observer>)
    explicit AnyLiveResizeObserverRef(Observer & observer) noexcept :
        m_context_p(std::addressof(observer)),
        m_callback_f([](void * context_p, WindowId window_id, const ResizeEvent & event) noexcept {
            static_cast<Observer *>(context_p)->onLiveResize(window_id, event);
        }) {}
    AnyLiveResizeObserverRef(const AnyLiveResizeObserverRef &) noexcept = default;
    AnyLiveResizeObserverRef(AnyLiveResizeObserverRef &&) noexcept = default;
    AnyLiveResizeObserverRef & operator=(const AnyLiveResizeObserverRef &) noexcept = default;
    AnyLiveResizeObserverRef & operator=(AnyLiveResizeObserverRef &&) noexcept = default;
public:
    explicit operator bool() const noexcept { return m_callback_f != nullptr; }
    void notify(WindowId window_id, const ResizeEvent & event) const noexcept
    {
        if (m_callback_f) { m_callback_f(m_context_p, window_id, event); }
    }
private:
    void * m_context_p = nullptr;
    callback_t m_callback_f = nullptr;
};

} // namespace lcf::win

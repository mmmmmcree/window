#pragma once

#include <window/WindowEvent.h>
#include <window/config/defaults.h>
#include <window/config/macros.h>
#include <window/declarations/concepts.h>
#include <window/declarations/enums.h>
#include <window/declarations/structs.h>
#include <window/export.h>
#include <window/platform/options.h>
#include <window/utils/AnyLiveResizeObserverRef.h>
#include <window/utils/AnyWakeableRef.h>

#include <concepts>
#include <cstddef>
#include <memory>
#include <memory_resource>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

LCF_WINDOW_EXPORT
namespace lcf::win {

class DisplayOptions
{
    using Self = DisplayOptions;
public:
    ~DisplayOptions() noexcept = default;
    DisplayOptions() noexcept = default;
    DisplayOptions(const DisplayOptions &) = default;
    DisplayOptions(DisplayOptions &&) noexcept = default;
    DisplayOptions & operator=(const DisplayOptions &) = default;
    DisplayOptions & operator=(DisplayOptions &&) noexcept = default;
public:
    constexpr Self & setMaxWindows(std::size_t max_windows) noexcept { m_max_windows = max_windows; return *this; }
    constexpr Self & setEventQueueCapacity(std::size_t capacity) noexcept { m_event_queue_capacity = capacity; return *this; }
    constexpr Self & setOverflowPolicy(OverflowPolicy policy) noexcept { m_overflow_policy = policy; return *this; }
    constexpr Self & setCoalesceMouseMoves(bool enabled) noexcept { m_coalesce_mouse_moves = enabled; return *this; }
    constexpr Self & setCoalesceResizes(bool enabled) noexcept { m_coalesce_resizes = enabled; return *this; }
    Self & setWakeTarget(AnyWakeableRef wake_target) noexcept { m_wake_target = wake_target; return *this; }
    template <wakeable_c Target>
    requires (not std::same_as<std::remove_cv_t<Target>, AnyWakeableRef>) and (not std::is_const_v<Target>)
    Self & setWakeTarget(Target & wake_target) noexcept { return this->setWakeTarget(AnyWakeableRef {wake_target}); }
    Self & setLiveResizeObserver(AnyLiveResizeObserverRef observer) noexcept { m_live_resize_observer = observer; return *this; }
    template <live_resize_observer_c Observer>
    requires (not std::same_as<std::remove_cv_t<Observer>, AnyLiveResizeObserverRef>) and (not std::is_const_v<Observer>)
    Self & setLiveResizeObserver(Observer & observer) noexcept { return this->setLiveResizeObserver(AnyLiveResizeObserverRef {observer}); }
    Self & setMemoryResource(std::pmr::memory_resource & resource) noexcept { m_memory_resource_p = std::addressof(resource); return *this; }
    Self & clearMemoryResource() noexcept { m_memory_resource_p = nullptr; return *this; }
    constexpr Self & setPlatformOptions(platform::DisplayOptions options) noexcept { m_platform_display_options = std::move(options); return *this; }
    constexpr platform::DisplayOptions & platformOptions() noexcept { return m_platform_display_options; }
public:
    template <event_type_c EventT = Event>
    StorageRequirements getStorageRequirements() const noexcept
    { return this->getStorageRequirementsImpl(std::type_identity<EventT> {}); }
    constexpr std::size_t getMaxWindows() const noexcept { return m_max_windows; }
    constexpr std::size_t getEventQueueCapacity() const noexcept { return m_event_queue_capacity; }
    constexpr OverflowPolicy getOverflowPolicy() const noexcept { return m_overflow_policy; }
    constexpr bool coalescesMouseMoves() const noexcept { return m_coalesce_mouse_moves; }
    constexpr bool coalescesResizes() const noexcept { return m_coalesce_resizes; }
    AnyWakeableRef getWakeTarget() const noexcept { return m_wake_target; }
    AnyLiveResizeObserverRef getLiveResizeObserver() const noexcept { return m_live_resize_observer; }
    std::pmr::memory_resource * getMemoryResource() const noexcept { return m_memory_resource_p; }
    constexpr const platform::DisplayOptions & getPlatformOptions() const noexcept { return m_platform_display_options; }
private:
    LCF_WINDOW_API StorageRequirements getStorageRequirementsImpl(std::type_identity<Event>) const noexcept;
    LCF_WINDOW_API StorageRequirements getStorageRequirementsImpl(std::type_identity<TimedEvent>) const noexcept;
private:
    std::size_t m_max_windows = config::k_default_max_windows;
    std::size_t m_event_queue_capacity = config::k_default_event_queue_capacity;
    OverflowPolicy m_overflow_policy = config::k_default_overflow_policy;
    bool m_coalesce_mouse_moves = config::k_default_coalesce_mouse_moves;
    bool m_coalesce_resizes = config::k_default_coalesce_resizes;
    AnyWakeableRef m_wake_target {};
    AnyLiveResizeObserverRef m_live_resize_observer {};
    std::pmr::memory_resource * m_memory_resource_p = nullptr;
    platform::DisplayOptions m_platform_display_options {};
};

class WindowCreateInfo
{
    using Self = WindowCreateInfo;
public:
    ~WindowCreateInfo() noexcept = default;
    WindowCreateInfo() noexcept = default;
    explicit WindowCreateInfo(
        std::string_view title,
        LogicalSize logical_size = config::k_default_window_logical_size,
        WindowFlags flags = config::k_default_window_flags) :
        m_title(title), m_logical_size(logical_size), m_flags(flags) {}
    WindowCreateInfo(const WindowCreateInfo &) = default;
    WindowCreateInfo(WindowCreateInfo &&) noexcept = default;
    WindowCreateInfo & operator=(const WindowCreateInfo &) = default;
    WindowCreateInfo & operator=(WindowCreateInfo &&) noexcept = default;
public:
    Self & setTitle(std::string_view utf8_title) { m_title.assign(utf8_title.data(), utf8_title.size()); return *this; }
    Self & setLogicalSize(LogicalSize size) noexcept { m_logical_size = size; m_size_ratio.reset(); return *this; }
    Self & setSizeRatio(float width_ratio, float height_ratio) noexcept { m_size_ratio = std::pair {width_ratio, height_ratio}; return *this; }
    Self & setPosition(Position position) noexcept { m_position = position; return *this; }
    Self & clearPosition() noexcept { m_position.reset(); return *this; }
    Self & setMinSize(LogicalSize size) noexcept { m_min_size = size; return *this; }
    Self & setMaxSize(LogicalSize size) noexcept { m_max_size = size; return *this; }
    Self & setFlags(WindowFlags flags) noexcept { m_flags = flags; return *this; }
    Self & addFlags(WindowFlags flags) noexcept { m_flags |= flags; return *this; }
    Self & removeFlags(WindowFlags flags) noexcept { m_flags &= ~flags; return *this; }
    Self & setCursorMode(CursorMode mode) noexcept { m_cursor_mode = mode; return *this; }
    Self & setPlatformOptions(platform::WindowOptions options) noexcept { m_platform_window_options = std::move(options); return *this; }
    platform::WindowOptions & platformOptions() noexcept { return m_platform_window_options; }
public:
    std::string_view getTitle() const noexcept { return m_title; }
    LogicalSize getLogicalSize() const noexcept { return m_logical_size; }
    std::optional<std::pair<float, float>> getSizeRatio() const noexcept { return m_size_ratio; }
    std::optional<Position> getPosition() const noexcept { return m_position; }
    std::optional<LogicalSize> getMinSize() const noexcept { return m_min_size; }
    std::optional<LogicalSize> getMaxSize() const noexcept { return m_max_size; }
    WindowFlags getFlags() const noexcept { return m_flags; }
    CursorMode getCursorMode() const noexcept { return m_cursor_mode; }
    const platform::WindowOptions & getPlatformOptions() const noexcept { return m_platform_window_options; }
private:
    std::string m_title {};
    LogicalSize m_logical_size = config::k_default_window_logical_size;
    std::optional<std::pair<float, float>> m_size_ratio {};
    std::optional<Position> m_position {};
    std::optional<LogicalSize> m_min_size {};
    std::optional<LogicalSize> m_max_size {};
    WindowFlags m_flags = config::k_default_window_flags;
    CursorMode m_cursor_mode = config::k_default_cursor_mode;
    platform::WindowOptions m_platform_window_options {};
};

} // namespace lcf::win

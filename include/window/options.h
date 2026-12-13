#pragma once

#include <window/config/defaults.h>
#include <window/config/macros.h>
#include <window/declarations/enums.h>
#include <window/declarations/structs.h>
#include <window/platform/options.h>
#include <window/utils/AnyLiveResizeObserverRef.h>
#include <window/utils/AnyWakeableRef.h>

#include <cstddef>
#include <memory>
#include <memory_resource>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

LCF_WINDOW_EXPORT
namespace lcf::win {

class DisplayOptions
{
    using Self = DisplayOptions;
public:
    constexpr ~DisplayOptions() noexcept = default;
    constexpr DisplayOptions() noexcept = default;
    constexpr DisplayOptions(const DisplayOptions &) = default;
    constexpr DisplayOptions(DisplayOptions &&) noexcept = default;
    constexpr DisplayOptions & operator=(const DisplayOptions &) = default;
    constexpr DisplayOptions & operator=(DisplayOptions &&) noexcept = default;
public:
    constexpr Self & setMaxWindows(std::size_t max_windows) noexcept { m_max_windows = max_windows; return *this; }
    constexpr Self & setEventQueueCapacity(std::size_t capacity) noexcept { m_event_queue_capacity = capacity; return *this; }
    constexpr Self & setOverflowPolicy(OverflowPolicy policy) noexcept { m_overflow_policy = policy; return *this; }
    constexpr Self & setFlags(DisplayFlags flags) noexcept { m_flags = flags; return *this; }
    constexpr Self & addFlags(DisplayFlags flags) noexcept { m_flags |= flags; return *this; }
    constexpr Self & removeFlags(DisplayFlags flags) noexcept { m_flags &= ~flags; return *this; }
    constexpr Self & setWakeTarget(AnyWakeableRef wake_target) noexcept { m_wake_target = wake_target; return *this; }
    constexpr Self & setLiveResizeObserver(AnyLiveResizeObserverRef observer) noexcept { m_live_resize_observer = observer; return *this; }
    constexpr Self & setMemoryResource(std::pmr::memory_resource & resource) noexcept { m_memory_resource_p = std::addressof(resource); return *this; }
    constexpr Self & clearMemoryResource() noexcept { m_memory_resource_p = nullptr; return *this; }
    constexpr Self & setPlatformOptions(platform::DisplayOptions options) noexcept { m_platform_display_options = std::move(options); return *this; }
    [[nodiscard]] constexpr platform::DisplayOptions & platformOptions() noexcept { return m_platform_display_options; }
public:
    [[nodiscard]] constexpr std::size_t getMaxWindows() const noexcept { return m_max_windows; }
    [[nodiscard]] constexpr std::size_t getEventQueueCapacity() const noexcept { return m_event_queue_capacity; }
    [[nodiscard]] constexpr OverflowPolicy getOverflowPolicy() const noexcept { return m_overflow_policy; }
    [[nodiscard]] constexpr DisplayFlags getFlags() const noexcept { return m_flags; }
    [[nodiscard]] constexpr AnyWakeableRef getWakeTarget() const noexcept { return m_wake_target; }
    [[nodiscard]] constexpr AnyLiveResizeObserverRef getLiveResizeObserver() const noexcept { return m_live_resize_observer; }
    [[nodiscard]] std::pmr::memory_resource & getMemoryResource() const noexcept { return m_memory_resource_p ? *m_memory_resource_p : *std::pmr::get_default_resource(); }
    [[nodiscard]] constexpr const platform::DisplayOptions & getPlatformOptions() const noexcept { return m_platform_display_options; }
private:
    std::size_t m_max_windows = config::k_default_max_windows;
    std::size_t m_event_queue_capacity = config::k_default_event_queue_capacity;
    OverflowPolicy m_overflow_policy = config::k_default_overflow_policy;
    DisplayFlags m_flags = config::k_default_display_flags;
    AnyWakeableRef m_wake_target {};
    AnyLiveResizeObserverRef m_live_resize_observer {};
    std::pmr::memory_resource * m_memory_resource_p = nullptr;
    platform::DisplayOptions m_platform_display_options {};
};

class WindowOptions
{
    using Self = WindowOptions;
public:
    constexpr ~WindowOptions() noexcept = default;
    constexpr WindowOptions() noexcept = default;
    constexpr WindowOptions(const WindowOptions &) = default;
    constexpr WindowOptions(WindowOptions &&) noexcept = default;
    constexpr WindowOptions & operator=(const WindowOptions &) = default;
    constexpr WindowOptions & operator=(WindowOptions &&) noexcept = default;
public:
    constexpr Self & setTitle(std::string_view utf8_title) { m_title.assign(utf8_title); return *this; }
    constexpr Self & setLogicalSize(LogicalSize size) noexcept { m_logical_size = size; m_size_ratio.reset(); return *this; }
    constexpr Self & setSizeRatio(float width_ratio, float height_ratio) noexcept { m_size_ratio = std::pair {width_ratio, height_ratio}; return *this; }
    constexpr Self & setPosition(Position position) noexcept { m_position = position; return *this; }
    constexpr Self & clearPosition() noexcept { m_position.reset(); return *this; }
    constexpr Self & setMinSize(LogicalSize size) noexcept { m_min_size = size; return *this; }
    constexpr Self & clearMinSize() noexcept { m_min_size.reset(); return *this; }
    constexpr Self & setMaxSize(LogicalSize size) noexcept { m_max_size = size; return *this; }
    constexpr Self & clearMaxSize() noexcept { m_max_size.reset(); return *this; }
    constexpr Self & setFlags(WindowFlags flags) noexcept { m_flags = flags; return *this; }
    constexpr Self & addFlags(WindowFlags flags) noexcept { m_flags |= flags; return *this; }
    constexpr Self & removeFlags(WindowFlags flags) noexcept { m_flags &= ~flags; return *this; }
    constexpr Self & setCursorMode(CursorMode mode) noexcept { m_cursor_mode = mode; return *this; }
    constexpr Self & setPlatformOptions(platform::WindowOptions options) noexcept { m_platform_window_options = std::move(options); return *this; }
    [[nodiscard]] constexpr platform::WindowOptions & platformOptions() noexcept { return m_platform_window_options; }
public:
    [[nodiscard]] constexpr std::string_view getTitle() const noexcept { return m_title; }
    [[nodiscard]] constexpr LogicalSize getLogicalSize() const noexcept { return m_logical_size; }
    [[nodiscard]] constexpr std::optional<std::pair<float, float>> getSizeRatio() const noexcept { return m_size_ratio; }
    [[nodiscard]] constexpr std::optional<Position> getPosition() const noexcept { return m_position; }
    [[nodiscard]] constexpr std::optional<LogicalSize> getMinSize() const noexcept { return m_min_size; }
    [[nodiscard]] constexpr std::optional<LogicalSize> getMaxSize() const noexcept { return m_max_size; }
    [[nodiscard]] constexpr WindowFlags getFlags() const noexcept { return m_flags; }
    [[nodiscard]] constexpr CursorMode getCursorMode() const noexcept { return m_cursor_mode; }
    [[nodiscard]] constexpr const platform::WindowOptions & getPlatformOptions() const noexcept { return m_platform_window_options; }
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

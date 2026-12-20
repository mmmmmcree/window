#pragma once

#include <window/config/macros.h>
#include <window/declarations/enums.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>

LCF_WINDOW_EXPORT
namespace lcf::win {

struct StorageRequirements
{
    constexpr StorageRequirements & operator+=(StorageRequirements right) noexcept
    {
        if (right.m_size_bytes == 0u) { return *this; }
        constexpr std::size_t k_max_size = std::numeric_limits<std::size_t>::max();
        const std::size_t alignment = std::max<std::size_t>(right.m_alignment, 1u);
        const std::size_t padding = (alignment - m_size_bytes % alignment) % alignment;
        const std::size_t available = k_max_size - m_size_bytes;
        if (padding > available or right.m_size_bytes > available - padding) { m_size_bytes = k_max_size; }
        else { m_size_bytes += padding + right.m_size_bytes; }
        m_alignment = std::max(m_alignment, alignment);
        return *this;
    }
    constexpr std::size_t getSizeBytes() const noexcept { return m_size_bytes; }
    constexpr std::size_t getAlignment() const noexcept { return m_alignment; }
    constexpr bool isEmpty() const noexcept { return m_size_bytes == 0u; }
    constexpr bool operator==(const StorageRequirements &) const noexcept = default;
    friend constexpr StorageRequirements operator+(StorageRequirements left, StorageRequirements right) noexcept
    { return left += right; }

    std::size_t m_size_bytes = 0;
    std::size_t m_alignment = 1;
};

struct PixelSize
{
    constexpr std::uint32_t getWidth() const noexcept { return m_width; }
    constexpr std::uint32_t getHeight() const noexcept { return m_height; }
    constexpr bool isEmpty() const noexcept { return m_width == 0 or m_height == 0; }
    constexpr bool operator==(const PixelSize &) const noexcept = default;

    std::uint32_t m_width = 0;
    std::uint32_t m_height = 0;
};

struct LogicalSize
{
    constexpr std::uint32_t getWidth() const noexcept { return m_width; }
    constexpr std::uint32_t getHeight() const noexcept { return m_height; }
    constexpr bool isEmpty() const noexcept { return m_width == 0 or m_height == 0; }
    constexpr bool operator==(const LogicalSize &) const noexcept = default;

    std::uint32_t m_width = 0;
    std::uint32_t m_height = 0;
};

struct Position
{
    constexpr std::int32_t getX() const noexcept { return m_x; }
    constexpr std::int32_t getY() const noexcept { return m_y; }
    constexpr bool operator==(const Position &) const noexcept = default;

    std::int32_t m_x = 0;
    std::int32_t m_y = 0;
};

struct ContentScale
{
    constexpr float getX() const noexcept { return m_x; }
    constexpr float getY() const noexcept { return m_y; }
    constexpr bool operator==(const ContentScale &) const noexcept = default;

    float m_x = 1.0f;
    float m_y = 1.0f;
};

struct MonitorInfo
{
    constexpr std::uint32_t getId() const noexcept { return m_id; }
    constexpr Position getOrigin() const noexcept { return m_origin; }
    constexpr PixelSize getPixelSize() const noexcept { return m_pixel_size; }
    constexpr Position getWorkOrigin() const noexcept { return m_work_origin; }
    constexpr PixelSize getWorkSize() const noexcept { return m_work_size; }
    constexpr ContentScale getContentScale() const noexcept { return m_scale; }
    constexpr float getRefreshRateHz() const noexcept { return m_refresh_rate_hz; }
    constexpr bool isPrimary() const noexcept { return m_is_primary; }
    constexpr bool operator==(const MonitorInfo &) const noexcept = default;

    std::uint32_t m_id = 0;
    Position m_origin {};
    PixelSize m_pixel_size {};
    Position m_work_origin {};
    PixelSize m_work_size {};
    ContentScale m_scale {};
    float m_refresh_rate_hz = 60.0f;
    bool m_is_primary = false;
};

struct WindowStateSnapshot
{
    constexpr PixelSize getPixelSize() const noexcept { return m_pixel_size; }
    constexpr LogicalSize getLogicalSize() const noexcept { return m_logical_size; }
    constexpr Position getPosition() const noexcept { return m_position; }
    constexpr ContentScale getContentScale() const noexcept { return m_scale; }
    constexpr std::uint64_t getResizeEpoch() const noexcept { return m_resize_epoch; }
    constexpr EWindowMode getMode() const noexcept { return m_window_mode; }
    constexpr ECursorMode getCursorMode() const noexcept { return m_cursor_mode; }
    constexpr bool isVisible() const noexcept { return m_visible; }
    constexpr bool isFocused() const noexcept { return m_focused; }
    constexpr bool isMinimized() const noexcept { return m_window_mode == EWindowMode::Minimized; }
    constexpr bool isMaximized() const noexcept { return m_window_mode == EWindowMode::Maximized; }
    constexpr bool isFullscreen() const noexcept { return m_window_mode == EWindowMode::Fullscreen; }
    constexpr bool isCloseRequested() const noexcept { return m_close_requested; }
    constexpr bool operator==(const WindowStateSnapshot &) const noexcept = default;

    PixelSize m_pixel_size {};
    LogicalSize m_logical_size {};
    Position m_position {};
    ContentScale m_scale {};
    std::uint64_t m_resize_epoch = 0;
    EWindowMode m_window_mode = EWindowMode::Windowed;
    ECursorMode m_cursor_mode = ECursorMode::Normal;
    bool m_visible = false;
    bool m_focused = false;
    bool m_close_requested = false;
};

} // namespace lcf::win

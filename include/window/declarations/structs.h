#pragma once

#include <window/config/macros.h>
#include <window/declarations/enums.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>

LCF_WINDOW_EXPORT
namespace lcf::win {

struct StorageRequirements
{
    template <typename Value>
    [[nodiscard]] static constexpr StorageRequirements for_type(std::size_t count = 1) noexcept
    { return count ? StorageRequirements {sizeof(Value) * count, alignof(Value)} : StorageRequirements {}; }

    constexpr StorageRequirements & operator+=(StorageRequirements right) noexcept
    {
        if (right.m_size_in_bytes == 0u) { return *this; }
        const std::size_t alignment = std::max<std::size_t>(right.m_alignment, 1u);
        const std::size_t padding = (alignment - m_size_in_bytes % alignment) % alignment;
        m_size_in_bytes += padding + right.m_size_in_bytes;
        m_alignment = std::max(m_alignment, alignment);
        return *this;
    }

    [[nodiscard]] constexpr std::size_t getSizeInBytes() const noexcept { return m_size_in_bytes; }
    [[nodiscard]] constexpr std::size_t getAlignment() const noexcept { return m_alignment; }
    [[nodiscard]] constexpr bool isEmpty() const noexcept { return m_size_in_bytes == 0u; }
    [[nodiscard]] constexpr bool operator==(const StorageRequirements &) const noexcept = default;

    std::size_t m_size_in_bytes = 0;
    std::size_t m_alignment = 1;
};

[[nodiscard]] constexpr StorageRequirements operator+(StorageRequirements left, StorageRequirements right) noexcept { return left += right; }

struct PixelSize
{
    [[nodiscard]] constexpr std::uint32_t getWidth() const noexcept { return m_width; }
    [[nodiscard]] constexpr std::uint32_t getHeight() const noexcept { return m_height; }
    [[nodiscard]] constexpr bool isEmpty() const noexcept { return m_width == 0 or m_height == 0; }
    [[nodiscard]] constexpr bool operator==(const PixelSize &) const noexcept = default;

    std::uint32_t m_width = 0;
    std::uint32_t m_height = 0;
};

struct LogicalSize
{
    [[nodiscard]] constexpr bool operator==(const LogicalSize &) const noexcept = default;
    [[nodiscard]] constexpr std::uint32_t getWidth() const noexcept { return m_width; }
    [[nodiscard]] constexpr std::uint32_t getHeight() const noexcept { return m_height; }
    [[nodiscard]] constexpr bool isEmpty() const noexcept { return m_width == 0 or m_height == 0; }

    std::uint32_t m_width = 0;
    std::uint32_t m_height = 0;
};

struct Position
{
    [[nodiscard]] constexpr bool operator==(const Position &) const noexcept = default;
    [[nodiscard]] constexpr std::int32_t getX() const noexcept { return m_x; }
    [[nodiscard]] constexpr std::int32_t getY() const noexcept { return m_y; }

    std::int32_t m_x = 0;
    std::int32_t m_y = 0;
};

struct ContentScale
{
    [[nodiscard]] constexpr bool operator==(const ContentScale &) const noexcept = default;
    [[nodiscard]] constexpr float getX() const noexcept { return m_x; }
    [[nodiscard]] constexpr float getY() const noexcept { return m_y; }

    float m_x = 1.0f;
    float m_y = 1.0f;
};

struct DisplayInfo
{
    [[nodiscard]] constexpr std::uint32_t getId() const noexcept { return m_id; }
    [[nodiscard]] constexpr Position getOrigin() const noexcept { return m_origin; }
    [[nodiscard]] constexpr PixelSize getPixelSize() const noexcept { return m_pixel_size; }
    [[nodiscard]] constexpr Position getWorkOrigin() const noexcept { return m_work_origin; }
    [[nodiscard]] constexpr PixelSize getWorkSize() const noexcept { return m_work_size; }
    [[nodiscard]] constexpr ContentScale getScale() const noexcept { return m_scale; }
    [[nodiscard]] constexpr float getRefreshRateHz() const noexcept { return m_refresh_rate_hz; }
    [[nodiscard]] constexpr bool isPrimary() const noexcept { return m_is_primary; }
    [[nodiscard]] constexpr bool operator==(const DisplayInfo &) const noexcept = default;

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
    [[nodiscard]] constexpr PixelSize getPixelSize() const noexcept { return m_pixel_size; }
    [[nodiscard]] constexpr LogicalSize getLogicalSize() const noexcept { return m_logical_size; }
    [[nodiscard]] constexpr Position getPosition() const noexcept { return m_position; }
    [[nodiscard]] constexpr ContentScale getScale() const noexcept { return m_scale; }
    [[nodiscard]] constexpr std::uint64_t getResizeEpoch() const noexcept { return m_resize_epoch; }
    [[nodiscard]] constexpr CursorMode getCursorMode() const noexcept { return m_cursor_mode; }
    [[nodiscard]] constexpr bool isVisible() const noexcept { return m_visible; }
    [[nodiscard]] constexpr bool isFocused() const noexcept { return m_focused; }
    [[nodiscard]] constexpr bool isMinimized() const noexcept { return m_minimized; }
    [[nodiscard]] constexpr bool isMaximized() const noexcept { return m_maximized; }
    [[nodiscard]] constexpr bool isFullscreen() const noexcept { return m_fullscreen; }
    [[nodiscard]] constexpr bool isCloseRequested() const noexcept { return m_close_requested; }
    [[nodiscard]] constexpr bool operator==(const WindowStateSnapshot &) const noexcept = default;

    PixelSize m_pixel_size {};
    LogicalSize m_logical_size {};
    Position m_position {};
    ContentScale m_scale {};
    std::uint64_t m_resize_epoch = 0;
    CursorMode m_cursor_mode = CursorMode::eNormal;
    bool m_visible = false;
    bool m_focused = false;
    bool m_minimized = false;
    bool m_maximized = false;
    bool m_fullscreen = false;
    bool m_close_requested = false;
};

} // namespace lcf::win

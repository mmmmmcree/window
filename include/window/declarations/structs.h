#pragma once

#include <window/config/macros.h>
#include <window/declarations/enums.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <system_error>

LCF_WINDOW_EXPORT
namespace lcf::win {

struct StorageRequirements
{
    template <typename Value>
    static constexpr StorageRequirements for_type(std::size_t count = 1) noexcept
    { return count ? StorageRequirements {sizeof(Value) * count, alignof(Value)} : StorageRequirements {}; }

    constexpr StorageRequirements & operator+=(StorageRequirements right) noexcept
    {
        if (right.m_size_in_bytes == 0) { return *this; }
        const std::size_t alignment = right.m_alignment;
        const std::size_t padding = (alignment - m_size_in_bytes % alignment) % alignment;
        m_size_in_bytes += padding + right.m_size_in_bytes;
        m_alignment = std::max(m_alignment, alignment);
        return *this;
    }

    constexpr std::size_t getSizeInBytes() const noexcept { return m_size_in_bytes; }
    constexpr std::size_t getAlignment() const noexcept { return m_alignment; }

    std::size_t m_size_in_bytes = 0;
    std::size_t m_alignment = 1;
};

constexpr StorageRequirements operator+(StorageRequirements left, StorageRequirements right) noexcept { return left += right; }

class StepReport
{
public:
    ~StepReport() noexcept = default;
    StepReport() noexcept = default;
    StepReport(const StepReport &) noexcept = default;
    StepReport(StepReport &&) noexcept = default;
    StepReport & operator=(const StepReport &) noexcept = default;
    StepReport & operator=(StepReport &&) noexcept = default;
public:
    static constexpr StepReport make_from_idle() noexcept { return {}; }
    static constexpr StepReport make_from_succeeded(std::uint64_t count = 1) noexcept { return {StepStatus::eSucceeded, count, {}}; }
    static constexpr StepReport make_from_stopped(std::uint64_t count = 0) noexcept { return {StepStatus::eStopped, count, {}}; }
    static StepReport make_from_error_code(std::error_code ec, std::uint64_t count = 0) noexcept
    { return {ec ? StepStatus::eFailed : (count ? StepStatus::eSucceeded : StepStatus::eIdle), count, ec}; }
public:
    constexpr StepStatus getStatus() const noexcept { return m_status; }
    constexpr bool isIdle() const noexcept { return m_status == StepStatus::eIdle; }
    constexpr bool isSucceeded() const noexcept { return m_status == StepStatus::eSucceeded; }
    constexpr bool isStopped() const noexcept { return m_status == StepStatus::eStopped; }
    constexpr bool isFailed() const noexcept { return m_status == StepStatus::eFailed; }
    constexpr std::uint64_t getCount() const noexcept { return m_count; }
    std::error_code getErrorCode() const noexcept { return m_error_code; }
private:
    constexpr StepReport(StepStatus status, std::uint64_t count, std::error_code ec) noexcept :
        m_status(status), m_count(count), m_error_code(ec) {}
private:
    StepStatus m_status = StepStatus::eIdle;
    std::uint64_t m_count = 0;
    std::error_code m_error_code {};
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
    constexpr bool operator==(const LogicalSize &) const noexcept = default;
    constexpr std::uint32_t getWidth() const noexcept { return m_width; }
    constexpr std::uint32_t getHeight() const noexcept { return m_height; }
    constexpr bool isEmpty() const noexcept { return m_width == 0 or m_height == 0; }

    std::uint32_t m_width = 0;
    std::uint32_t m_height = 0;
};

struct Position
{
    constexpr bool operator==(const Position &) const noexcept = default;
    constexpr std::int32_t getX() const noexcept { return m_x; }
    constexpr std::int32_t getY() const noexcept { return m_y; }

    std::int32_t m_x = 0;
    std::int32_t m_y = 0;
};

struct ContentScale
{
    constexpr bool operator==(const ContentScale &) const noexcept = default;
    constexpr float getX() const noexcept { return m_x; }
    constexpr float getY() const noexcept { return m_y; }

    float m_x = 1.0f;
    float m_y = 1.0f;
};

struct DisplayInfo
{
    constexpr std::uint32_t getId() const noexcept { return m_id; }
    constexpr Position getOrigin() const noexcept { return m_origin; }
    constexpr PixelSize getPixelSize() const noexcept { return m_pixel_size; }
    constexpr Position getWorkOrigin() const noexcept { return m_work_origin; }
    constexpr PixelSize getWorkSize() const noexcept { return m_work_size; }
    constexpr ContentScale getScale() const noexcept { return m_scale; }
    constexpr float getRefreshRateHz() const noexcept { return m_refresh_rate_hz; }
    constexpr bool isPrimary() const noexcept { return m_is_primary; }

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
    constexpr ContentScale getScale() const noexcept { return m_scale; }
    constexpr std::uint64_t getResizeEpoch() const noexcept { return m_resize_epoch; }
    constexpr CursorMode getCursorMode() const noexcept { return m_cursor_mode; }
    constexpr bool isVisible() const noexcept { return m_visible; }
    constexpr bool isFocused() const noexcept { return m_focused; }
    constexpr bool isMinimized() const noexcept { return m_minimized; }
    constexpr bool isMaximized() const noexcept { return m_maximized; }
    constexpr bool isFullscreen() const noexcept { return m_fullscreen; }
    constexpr bool isCloseRequested() const noexcept { return m_close_requested; }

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

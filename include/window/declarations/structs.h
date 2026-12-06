#pragma once

#include <window/config/macros.h>
#include <window/declarations/enums.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <system_error>

LCF_WINDOW_EXPORT
namespace lcf::win {

// Backing buffer size and alignment requirements for fixed PMR allocation.
struct StorageRequirements
{
    template <typename Value>
    static constexpr StorageRequirements for_type(std::size_t count = 1) noexcept
    {
        return count ? StorageRequirements {sizeof(Value) * count, alignof(Value)} : StorageRequirements {};
    }

    constexpr StorageRequirements & operator+=(StorageRequirements right) noexcept
    {
        if (right.m_size_in_bytes == 0) { return *this; }
        const std::size_t alignment = right.m_alignment;
        const std::size_t padding = (alignment - m_size_in_bytes % alignment) % alignment;
        m_size_in_bytes += padding + right.m_size_in_bytes;
        m_alignment = std::max(m_alignment, alignment);
        return *this;
    }

    std::size_t m_size_in_bytes = 0;
    std::size_t m_alignment = 1;
};

constexpr StorageRequirements operator+(StorageRequirements left, StorageRequirements right) noexcept
{
    return left += right;
}

// Result of a single cooperative event pump step (matches lcf::log / lcf::async convention).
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
    static constexpr StepReport make_from_succeeded(std::uint64_t count = 1) noexcept
    {
        return {StepStatus::eSucceeded, count, {}};
    }
    static constexpr StepReport make_from_stopped(std::uint64_t count = 0) noexcept
    {
        return {StepStatus::eStopped, count, {}};
    }
    static StepReport make_from_error_code(std::error_code ec, std::uint64_t count = 0) noexcept
    {
        return {ec ? StepStatus::eFailed : (count ? StepStatus::eSucceeded : StepStatus::eIdle), count, ec};
    }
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

// Physical framebuffer size in device pixels (use for swapchain / render targets).
struct PixelSize
{
    std::uint32_t m_width = 0;
    std::uint32_t m_height = 0;

    constexpr bool isEmpty() const noexcept { return m_width == 0 or m_height == 0; }
    constexpr bool operator==(const PixelSize &) const noexcept = default;
};

// Logical window size in DPI-independent points / DIPs.
struct LogicalSize
{
    std::uint32_t m_width = 0;
    std::uint32_t m_height = 0;

    constexpr bool isEmpty() const noexcept { return m_width == 0 or m_height == 0; }
    constexpr bool operator==(const LogicalSize &) const noexcept = default;
};

struct Position
{
    std::int32_t m_x = 0;
    std::int32_t m_y = 0;

    constexpr bool operator==(const Position &) const noexcept = default;
};

struct ContentScale
{
    float m_x = 1.0f;
    float m_y = 1.0f;

    constexpr bool operator==(const ContentScale &) const noexcept = default;
};

// Strong non-zero identifier for windows belonging to a Display.
struct WindowId
{
    std::uint32_t m_value = 0;

    constexpr explicit operator bool() const noexcept { return m_value != 0; }
    constexpr bool operator==(const WindowId &) const noexcept = default;
    constexpr auto operator<=>(const WindowId &) const noexcept = default;
};

struct DisplayInfo
{
    std::uint32_t m_id = 0;
    Position m_origin {};
    PixelSize m_pixel_size {};
    Position m_work_origin {};
    PixelSize m_work_size {};
    ContentScale m_scale {};
    float m_refresh_rate_hz = 60.0f;
    bool m_is_primary = false;
};

// Torn-free, thread-safe snapshot readable from any thread (e.g. a dedicated render thread).
struct WindowStateSnapshot
{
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

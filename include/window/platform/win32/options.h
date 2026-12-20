#pragma once

#include <window/config/macros.h>

#include <cstdint>

LCF_WINDOW_EXPORT
namespace lcf::win::platform {

class DisplayOptions
{
    using Self = DisplayOptions;
public:
    enum class EDpiAwareness : std::uint8_t
    {
        PerMonitorV2 = 0,
        RespectExisting,
    };
public:
    constexpr ~DisplayOptions() noexcept = default;
    constexpr DisplayOptions() noexcept = default;
    constexpr DisplayOptions(const DisplayOptions &) noexcept = default;
    constexpr DisplayOptions(DisplayOptions &&) noexcept = default;
    constexpr DisplayOptions & operator=(const DisplayOptions &) noexcept = default;
    constexpr DisplayOptions & operator=(DisplayOptions &&) noexcept = default;
public:
    constexpr Self & setDpiAwareness(EDpiAwareness policy) noexcept { m_dpi_awareness = policy; return *this; }
    constexpr Self & setHighResolutionTimer(bool enabled) noexcept { m_use_high_resolution_timer = enabled; return *this; }
public:
    constexpr EDpiAwareness getDpiAwareness() const noexcept { return m_dpi_awareness; }
    constexpr bool isUsingHighResolutionTimer() const noexcept { return m_use_high_resolution_timer; }
private:
    EDpiAwareness m_dpi_awareness = EDpiAwareness::PerMonitorV2;
    bool m_use_high_resolution_timer = true;
};

class WindowOptions
{
public:
    constexpr ~WindowOptions() noexcept = default;
    constexpr WindowOptions() noexcept = default;
    constexpr WindowOptions(const WindowOptions &) noexcept = default;
    constexpr WindowOptions(WindowOptions &&) noexcept = default;
    constexpr WindowOptions & operator=(const WindowOptions &) noexcept = default;
    constexpr WindowOptions & operator=(WindowOptions &&) noexcept = default;
};

} // namespace lcf::win::platform

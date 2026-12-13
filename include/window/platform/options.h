#pragma once

#include <window/config/macros.h>

#include <cstdint>
#if defined(__linux__)
#include <string>
#include <string_view>
#endif

LCF_WINDOW_EXPORT
namespace lcf::win::platform {

#if defined(_WIN32)

class DisplayOptions
{
    using Self = DisplayOptions;
public:
    enum class DpiAwareness : std::uint8_t
    {
        ePerMonitorV2 = 0,
        eRespectExisting,
    };
public:
    constexpr ~DisplayOptions() noexcept = default;
    constexpr DisplayOptions() noexcept = default;
    constexpr DisplayOptions(const DisplayOptions &) noexcept = default;
    constexpr DisplayOptions(DisplayOptions &&) noexcept = default;
    constexpr DisplayOptions & operator=(const DisplayOptions &) noexcept = default;
    constexpr DisplayOptions & operator=(DisplayOptions &&) noexcept = default;
public:
    constexpr Self & setDpiAwareness(DpiAwareness policy) noexcept { m_dpi_awareness = policy; return *this; }
    constexpr Self & setHighResolutionTimer(bool enabled) noexcept { m_use_high_resolution_timer = enabled; return *this; }
public:
    [[nodiscard]] constexpr DpiAwareness getDpiAwareness() const noexcept { return m_dpi_awareness; }
    [[nodiscard]] constexpr bool isUsingHighResolutionTimer() const noexcept { return m_use_high_resolution_timer; }
private:
    DpiAwareness m_dpi_awareness = DpiAwareness::ePerMonitorV2;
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

#elif defined(__APPLE__)

class DisplayOptions
{
    using Self = DisplayOptions;
public:
    enum class ActivationPolicy : std::uint8_t
    {
        eRegular = 0,
        eAccessory,
        eRespectExisting,
    };
public:
    constexpr ~DisplayOptions() noexcept = default;
    constexpr DisplayOptions() noexcept = default;
    constexpr DisplayOptions(const DisplayOptions &) noexcept = default;
    constexpr DisplayOptions(DisplayOptions &&) noexcept = default;
    constexpr DisplayOptions & operator=(const DisplayOptions &) noexcept = default;
    constexpr DisplayOptions & operator=(DisplayOptions &&) noexcept = default;
public:
    constexpr Self & setActivationPolicy(ActivationPolicy policy) noexcept { m_activation_policy = policy; return *this; }
public:
    [[nodiscard]] constexpr ActivationPolicy getActivationPolicy() const noexcept { return m_activation_policy; }
private:
    ActivationPolicy m_activation_policy = ActivationPolicy::eRegular;
};

class WindowOptions
{
    using Self = WindowOptions;
public:
    enum class FullscreenStyle : std::uint8_t
    {
        eBorderless = 0,
        eNativeSpaces,
    };
public:
    constexpr ~WindowOptions() noexcept = default;
    constexpr WindowOptions() noexcept = default;
    constexpr WindowOptions(const WindowOptions &) noexcept = default;
    constexpr WindowOptions(WindowOptions &&) noexcept = default;
    constexpr WindowOptions & operator=(const WindowOptions &) noexcept = default;
    constexpr WindowOptions & operator=(WindowOptions &&) noexcept = default;
public:
    constexpr Self & setFullscreenStyle(FullscreenStyle style) noexcept { m_fullscreen_style = style; return *this; }
public:
    [[nodiscard]] constexpr FullscreenStyle getFullscreenStyle() const noexcept { return m_fullscreen_style; }
private:
    FullscreenStyle m_fullscreen_style = FullscreenStyle::eBorderless;
};

#elif defined(__linux__)

class DisplayOptions
{
    using Self = DisplayOptions;
public:
    enum class BackendPreference : std::uint8_t
    {
        eAuto = 0,
        ePreferXcb,
        eWaylandOnly,
        eXcbOnly,
    };
public:
    constexpr ~DisplayOptions() noexcept = default;
    constexpr DisplayOptions() noexcept = default;
    constexpr DisplayOptions(const DisplayOptions &) noexcept = default;
    constexpr DisplayOptions(DisplayOptions &&) noexcept = default;
    constexpr DisplayOptions & operator=(const DisplayOptions &) noexcept = default;
    constexpr DisplayOptions & operator=(DisplayOptions &&) noexcept = default;
public:
    constexpr Self & setBackendPreference(BackendPreference preference) noexcept { m_backend_preference = preference; return *this; }
public:
    [[nodiscard]] constexpr BackendPreference getBackendPreference() const noexcept { return m_backend_preference; }
private:
    BackendPreference m_backend_preference = BackendPreference::eAuto;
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
    constexpr Self & setAppId(std::string_view app_id) { m_app_id.assign(app_id); return *this; }
public:
    [[nodiscard]] constexpr std::string_view getAppId() const noexcept { return m_app_id; }
private:
    std::string m_app_id {};
};

#else

class DisplayOptions {};
class WindowOptions {};

#endif

} // namespace lcf::win::platform

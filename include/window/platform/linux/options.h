#pragma once

#include <window/config/macros.h>

#include <cstdint>
#include <string>
#include <string_view>

LCF_WINDOW_EXPORT
namespace lcf::win::platform {

class DisplayOptions
{
    using Self = DisplayOptions;
public:
    enum class EBackendPreference : std::uint8_t
    {
        Auto = 0,
        PreferXcb,
        WaylandOnly,
        XcbOnly,
    };
public:
    constexpr ~DisplayOptions() noexcept = default;
    constexpr DisplayOptions() noexcept = default;
    constexpr DisplayOptions(const DisplayOptions &) noexcept = default;
    constexpr DisplayOptions(DisplayOptions &&) noexcept = default;
    constexpr DisplayOptions & operator=(const DisplayOptions &) noexcept = default;
    constexpr DisplayOptions & operator=(DisplayOptions &&) noexcept = default;
public:
    constexpr Self & setBackendPreference(EBackendPreference preference) noexcept { m_backend_preference = preference; return *this; }
public:
    constexpr EBackendPreference getBackendPreference() const noexcept { return m_backend_preference; }
private:
    EBackendPreference m_backend_preference = EBackendPreference::Auto;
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
    constexpr std::string_view getAppId() const noexcept { return m_app_id; }
private:
    std::string m_app_id {};
};

} // namespace lcf::win::platform

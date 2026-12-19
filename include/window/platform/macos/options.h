#pragma once

#include <window/config/macros.h>

#include <cstdint>

LCF_WINDOW_EXPORT
namespace lcf::win::platform {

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
    constexpr ActivationPolicy getActivationPolicy() const noexcept { return m_activation_policy; }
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
    constexpr FullscreenStyle getFullscreenStyle() const noexcept { return m_fullscreen_style; }
private:
    FullscreenStyle m_fullscreen_style = FullscreenStyle::eBorderless;
};

} // namespace lcf::win::platform

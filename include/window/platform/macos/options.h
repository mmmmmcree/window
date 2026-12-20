#pragma once

#include <window/config/macros.h>

#include <cstdint>

LCF_WINDOW_EXPORT
namespace lcf::win::platform {

class DisplayOptions
{
    using Self = DisplayOptions;
public:
    enum class EActivationPolicy : std::uint8_t
    {
        Regular = 0,
        Accessory,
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
    constexpr Self & setActivationPolicy(EActivationPolicy policy) noexcept { m_activation_policy = policy; return *this; }
public:
    constexpr EActivationPolicy getActivationPolicy() const noexcept { return m_activation_policy; }
private:
    EActivationPolicy m_activation_policy = EActivationPolicy::Regular;
};

class WindowOptions
{
    using Self = WindowOptions;
public:
    enum class EFullscreenStyle : std::uint8_t
    {
        Borderless = 0,
        NativeSpaces,
    };
public:
    constexpr ~WindowOptions() noexcept = default;
    constexpr WindowOptions() noexcept = default;
    constexpr WindowOptions(const WindowOptions &) noexcept = default;
    constexpr WindowOptions(WindowOptions &&) noexcept = default;
    constexpr WindowOptions & operator=(const WindowOptions &) noexcept = default;
    constexpr WindowOptions & operator=(WindowOptions &&) noexcept = default;
public:
    constexpr Self & setFullscreenStyle(EFullscreenStyle style) noexcept { m_fullscreen_style = style; return *this; }
public:
    constexpr EFullscreenStyle getFullscreenStyle() const noexcept { return m_fullscreen_style; }
private:
    EFullscreenStyle m_fullscreen_style = EFullscreenStyle::Borderless;
};

} // namespace lcf::win::platform

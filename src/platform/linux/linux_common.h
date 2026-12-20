#pragma once

#include "platform/platform.h"

#include <window/config/defaults.h>
#include <window/utils/enum_flags.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <new>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>
#include <utility>

#include <cerrno>
#include <sys/eventfd.h>
#include <unistd.h>

namespace lcf::win::details::platform::linux_detail {

namespace stdr = std::ranges;
using clock_t = std::chrono::steady_clock;

inline constexpr std::size_t k_linux_backend_storage_bytes = k_platform_display_storage_bytes - alignof(std::max_align_t);

struct alignas(std::max_align_t) LinuxDisplayStorage
{
    EBackendKind m_backend_kind = EBackendKind::Unknown;
    alignas(std::max_align_t) std::byte m_backend_storage[k_linux_backend_storage_bytes] {};
};

static_assert(sizeof(LinuxDisplayStorage) <= sizeof(PlatformDisplayStorage));
static_assert(alignof(LinuxDisplayStorage) <= alignof(PlatformDisplayStorage));

inline LinuxDisplayStorage & as_linux_display(PlatformDisplayStorage & storage) noexcept
{ return *std::launder(reinterpret_cast<LinuxDisplayStorage *>(storage.m_bytes)); }

inline const LinuxDisplayStorage & as_linux_display(const PlatformDisplayStorage & storage) noexcept
{ return *std::launder(reinterpret_cast<const LinuxDisplayStorage *>(storage.m_bytes)); }

class WakeEventFd
{
public:
    bool open() noexcept
    {
        const int fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
        m_event_fd.store(fd, std::memory_order_release);
        return fd >= 0;
    }
    void close() noexcept
    {
        if (const int fd = m_event_fd.exchange(-1, std::memory_order_acq_rel); fd >= 0) { ::close(fd); }
    }
    void signal() const noexcept
    {
        const int fd = m_event_fd.load(std::memory_order_acquire);
        if (fd < 0) { return; }
        const std::uint64_t one = 1u;
        while (::write(fd, &one, sizeof(one)) < 0 and errno == EINTR) {}
    }
    void drain() const noexcept
    {
        const int fd = m_event_fd.load(std::memory_order_acquire);
        if (fd < 0) { return; }
        std::uint64_t value = 0;
        while (true) {
            const ssize_t count = ::read(fd, &value, sizeof(value));
            if (count == 0 or (count < 0 and errno != EINTR)) { break; }
        }
    }
    int getFd() const noexcept { return m_event_fd.load(std::memory_order_acquire); }
private:
    std::atomic<int> m_event_fd {-1};
};

inline int compute_poll_timeout_ms(std::optional<clock_t::time_point> deadline) noexcept
{
    if (not deadline) { return -1; }
    const auto now = clock_t::now();
    if (*deadline <= now) { return 0; }
    const auto remaining_us = std::chrono::duration_cast<std::chrono::microseconds>(*deadline - now).count();
    const auto ms = (remaining_us + 999) / 1000;
    return static_cast<int>(std::min<std::int64_t>(ms, std::numeric_limits<int>::max()));
}

inline void copy_utf8_truncated(std::string_view src, std::span<char> dst) noexcept
{
    if (dst.empty()) { return; }
    std::size_t copy_length = std::min(src.size(), dst.size() - 1u);
    if (copy_length < src.size()) {
        while (copy_length > 0u and (static_cast<unsigned char>(src[copy_length]) & 0xC0u) == 0x80u) { --copy_length; }
    }
    if (copy_length > 0u) { stdr::copy(src.substr(0u, copy_length), dst.begin()); }
    dst[copy_length] = '\0';
}

inline std::uint32_t scale_logical_to_pixel(std::uint32_t logical, float scale) noexcept
{
    return std::max<std::uint32_t>(1u, static_cast<std::uint32_t>(std::lround(static_cast<double>(logical) * static_cast<double>(scale))));
}

inline std::uint32_t scale_pixel_to_logical(std::uint32_t pixel, float scale) noexcept
{
    return std::max<std::uint32_t>(1u, static_cast<std::uint32_t>(std::lround(static_cast<double>(pixel) / static_cast<double>(scale))));
}

inline MonitorInfo make_fallback_display_info() noexcept
{
    return MonitorInfo {
        .m_id = 0u,
        .m_origin = {0, 0},
        .m_pixel_size = config::k_fallback_monitor_pixel_size,
        .m_work_origin = {0, 0},
        .m_work_size = config::k_fallback_monitor_pixel_size,
        .m_scale = {1.0f, 1.0f},
        .m_refresh_rate_hz = 60.0f,
        .m_is_primary = true,
    };
}

inline LogicalSize resolve_initial_logical_size(const WindowOptions & options, const MonitorInfo & primary) noexcept
{
    if (const auto ratio = options.getSizeRatio()) {
        std::uint32_t work_width = primary.m_pixel_size.m_width;
        if (primary.m_work_size.m_width > 0u) { work_width = primary.m_work_size.m_width; }
        std::uint32_t work_height = primary.m_pixel_size.m_height;
        if (primary.m_work_size.m_height > 0u) { work_height = primary.m_work_size.m_height; }
        const auto pixel_width = std::max<std::uint32_t>(1u, static_cast<std::uint32_t>(std::lround(static_cast<double>(work_width) * ratio->first)));
        const auto pixel_height = std::max<std::uint32_t>(1u, static_cast<std::uint32_t>(std::lround(static_cast<double>(work_height) * ratio->second)));
        return {scale_pixel_to_logical(pixel_width, primary.m_scale.m_x), scale_pixel_to_logical(pixel_height, primary.m_scale.m_x)};
    }
    return options.getLogicalSize();
}

constexpr char key_code_to_ascii(EKeyCode key, EKeyModifierFlags modifiers) noexcept
{
    if (utils::has_any_flags(modifiers, EKeyModifierFlags::Control | EKeyModifierFlags::Alt | EKeyModifierFlags::Super)) { return '\0'; }
    const bool shift = utils::has_flags(modifiers, EKeyModifierFlags::Shift);
    const bool caps = utils::has_flags(modifiers, EKeyModifierFlags::CapsLock);
    const auto key_value = std::to_underlying(key);
    if (key_value >= std::to_underlying(EKeyCode::A) and key_value <= std::to_underlying(EKeyCode::Z)) {
        char base = 'a';
        if (shift != caps) { base = 'A'; }
        return static_cast<char>(base + (key_value - std::to_underlying(EKeyCode::A)));
    }
    if (key_value >= std::to_underlying(EKeyCode::Digit0) and key_value <= std::to_underlying(EKeyCode::Digit9)) {
        constexpr std::array<char, 10> k_shifted {')', '!', '@', '#', '$', '%', '^', '&', '*', '('};
        const auto digit_index = static_cast<std::size_t>(key_value - std::to_underlying(EKeyCode::Digit0));
        if (shift) { return k_shifted[digit_index]; }
        return static_cast<char>('0' + digit_index);
    }
    if (key_value >= std::to_underlying(EKeyCode::Kp0) and key_value <= std::to_underlying(EKeyCode::Kp9)) {
        return static_cast<char>('0' + (key_value - std::to_underlying(EKeyCode::Kp0)));
    }
    switch (key) {
        case EKeyCode::Space: { return ' '; }
        case EKeyCode::Minus: { if (shift) { return '_'; } return '-'; }
        case EKeyCode::Equal: { if (shift) { return '+'; } return '='; }
        case EKeyCode::LeftBracket: { if (shift) { return '{'; } return '['; }
        case EKeyCode::RightBracket: { if (shift) { return '}'; } return ']'; }
        case EKeyCode::Backslash: { if (shift) { return '|'; } return '\\'; }
        case EKeyCode::Semicolon: { if (shift) { return ':'; } return ';'; }
        case EKeyCode::Apostrophe: { if (shift) { return '"'; } return '\''; }
        case EKeyCode::Grave: { if (shift) { return '~'; } return '`'; }
        case EKeyCode::Comma: { if (shift) { return '<'; } return ','; }
        case EKeyCode::Period: { if (shift) { return '>'; } return '.'; }
        case EKeyCode::Slash: { if (shift) { return '?'; } return '/'; }
        case EKeyCode::KpDecimal: { return '.'; }
        case EKeyCode::KpDivide: { return '/'; }
        case EKeyCode::KpMultiply: { return '*'; }
        case EKeyCode::KpSubtract: { return '-'; }
        case EKeyCode::KpAdd: { return '+'; }
        case EKeyCode::KpEqual: { return '='; }
        default: { return '\0'; }
    }
}

inline void emit_ascii_text(DisplayHost host, WindowId id, EKeyCode key, EKeyModifierFlags modifiers) noexcept
{
    const char ch = key_code_to_ascii(key, modifiers);
    if (ch == '\0') { return; }
    TextInputEvent event {};
    event.m_utf8[0] = ch;
    event.m_length = 1u;
    host.pushEvent(Event {.m_window_id = id, .m_payload = event});
}

} // namespace lcf::win::details::platform::linux_detail

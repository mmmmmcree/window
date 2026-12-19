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
    BackendKind m_backend_kind = BackendKind::eUnknown;
    alignas(std::max_align_t) std::byte m_backend_storage[k_linux_backend_storage_bytes] {};
};

static_assert(sizeof(LinuxDisplayStorage) <= sizeof(PlatformDisplayStorage));
static_assert(alignof(LinuxDisplayStorage) <= alignof(PlatformDisplayStorage));

inline LinuxDisplayStorage & as_linux_display(PlatformDisplayStorage & s) noexcept
{ return *std::launder(reinterpret_cast<LinuxDisplayStorage *>(s.m_bytes)); }

inline const LinuxDisplayStorage & as_linux_display(const PlatformDisplayStorage & s) noexcept
{ return *std::launder(reinterpret_cast<const LinuxDisplayStorage *>(s.m_bytes)); }

class WakeEventFd
{
public:
    bool open() noexcept
    {
        const int fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
        m_fd.store(fd, std::memory_order_release);
        return fd >= 0;
    }
    void close() noexcept
    {
        if (const int fd = m_fd.exchange(-1, std::memory_order_acq_rel); fd >= 0) { ::close(fd); }
    }
    void signal() const noexcept
    {
        const int fd = m_fd.load(std::memory_order_acquire);
        if (fd < 0) { return; }
        const std::uint64_t one = 1u;
        while (::write(fd, &one, sizeof(one)) < 0 and errno == EINTR) {}
    }
    void drain() const noexcept
    {
        const int fd = m_fd.load(std::memory_order_acquire);
        if (fd < 0) { return; }
        std::uint64_t val = 0;
        while (true) {
            const ssize_t count = ::read(fd, &val, sizeof(val));
            if (count == 0 or (count < 0 and errno != EINTR)) { break; }
        }
    }
    int getFd() const noexcept { return m_fd.load(std::memory_order_acquire); }
private:
    std::atomic<int> m_fd {-1};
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
    std::size_t n = std::min(src.size(), dst.size() - 1u);
    if (n < src.size()) {
        while (n > 0u and (static_cast<unsigned char>(src[n]) & 0xC0u) == 0x80u) { --n; }
    }
    if (n > 0u) { stdr::copy(src.substr(0u, n), dst.begin()); }
    dst[n] = '\0';
}

inline std::uint32_t scale_logical_to_pixel(std::uint32_t logical, float scale) noexcept
{
    return std::max<std::uint32_t>(1u, static_cast<std::uint32_t>(std::lround(static_cast<double>(logical) * static_cast<double>(scale))));
}

inline std::uint32_t scale_pixel_to_logical(std::uint32_t pixel, float scale) noexcept
{
    if (pixel == 0u) { return 0u; }
    double s = 1.0;
    if (scale > 0.0f) { s = static_cast<double>(scale); }
    return std::max<std::uint32_t>(1u, static_cast<std::uint32_t>(std::lround(static_cast<double>(pixel) / s)));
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
        float scale = 1.0f;
        if (primary.m_scale.m_x > 0.0f) { scale = primary.m_scale.m_x; }
        std::uint32_t work_w = primary.m_pixel_size.m_width;
        if (primary.m_work_size.m_width > 0u) { work_w = primary.m_work_size.m_width; }
        std::uint32_t work_h = primary.m_pixel_size.m_height;
        if (primary.m_work_size.m_height > 0u) { work_h = primary.m_work_size.m_height; }
        const auto pw = std::max<std::uint32_t>(1u, static_cast<std::uint32_t>(std::lround(static_cast<double>(work_w) * ratio->first)));
        const auto ph = std::max<std::uint32_t>(1u, static_cast<std::uint32_t>(std::lround(static_cast<double>(work_h) * ratio->second)));
        return {scale_pixel_to_logical(pw, scale), scale_pixel_to_logical(ph, scale)};
    }
    return options.getLogicalSize();
}

constexpr char key_code_to_ascii(KeyCode key, KeyModifierFlags modifiers) noexcept
{
    if (utils::has_any_flags(modifiers, KeyModifierFlags::eControl | KeyModifierFlags::eAlt | KeyModifierFlags::eSuper)) { return '\0'; }
    const bool shift = utils::has_flags(modifiers, KeyModifierFlags::eShift);
    const bool caps = utils::has_flags(modifiers, KeyModifierFlags::eCapsLock);
    const auto u = std::to_underlying(key);
    if (u >= std::to_underlying(KeyCode::eA) and u <= std::to_underlying(KeyCode::eZ)) {
        char base = 'a';
        if (shift != caps) { base = 'A'; }
        return static_cast<char>(base + (u - std::to_underlying(KeyCode::eA)));
    }
    if (u >= std::to_underlying(KeyCode::eDigit0) and u <= std::to_underlying(KeyCode::eDigit9)) {
        constexpr std::array<char, 10> k_shifted {')', '!', '@', '#', '$', '%', '^', '&', '*', '('};
        const auto idx = static_cast<std::size_t>(u - std::to_underlying(KeyCode::eDigit0));
        if (shift) { return k_shifted[idx]; }
        return static_cast<char>('0' + idx);
    }
    if (u >= std::to_underlying(KeyCode::eKp0) and u <= std::to_underlying(KeyCode::eKp9)) {
        return static_cast<char>('0' + (u - std::to_underlying(KeyCode::eKp0)));
    }
    switch (key) {
        case KeyCode::eSpace: { return ' '; }
        case KeyCode::eMinus: { if (shift) { return '_'; } return '-'; }
        case KeyCode::eEqual: { if (shift) { return '+'; } return '='; }
        case KeyCode::eLeftBracket: { if (shift) { return '{'; } return '['; }
        case KeyCode::eRightBracket: { if (shift) { return '}'; } return ']'; }
        case KeyCode::eBackslash: { if (shift) { return '|'; } return '\\'; }
        case KeyCode::eSemicolon: { if (shift) { return ':'; } return ';'; }
        case KeyCode::eApostrophe: { if (shift) { return '"'; } return '\''; }
        case KeyCode::eGrave: { if (shift) { return '~'; } return '`'; }
        case KeyCode::eComma: { if (shift) { return '<'; } return ','; }
        case KeyCode::ePeriod: { if (shift) { return '>'; } return '.'; }
        case KeyCode::eSlash: { if (shift) { return '?'; } return '/'; }
        case KeyCode::eKpDecimal: { return '.'; }
        case KeyCode::eKpDivide: { return '/'; }
        case KeyCode::eKpMultiply: { return '*'; }
        case KeyCode::eKpSubtract: { return '-'; }
        case KeyCode::eKpAdd: { return '+'; }
        case KeyCode::eKpEqual: { return '='; }
        default: { return '\0'; }
    }
}

inline void emit_ascii_text(DisplayHost host, WindowId id, KeyCode key, KeyModifierFlags modifiers) noexcept
{
    const char ch = key_code_to_ascii(key, modifiers);
    if (ch == '\0') { return; }
    TextInputEvent event {};
    event.m_utf8[0] = ch;
    event.m_length = 1u;
    host.pushEvent(Event {.m_window_id = id, .m_payload = event});
}

} // namespace lcf::win::details::platform::linux_detail

#include <window/core/error.h>

#include <string>
#include <string_view>

namespace lcf::win {

namespace {

constexpr std::string_view error_message(errc value) noexcept
{
    switch (value) {
        case errc::invalid_argument: { return "invalid window argument"; }
        case errc::invalid_queue_capacity: { return "event queue capacity must be greater than zero"; }
        case errc::invalid_window_limit: { return "max window count must be greater than zero"; }
        case errc::out_of_memory: { return "backing memory resource exhausted"; }
        case errc::platform_init_failed: { return "failed to initialize native windowing backend"; }
        case errc::platform_not_supported: { return "native windowing backend is not implemented on this platform"; }
        case errc::display_query_failed: { return "failed to query native display information"; }
        case errc::window_creation_failed: { return "failed to create native window"; }
        case errc::window_not_created: { return "window handle is null or already destroyed"; }
        case errc::window_limit_reached: { return "display max window capacity reached"; }
        case errc::wrong_thread: { return "operation must be invoked on the Display owner thread"; }
        case errc::native_handle_unavailable: { return "native window handle is unavailable"; }
        case errc::cursor_capture_failed: { return "failed to change cursor lock or capture mode"; }
        case errc::unexpected_exception: { return "unexpected exception across window boundary"; }
        default: { return "unknown lcf.window error"; }
    }
}

class WindowErrorCategory final : public std::error_category
{
public:
    const char * name() const noexcept override { return "lcf.window"; }
    std::string message(int value) const override { return std::string {error_message(static_cast<errc>(value))}; }
};

} // namespace

const std::error_category & error_category() noexcept
{
    static const WindowErrorCategory instance {};
    return instance;
}

} // namespace lcf::win

#include <window/core/error.h>

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

namespace lcf::win {

namespace {

[[nodiscard]] constexpr std::string_view error_message(int value) noexcept
{
    constexpr std::array<std::string_view, 15> k_messages {
        "success",
        "invalid window argument",
        "event queue capacity must be greater than zero",
        "max window count must be greater than zero",
        "backing memory resource exhausted",
        "failed to initialize native windowing backend",
        "native windowing backend is not implemented on this platform",
        "failed to query native display information",
        "failed to create native window",
        "window handle is null or already destroyed",
        "display max window capacity reached",
        "operation must be invoked on the Display owner thread",
        "native window handle is unavailable",
        "failed to change cursor lock or capture mode",
        "unexpected exception across window boundary",
    };
    const auto idx = static_cast<std::size_t>(value);
    return (value >= 0 and idx < k_messages.size()) ? k_messages[idx] : std::string_view {"unknown lcf.window error"};
}

class WindowErrorCategory final : public std::error_category
{
public:
    const char * name() const noexcept override { return "lcf.window"; }
    std::string message(int value) const override { return std::string {error_message(value)}; }
};

} // namespace

const std::error_category & error_category() noexcept
{
    static const WindowErrorCategory instance {};
    return instance;
}

} // namespace lcf::win

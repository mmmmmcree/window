#include <window/error.h>

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace lcf::win {

namespace {

constexpr std::array<std::string_view, 14> k_error_messages {{
    "success",
    "invalid window argument",
    "event queue capacity must be greater than zero",
    "max window count must be greater than zero",
    "backing memory resource exhausted",
    "failed to initialize native windowing backend",
    "native windowing backend is not implemented on this platform",
    "display is not active",
    "failed to query native monitor information",
    "failed to create native window",
    "window handle is null or no longer alive",
    "display max window capacity reached",
    "operation must be invoked on the Display owner thread",
    "unexpected exception across window boundary",
}};

class WindowErrorCategory final : public std::error_category
{
public:
    const char * name() const noexcept override { return "lcf.window"; }
    std::string message(int value) const override
    {
        if (value >= 0) {
            if (const auto message_index = static_cast<std::size_t>(value); message_index < k_error_messages.size()) {
                return std::string {k_error_messages[message_index]};
            }
        }
        return "unknown lcf.window error";
    }
};

} // namespace

const std::error_category & error_category() noexcept
{
    static const WindowErrorCategory k_category {};
    return k_category;
}

} // namespace lcf::win

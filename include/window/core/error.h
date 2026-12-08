#pragma once

#include <window/config/macros.h>
#include <window/export.h>

#include <system_error>
#include <utility>

LCF_WINDOW_EXPORT
namespace lcf::win {

enum class errc : int
{
    ok = 0,
    invalid_argument = 1,
    invalid_queue_capacity,
    invalid_window_limit,
    out_of_memory,
    platform_init_failed,
    platform_not_supported,
    display_query_failed,
    window_creation_failed,
    window_not_created,
    window_limit_reached,
    wrong_thread,
    native_handle_unavailable,
    cursor_capture_failed,
    unexpected_exception,
};

[[nodiscard]] LCF_WINDOW_API const std::error_category & error_category() noexcept;

[[nodiscard]] inline std::error_code make_error_code(errc value) noexcept { return {std::to_underlying(value), error_category()}; }

} // namespace lcf::win

namespace std {

template <>
struct is_error_code_enum<lcf::win::errc> : true_type {};

} // namespace std

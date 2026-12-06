module;

#include <algorithm>
#include <chrono>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <memory_resource>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <variant>

export module lcf.window;

#undef LCF_WINDOW_EXPORT
#define LCF_WINDOW_EXPORT export

#if defined(__clang__)
#pragma clang diagnostic push
#if __has_warning("-Winclude-angled-in-module-purview")
#pragma clang diagnostic ignored "-Winclude-angled-in-module-purview"
#endif
#endif

#include <window/window.h>

#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#undef LCF_WINDOW_EXPORT

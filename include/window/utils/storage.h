#pragma once

#include <window/config/macros.h>
#include <window/declarations/structs.h>
#include <window/export.h>

#include <concepts>
#include <cstddef>
#include <limits>
#include <type_traits>

LCF_WINDOW_EXPORT
namespace lcf::win {

class Display;
class DisplayOptions;

} // namespace lcf::win

LCF_WINDOW_EXPORT
namespace lcf::win::utils {

template <typename Value>
requires std::is_object_v<Value>
    and (not std::same_as<std::remove_cv_t<Value>, Display>)
constexpr StorageRequirements storage_requirements_of(std::size_t count = 1) noexcept
{
    if (not count) { return {}; }
    constexpr std::size_t k_max_size = std::numeric_limits<std::size_t>::max();
    if (count > k_max_size / sizeof(Value)) { return {k_max_size, alignof(Value)}; }
    return {sizeof(Value) * count, alignof(Value)};
}

namespace details {

LCF_WINDOW_API StorageRequirements display_storage_requirements(const DisplayOptions & options) noexcept;

constexpr StorageRequirements container_overhead(std::size_t count) noexcept
{
#if defined(_ITERATOR_DEBUG_LEVEL) && _ITERATOR_DEBUG_LEVEL != 0
    // MSVC allocates a two-pointer iterator proxy per container, even when empty.
    return storage_requirements_of<void *>(2u * count);
#else
    (void)count;
    return {};
#endif
}

} // namespace details

template <typename Target>
requires std::same_as<std::remove_cv_t<Target>, Display>
inline StorageRequirements storage_requirements_of(const DisplayOptions & options) noexcept
{ return details::display_storage_requirements(options); }

} // namespace lcf::win::utils

#pragma once

#include <window/config/macros.h>
#include <window/declarations/concepts.h>
#include <window/declarations/structs.h>
#include <window/export.h>

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <type_traits>

LCF_WINDOW_EXPORT
namespace lcf::win {

class DisplayOptions;

template <event_type_c EventT>
class BasicDisplay;

using Display = BasicDisplay<Event>;
using TimedDisplay = BasicDisplay<TimedEvent>;

[[nodiscard]] constexpr StorageRequirements operator+(StorageRequirements left, StorageRequirements right) noexcept
{ return left += right; }

template <typename Value>
requires std::is_object_v<Value>
    and (not std::same_as<std::remove_cv_t<Value>, Display>)
    and (not std::same_as<std::remove_cv_t<Value>, TimedDisplay>)
[[nodiscard]] constexpr StorageRequirements storage_requirements_of(std::size_t count = 1) noexcept
{
    if (not count) { return {}; }
    if (count > SIZE_MAX / sizeof(Value)) { return {SIZE_MAX, alignof(Value)}; }
    return {sizeof(Value) * count, alignof(Value)};
}

template <typename Target>
requires std::same_as<Target, Display> or std::same_as<Target, TimedDisplay>
[[nodiscard]] StorageRequirements storage_requirements_of(const DisplayOptions & options) noexcept;

template <>
[[nodiscard]] LCF_WINDOW_API StorageRequirements storage_requirements_of<Display>(const DisplayOptions & options) noexcept;

template <>
[[nodiscard]] LCF_WINDOW_API StorageRequirements storage_requirements_of<TimedDisplay>(const DisplayOptions & options) noexcept;

namespace details {

[[nodiscard]] constexpr StorageRequirements container_overhead(std::size_t count) noexcept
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

} // namespace lcf::win

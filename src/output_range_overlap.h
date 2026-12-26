#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>

namespace kua::proxy_internal::detail
{

// Detect overlap without allowing uintptr_t end-address overflow.
// An unrepresentable end address is treated conservatively as overlap.
inline bool output_ranges_overlap(const void* first,
                                  std::size_t first_size,
                                  const void* second,
                                  std::size_t second_size)
{
    if (!first || !second || first_size == 0 || second_size == 0)
        return false;

    const std::uintptr_t first_begin = reinterpret_cast<std::uintptr_t>(first);
    const std::uintptr_t second_begin = reinterpret_cast<std::uintptr_t>(second);
    const std::uintptr_t maximum = std::numeric_limits<std::uintptr_t>::max();
    if (first_size > maximum - first_begin || second_size > maximum - second_begin)
        return true;

    const std::uintptr_t first_end = first_begin + first_size;
    const std::uintptr_t second_end = second_begin + second_size;
    return first_begin < second_end && second_begin < first_end;
}

} // namespace kua::proxy_internal::detail

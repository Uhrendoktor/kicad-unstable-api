#pragma once

#include <wx/string.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>

namespace kua::proxy_internal::detail
{

// Detect overlap without allowing uintptr_t end-address overflow.
inline bool output_ranges_overlap(
    const void* first,
    size_t first_size,
    const void* second,
    size_t second_size
)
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

// Copy UTF-8 into a fixed-capacity output buffer. The output is always
// NUL-terminated when capacity is nonzero; long values are truncated.
inline void write_utf8_truncated(const wxString& value, char* buffer, uint32_t capacity)
{
    if (!buffer || capacity == 0)
        return;

    const wxScopedCharBuffer utf8 = value.utf8_str();
    const char* source = utf8.data();
    const size_t count = source ? std::min<size_t>(std::strlen(source), capacity - 1) : 0;
    if (count)
        std::memcpy(buffer, source, count);
    buffer[count] = '\0';
}

// Return the required UTF-8 byte count (excluding the NUL). A supplied buffer
// is NUL-terminated and receives as much data as fits.
inline int32_t write_utf8_with_length(const wxString& value, char* buffer, uint32_t capacity)
{
    const wxScopedCharBuffer utf8 = value.utf8_str();
    const char* source = utf8.data();
    const size_t length = source ? std::strlen(source) : 0;
    if (length > static_cast<size_t>(std::numeric_limits<int32_t>::max()))
        return -1;

    if (buffer && capacity > 0) {
        const size_t copied = std::min(length, static_cast<size_t>(capacity - 1));
        if (copied)
            std::memcpy(buffer, source, copied);
        buffer[copied] = '\0';
    }

    return static_cast<int32_t>(length);
}

// Copy an already UTF-8 encoded value only when the complete string fits.
// No output bytes are written on failure.
inline bool write_string_exact(const std::string& value, char* buffer, uint32_t capacity)
{
    if (!buffer || capacity == 0 || value.size() >= capacity)
        return false;
    if (!value.empty())
        std::memcpy(buffer, value.data(), value.size());
    buffer[value.size()] = '\0';
    return true;
}

} // namespace kua::proxy_internal::detail

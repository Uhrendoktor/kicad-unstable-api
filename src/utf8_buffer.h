#pragma once

#include <wx/string.h>

#include "output_range_overlap.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>

namespace kua::proxy_internal::detail
{

// Return the largest prefix of valid UTF-8 that fits within maximum_bytes.
// The source must be a NUL-terminated, well-formed UTF-8 string.
inline size_t utf8_complete_prefix_size(const char* source, size_t length, size_t maximum_bytes)
{
    const size_t count = std::min(length, maximum_bytes);
    if (count == 0 || count == length)
        return count;

    // If the first excluded byte is a continuation byte, the copied prefix
    // ended inside that code point. Back up to its leading byte.
    size_t prefix_size = count;
    while (prefix_size > 0 && (static_cast<unsigned char>(source[prefix_size]) & 0xC0) == 0x80)
        --prefix_size;

    return prefix_size;
}

// Copy UTF-8 into a fixed-capacity output buffer. The output is always
// NUL-terminated when capacity is nonzero; truncation never splits a code point.
inline void write_utf8_truncated(const wxString& value, char* buffer, uint32_t capacity)
{
    if (!buffer || capacity == 0)
        return;

    const wxScopedCharBuffer utf8 = value.utf8_str();
    const char* source = utf8.data();
    const size_t length = source ? std::strlen(source) : 0;
    const size_t count = source ? utf8_complete_prefix_size(source, length, capacity - 1) : 0;
    if (count)
        std::memcpy(buffer, source, count);
    buffer[count] = '\0';
}

// Return the required UTF-8 byte count (excluding the NUL). A supplied buffer
// is NUL-terminated and receives the largest complete UTF-8 prefix that fits.
inline int32_t write_utf8_with_length(const wxString& value, char* buffer, uint32_t capacity)
{
    const wxScopedCharBuffer utf8 = value.utf8_str();
    const char* source = utf8.data();
    const size_t length = source ? std::strlen(source) : 0;
    if (length > static_cast<size_t>(std::numeric_limits<int32_t>::max()))
        return -1;

    if (buffer && capacity > 0) {
        const size_t copied = utf8_complete_prefix_size(source, length, static_cast<size_t>(capacity - 1));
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

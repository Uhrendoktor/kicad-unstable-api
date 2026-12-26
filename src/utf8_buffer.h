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

// Return the largest UTF-8 prefix no longer than max_bytes that ends at a code-point boundary.
// The source is produced by wxString::utf8_str() and is expected to contain valid UTF-8.
inline size_t utf8_complete_prefix_size(const char* source, size_t length, size_t max_bytes) noexcept
{
    size_t count = std::min(length, max_bytes);
    if (count < length && (static_cast<unsigned char>(source[count]) & 0xC0) == 0x80) {
        while (count > 0 && (static_cast<unsigned char>(source[count]) & 0xC0) == 0x80)
            --count;
    }

    return count;
}

// Copy UTF-8 into a fixed-capacity output buffer. The output is always
// NUL-terminated when capacity is nonzero; truncation stops at a complete UTF-8 code-point boundary.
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
        const size_t copied = source ? utf8_complete_prefix_size(source, length, capacity - 1) : 0;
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

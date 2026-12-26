#include "utf8_buffer.h"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace
{

using kua::proxy_internal::detail::utf8_complete_prefix_size;
using kua::proxy_internal::detail::write_string_exact;
using kua::proxy_internal::detail::write_utf8_truncated;
using kua::proxy_internal::detail::write_utf8_with_length;

[[noreturn]] void fail(const char* message)
{
    std::cerr << "FAIL: " << message << '\n';
    std::exit(1);
}

void check(bool condition, const char* message)
{
    if (!condition)
        fail(message);
}

void test_write_utf8_truncated()
{
    const wxString value("abcdef");

    std::array<char, 5> full{};
    full.fill('#');
    write_utf8_truncated(value, full.data(), static_cast<std::uint32_t>(full.size()));
    check(std::string(full.data()) == "abcd", "truncated writer must copy capacity minus one bytes");
    check(full[4] == '\0', "truncated writer must terminate a full buffer");

    std::array<char, 2> short_buffer{};
    short_buffer.fill('#');
    write_utf8_truncated(value, short_buffer.data(), static_cast<std::uint32_t>(short_buffer.size()));
    check(short_buffer[0] == 'a' && short_buffer[1] == '\0', "truncated writer must terminate a one-byte payload");

    std::array<char, 1> terminator_only{'#'};
    write_utf8_truncated(value, terminator_only.data(), 1);
    check(terminator_only[0] == '\0', "capacity one must produce an empty terminated string");

    std::array<char, 2> untouched{'#', 'x'};
    write_utf8_truncated(value, untouched.data(), 0);
    check(untouched[0] == '#' && untouched[1] == 'x', "zero capacity must leave output unchanged");
    write_utf8_truncated(value, nullptr, 2);
    check(untouched[0] == '#' && untouched[1] == 'x', "null output must be ignored");

    std::array<char, 2> empty_output{};
    empty_output.fill('#');
    write_utf8_truncated(wxString(""), empty_output.data(), 2);
    check(empty_output[0] == '\0', "empty input must still initialise a supplied output buffer");
}

void test_write_utf8_with_length()
{
    const wxString value("abcdef");
    std::array<char, 4> output{};
    output.fill('#');

    const std::int32_t required =
        write_utf8_with_length(value, output.data(), static_cast<std::uint32_t>(output.size()));
    check(required == 6, "length writer must return the full UTF-8 byte count");
    check(std::string(output.data()) == "abc", "length writer must copy the available payload bytes");
    check(output[3] == '\0', "length writer must terminate a short output buffer");

    std::array<char, 2> terminator_only{};
    terminator_only.fill('#');
    check(write_utf8_with_length(value, terminator_only.data(), 1) == 6,
          "capacity-one length query must still return the required byte count");
    check(terminator_only[0] == '\0', "capacity-one length writer must initialise the terminator");

    std::array<char, 2> untouched{'#', 'x'};
    check(write_utf8_with_length(value, untouched.data(), 0) == 6,
          "zero-capacity length query must return the required byte count");
    check(untouched[0] == '#' && untouched[1] == 'x', "zero-capacity length query must not write output bytes");
    check(write_utf8_with_length(value, nullptr, 4) == 6,
          "null-buffer length query must return the required byte count");

    std::array<char, 2> empty_output{};
    empty_output.fill('#');
    check(write_utf8_with_length(wxString(""), empty_output.data(), 2) == 0,
          "empty input must report zero required bytes");
    check(empty_output[0] == '\0', "empty length output must be NUL-terminated");
}

void test_write_string_exact()
{
    std::array<char, 5> output{};
    output.fill('#');

    check(!write_string_exact("abcd", nullptr, 5), "exact writer must reject a null buffer");
    check(!write_string_exact("abcd", output.data(), 0), "exact writer must reject zero capacity");
    check(!write_string_exact("abcde", output.data(), 5), "exact writer must reject a payload without terminator room");
    check(output[0] == '#' && output[1] == '#' && output[2] == '#' && output[3] == '#' && output[4] == '#',
          "failed exact writes must leave every output byte unchanged");

    check(write_string_exact("abcd", output.data(), static_cast<std::uint32_t>(output.size())),
          "exact writer must accept payload plus one terminator byte");
    check(std::string(output.data()) == "abcd", "exact writer must copy the complete payload");
    check(output[4] == '\0', "exact writer must append the terminator");

    std::array<char, 1> empty_output{'#'};
    check(write_string_exact("", empty_output.data(), 1), "empty string must fit in a one-byte buffer");
    check(empty_output[0] == '\0', "empty exact write must initialise the terminator");

    std::array<char, 1> unchanged{'#'};
    check(!write_string_exact("", unchanged.data(), 0), "empty string must still reject zero capacity");
    check(unchanged[0] == '#', "zero-capacity empty write must not modify output");
}

void test_multibyte_utf8_byte_counts()
{
    const wxString value("A\xC3\xA9Z");

    std::array<char, 4> truncated{};
    write_utf8_truncated(value, truncated.data(), static_cast<std::uint32_t>(truncated.size()));
    check(truncated[0] == 'A' && static_cast<unsigned char>(truncated[1]) == 0xC3 &&
              static_cast<unsigned char>(truncated[2]) == 0xA9 && truncated[3] == '\0',
          "truncating writer must count UTF-8 bytes and preserve a complete multibyte prefix");

    check(write_utf8_with_length(value, nullptr, 0) == 4,
          "null-buffer Unicode length query must still report the full UTF-8 byte count");

    std::array<char, 4> with_length{};
    check(write_utf8_with_length(value, with_length.data(), static_cast<std::uint32_t>(with_length.size())) == 4,
          "length writer must report UTF-8 byte length rather than character count");
    check(with_length[0] == 'A' && static_cast<unsigned char>(with_length[1]) == 0xC3 &&
              static_cast<unsigned char>(with_length[2]) == 0xA9 && with_length[3] == '\0',
          "length writer must copy the complete multibyte prefix and terminate it");

    const std::string exact_value("A\xC3\xA9");
    std::array<char, 4> exact{};
    check(write_string_exact(exact_value, exact.data(), static_cast<std::uint32_t>(exact.size())),
          "exact writer must include multibyte UTF-8 payload bytes in its capacity check");
    check(std::string(exact.data(), exact_value.size()) == exact_value && exact[3] == '\0',
          "exact writer must preserve the complete multibyte payload");

    std::array<char, 3> too_small{'#', '#', '#'};
    check(!write_string_exact(exact_value, too_small.data(), static_cast<std::uint32_t>(too_small.size())),
          "exact writer must reject multibyte data without terminator room");
    check(too_small[0] == '#' && too_small[1] == '#' && too_small[2] == '#',
          "failed multibyte exact writes must leave the entire buffer unchanged");
}

void test_utf8_truncation_never_splits_code_points()
{
    const wxString two_byte_value("A\xC3\xA9Z");
    std::array<char, 3> truncated_two_byte{'#', '#', '#'};
    write_utf8_truncated(two_byte_value, truncated_two_byte.data(),
                         static_cast<std::uint32_t>(truncated_two_byte.size()));
    check(truncated_two_byte[0] == 'A' && truncated_two_byte[1] == '\0',
          "truncating writer must back off before a partially fitting two-byte code point");
    check(truncated_two_byte[2] == '#', "truncating writer must not overwrite bytes after its terminator");

    std::array<char, 3> with_length_two_byte{'#', '#', '#'};
    check(write_utf8_with_length(two_byte_value, with_length_two_byte.data(),
                                 static_cast<std::uint32_t>(with_length_two_byte.size())) == 4,
          "length writer must report the complete UTF-8 byte count when it backs off a partial code point");
    check(with_length_two_byte[0] == 'A' && with_length_two_byte[1] == '\0',
          "length writer must copy only complete code points");

    const wxString three_byte_value("A\xE2\x82\xACZ");
    std::array<char, 3> truncated_three_byte{'#', '#', '#'};
    write_utf8_truncated(three_byte_value, truncated_three_byte.data(),
                         static_cast<std::uint32_t>(truncated_three_byte.size()));
    check(truncated_three_byte[0] == 'A' && truncated_three_byte[1] == '\0' && truncated_three_byte[2] == '#',
          "truncating writer must back off before a partially fitting three-byte code point");

    std::array<char, 3> with_length_three_byte{'#', '#', '#'};
    check(write_utf8_with_length(three_byte_value, with_length_three_byte.data(),
                                 static_cast<std::uint32_t>(with_length_three_byte.size())) == 5,
          "length writer must retain the full byte count when it backs off a partial three-byte code point");
    check(with_length_three_byte[0] == 'A' && with_length_three_byte[1] == '\0' && with_length_three_byte[2] == '#',
          "length writer must copy only complete three-byte code points");

    std::array<char, 5> full_three_byte{'#', '#', '#', '#', '#'};
    write_utf8_truncated(three_byte_value, full_three_byte.data(), static_cast<std::uint32_t>(full_three_byte.size()));
    check(full_three_byte[0] == 'A' && static_cast<unsigned char>(full_three_byte[1]) == 0xE2 &&
              static_cast<unsigned char>(full_three_byte[2]) == 0x82 &&
              static_cast<unsigned char>(full_three_byte[3]) == 0xAC && full_three_byte[4] == '\0',
          "truncating writer must preserve a complete three-byte code point when it fits");

    std::array<char, 5> full_three_byte_with_length{'#', '#', '#', '#', '#'};
    check(write_utf8_with_length(three_byte_value, full_three_byte_with_length.data(),
                                 static_cast<std::uint32_t>(full_three_byte_with_length.size())) == 5,
          "length writer must report the complete byte count for a fitting three-byte prefix");
    check(full_three_byte_with_length[0] == 'A' && static_cast<unsigned char>(full_three_byte_with_length[1]) == 0xE2 &&
              static_cast<unsigned char>(full_three_byte_with_length[2]) == 0x82 &&
              static_cast<unsigned char>(full_three_byte_with_length[3]) == 0xAC &&
              full_three_byte_with_length[4] == '\0',
          "length writer must preserve a complete three-byte code point when it fits");

    const wxString four_byte_value("\xF0\x9F\x8C\x8DZ");
    std::array<char, 3> truncated_four_byte{'#', '#', '#'};
    write_utf8_truncated(four_byte_value, truncated_four_byte.data(),
                         static_cast<std::uint32_t>(truncated_four_byte.size()));
    check(truncated_four_byte[0] == '\0',
          "truncating writer must omit a four-byte code point that cannot fit completely");

    std::array<char, 4> with_length_four_byte{'#', '#', '#', '#'};
    check(write_utf8_with_length(four_byte_value, with_length_four_byte.data(),
                                 static_cast<std::uint32_t>(with_length_four_byte.size())) == 5,
          "length writer must retain the full byte count when no four-byte code point fits");
    check(with_length_four_byte[0] == '\0', "length writer must not emit a partial four-byte code point");
    std::array<char, 5> full_four_byte{'#', '#', '#', '#', '#'};
    write_utf8_truncated(four_byte_value, full_four_byte.data(), static_cast<std::uint32_t>(full_four_byte.size()));
    check(static_cast<unsigned char>(full_four_byte[0]) == 0xF0 &&
              static_cast<unsigned char>(full_four_byte[1]) == 0x9F &&
              static_cast<unsigned char>(full_four_byte[2]) == 0x8C &&
              static_cast<unsigned char>(full_four_byte[3]) == 0x8D && full_four_byte[4] == '\0',
          "truncating writer must preserve a complete four-byte code point when it fits");

    std::array<char, 5> full_four_byte_with_length{'#', '#', '#', '#', '#'};
    check(write_utf8_with_length(four_byte_value, full_four_byte_with_length.data(),
                                 static_cast<std::uint32_t>(full_four_byte_with_length.size())) == 5,
          "length writer must report the complete byte count for a fitting four-byte prefix");
    check(static_cast<unsigned char>(full_four_byte_with_length[0]) == 0xF0 &&
              static_cast<unsigned char>(full_four_byte_with_length[1]) == 0x9F &&
              static_cast<unsigned char>(full_four_byte_with_length[2]) == 0x8C &&
              static_cast<unsigned char>(full_four_byte_with_length[3]) == 0x8D &&
              full_four_byte_with_length[4] == '\0',
          "length writer must preserve a complete four-byte code point when it fits");
}

size_t expected_utf8_prefix_size(const std::vector<size_t>& boundaries, size_t maximum_bytes)
{
    size_t expected = 0;
    for (const size_t boundary : boundaries) {
        if (boundary > maximum_bytes)
            break;
        expected = boundary;
    }
    return expected;
}

void test_deterministic_utf8_prefix_properties()
{
    // Build a reproducible UTF-8 corpus containing 1-, 2-, 3- and 4-byte
    // code points in a varied order. The helper's contract assumes valid UTF-8.
    static constexpr const char* two_byte_code_points[] = {"\xC2\xA2", "\xC3\xA9", "\xCE\xBB", "\xD0\xB6"};
    static constexpr const char* three_byte_code_points[] = {"\xE2\x82\xAC", "\xE4\xB8\xAD", "\xE2\x9C\x93",
                                                             "\xE3\x81\x82"};
    static constexpr const char* four_byte_code_points[] = {"\xF0\x9F\x8C\x8D", "\xF0\x9F\x98\x80", "\xF0\x9F\xA7\xAA",
                                                            "\xF0\x9F\x92\xBB"};

    std::string source;
    std::vector<size_t> code_point_boundaries;
    std::uint32_t state = UINT32_C(0x00C0FFEE);
    for (size_t index = 0; index < 160; ++index) {
        state = state * UINT32_C(1664525) + UINT32_C(1013904223);
        switch ((state >> 29U) & 3U) {
        case 0:
            source.push_back(static_cast<char>('a' + ((state >> 8U) % 26U)));
            break;
        case 1:
            source += two_byte_code_points[state % 4U];
            break;
        case 2:
            source += three_byte_code_points[state % 4U];
            break;
        default:
            source += four_byte_code_points[state % 4U];
            break;
        }
        code_point_boundaries.push_back(source.size());
    }

    check(!source.empty(), "generated UTF-8 property corpus must not be empty");
    const wxString value(source);

    // Check every possible prefix byte limit, including limits beyond the
    // source length. The expected answer comes from the independently recorded
    // code-point boundaries, not from the implementation under test.
    for (size_t maximum_bytes = 0; maximum_bytes <= source.size() + 2; ++maximum_bytes) {
        const size_t expected = expected_utf8_prefix_size(code_point_boundaries, maximum_bytes);
        const size_t actual = utf8_complete_prefix_size(source.data(), source.size(), maximum_bytes);
        check(actual == expected, "complete-prefix helper must return the largest valid code-point boundary");
    }

    constexpr char sentinel = '#';
    for (size_t capacity = 0; capacity <= source.size() + 2; ++capacity) {
        const size_t payload_capacity = capacity == 0 ? 0 : capacity - 1;
        const size_t expected = expected_utf8_prefix_size(code_point_boundaries, payload_capacity);

        std::vector<char> truncated(capacity + 3, sentinel);
        write_utf8_truncated(value, truncated.data(), static_cast<std::uint32_t>(capacity));
        if (capacity > 0) {
            for (size_t index = 0; index < expected; ++index)
                check(truncated[index] == source[index], "truncated writer must copy the complete expected prefix");
            check(truncated[expected] == '\0', "truncated writer must terminate immediately after the prefix");
        }
        for (size_t index = capacity == 0 ? 0 : expected + 1; index < truncated.size(); ++index)
            check(truncated[index] == sentinel, "truncated writer must not modify bytes after its terminator");

        std::vector<char> with_length(capacity + 3, sentinel);
        const std::int32_t required =
            write_utf8_with_length(value, with_length.data(), static_cast<std::uint32_t>(capacity));
        check(required == static_cast<std::int32_t>(source.size()),
              "length writer must always report the complete UTF-8 byte count");
        if (capacity > 0) {
            for (size_t index = 0; index < expected; ++index)
                check(with_length[index] == source[index], "length writer must copy the complete expected prefix");
            check(with_length[expected] == '\0', "length writer must terminate immediately after the prefix");
        }
        for (size_t index = capacity == 0 ? 0 : expected + 1; index < with_length.size(); ++index)
            check(with_length[index] == sentinel, "length writer must not modify bytes after its terminator");

        std::vector<char> exact(capacity + 3, sentinel);
        const bool expected_exact_success = capacity > 0 && source.size() < capacity;
        const bool exact_success = write_string_exact(source, exact.data(), static_cast<std::uint32_t>(capacity));
        check(exact_success == expected_exact_success,
              "exact writer success must depend on complete payload plus terminator fitting");
        if (expected_exact_success) {
            for (size_t index = 0; index < source.size(); ++index)
                check(exact[index] == source[index], "exact writer must preserve every UTF-8 payload byte");
            check(exact[source.size()] == '\0', "exact writer must append one terminator after the full payload");
            for (size_t index = source.size() + 1; index < exact.size(); ++index)
                check(exact[index] == sentinel, "exact writer must leave bytes after the terminator untouched");
        } else {
            for (const char byte : exact)
                check(byte == sentinel, "failed exact writes must leave the entire output unchanged");
        }
    }
}

} // namespace

int main()
{
    test_write_utf8_truncated();
    test_write_utf8_with_length();
    test_write_string_exact();
    test_multibyte_utf8_byte_counts();
    test_utf8_truncation_never_splits_code_points();
    test_deterministic_utf8_prefix_properties();

    std::cout << "PASS: UTF-8 output helpers enforce byte counts, termination and no-write failure contracts.\n";
    return 0;
}

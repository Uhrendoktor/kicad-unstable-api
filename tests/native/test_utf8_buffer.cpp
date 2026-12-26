#include "utf8_buffer.h"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>

namespace
{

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

    std::array<char, 3> truncated_inside_character{'#', '#', '#'};
    write_utf8_truncated(value, truncated_inside_character.data(),
                         static_cast<std::uint32_t>(truncated_inside_character.size()));
    check(truncated_inside_character[0] == 'A' && truncated_inside_character[1] == '\\0' &&
              truncated_inside_character[2] == '#',
          "truncating writer must back off rather than split a multibyte UTF-8 character");

    std::array<char, 3> length_inside_character{'#', '#', '#'};
    check(write_utf8_with_length(value, length_inside_character.data(),
                                 static_cast<std::uint32_t>(length_inside_character.size())) == 4,
          "length writer must preserve the full required byte count when output ends before a character");
    check(length_inside_character[0] == 'A' && length_inside_character[1] == '\\0' &&
              length_inside_character[2] == '#',
          "length writer must back off rather than emit an incomplete UTF-8 character");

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

} // namespace

int main()
{
    test_write_utf8_truncated();
    test_write_utf8_with_length();
    test_write_string_exact();
    test_multibyte_utf8_byte_counts();

    std::cout << "PASS: UTF-8 output helpers enforce byte counts, termination and no-write failure contracts.\n";
    return 0;
}

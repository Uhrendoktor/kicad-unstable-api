#include "output_range_overlap.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
#include <string_view>

namespace
{

void require(bool condition, std::string_view message)
{
    if (condition)
        return;

    std::cerr << "FAIL: " << message << '\n';
    std::exit(1);
}

} // namespace

int main()
{
    using kua::proxy_internal::detail::output_ranges_overlap;

    std::array<std::byte, 4096> storage{};

    require(!output_ranges_overlap(nullptr, 1, storage.data(), 1), "null first pointer is empty");
    require(!output_ranges_overlap(storage.data(), 1, nullptr, 1), "null second pointer is empty");
    require(!output_ranges_overlap(storage.data(), 0, storage.data(), 1), "zero first length is empty");
    require(!output_ranges_overlap(storage.data(), 1, storage.data(), 0), "zero second length is empty");

    require(output_ranges_overlap(storage.data(), 8, storage.data(), 8), "identical ranges overlap");
    require(output_ranges_overlap(storage.data(), 16, storage.data() + 4, 2),
            "contained range overlaps");
    require(output_ranges_overlap(storage.data() + 4, 8, storage.data(), 8),
            "partially intersecting ranges overlap");
    require(!output_ranges_overlap(storage.data(), 8, storage.data() + 8, 8),
            "adjacent half-open ranges do not overlap");
    require(!output_ranges_overlap(storage.data() + 8, 8, storage.data(), 8),
            "adjacent ranges do not overlap in reverse order");

    // Exercise boundary arithmetic without dereferencing fabricated addresses.
    // The first case has an exactly representable one-past end; the second
    // would overflow uintptr_t and must fail closed as a possible overlap.
    const std::uintptr_t maximum = std::numeric_limits<std::uintptr_t>::max();
    const auto exact_end = reinterpret_cast<const void*>(maximum - 8);
    const auto adjacent_before = reinterpret_cast<const void*>(maximum - 9);
    require(!output_ranges_overlap(exact_end, 8, adjacent_before, 1),
            "representable adjacent integer-address ranges do not overlap");

    const auto overflowing = reinterpret_cast<const void*>(maximum - 7);
    require(output_ranges_overlap(overflowing, 8, storage.data(), 1),
            "integer-address end overflow fails closed");
    require(!output_ranges_overlap(overflowing, 0, storage.data(), 1),
            "zero length is empty even for a near-maximum address");

    // Deterministic property check against the half-open interval definition.
    // All randomized pointers refer to bytes inside the same live allocation.
    std::mt19937_64 random(0x4b55415f52414e47ULL);
    constexpr std::size_t iterations = 20000;
    for (std::size_t iteration = 0; iteration < iterations; ++iteration)
    {
        const std::size_t first_start = static_cast<std::size_t>(random() % storage.size());
        const std::size_t second_start = static_cast<std::size_t>(random() % storage.size());
        const std::size_t first_size =
            static_cast<std::size_t>(random() % (storage.size() - first_start + 1));
        const std::size_t second_size =
            static_cast<std::size_t>(random() % (storage.size() - second_start + 1));

        const bool expected = first_size != 0 && second_size != 0 &&
                              first_start < second_start + second_size &&
                              second_start < first_start + first_size;
        const bool actual = output_ranges_overlap(storage.data() + first_start, first_size,
                                                  storage.data() + second_start, second_size);
        require(actual == expected, "randomized half-open range comparison");
    }

    std::cout << "PASS: output-range overlap boundaries and 20000 deterministic property cases.\n";
    return 0;
}

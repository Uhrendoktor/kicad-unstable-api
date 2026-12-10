#include <cstdint>

namespace formatting_fixture
{

struct Value
{
    std::uint32_t count{};
};

std::int32_t evaluate(const Value& value)
{
    if (value.count > 0) {
        return static_cast<std::int32_t>(value.count);
    }

    return -1;
}

} // namespace formatting_fixture

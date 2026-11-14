#include "fixed_text.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "allocation_counter.hpp"

using behind_you::copyTruncated;
using behind_you::test::AllocationCounter;

TEST_CASE("copyTruncated copies text that fits") {
    std::array<char, 8> out{};
    copyTruncated("abc", out);
    CHECK(std::string_view(out.data()) == "abc");
}

TEST_CASE("copyTruncated truncates and still terminates") {
    std::array<char, 4> out{};
    out.fill('#');
    copyTruncated("abcdef", out);
    CHECK(std::string_view(out.data()) == "abc");
}

TEST_CASE("copyTruncated replaces the previous text") {
    std::array<char, 8> out{};
    copyTruncated("longer", out);
    copyTruncated("ab", out);
    CHECK(std::string_view(out.data()) == "ab");
}

TEST_CASE("copyTruncated does not allocate") {
    const std::string message(1000, 'x');
    std::array<char, 256> out{};
    AllocationCounter allocations;
    copyTruncated(message, out);
    const std::uint64_t count = allocations.count();
    CHECK(count == 0);
}

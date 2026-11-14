#include "latest_slot.hpp"

#include <cstdint>
#include <vector>

#include <catch2/catch_test_macros.hpp>

using behind_you::LatestSlot;

// The cv::Mat specialisation (FrameSlot) has its own tests; these cover the default traits,
// which DetectionWorker uses for results and alerts.

TEST_CASE("LatestSlot hands out only values newer than the caller's") {
    LatestSlot<std::vector<int>> slot;
    std::vector<int> out;
    std::uint64_t sequence = 0;
    CHECK_FALSE(slot.copyLatest(out, sequence));

    std::vector<int> value{1, 2};
    slot.publish(value);
    REQUIRE(slot.copyLatest(out, sequence));
    CHECK(out == std::vector<int>{1, 2});
    CHECK(sequence == 1);
    CHECK_FALSE(slot.copyLatest(out, sequence));

    value = {3};
    slot.publish(value);
    value = {4};
    slot.publish(value);
    REQUIRE(slot.copyLatest(out, sequence));
    CHECK(out == std::vector<int>{4});
    CHECK(sequence == 3);
}

TEST_CASE("LatestSlot::publish swaps, giving the producer the previous value's storage") {
    LatestSlot<std::vector<int>> slot;
    std::vector<int> first(100, 1);
    slot.publish(first);
    std::vector<int> second(100, 2);
    const int* const secondData = second.data();
    slot.publish(second);
    CHECK(second.data() != secondData);
    CHECK(second == std::vector<int>(100, 1));
}

TEST_CASE("LatestSlot copies reuse the reader's storage") {
    LatestSlot<std::vector<int>> slot;
    std::vector<int> value(100, 7);
    slot.publish(value);
    std::vector<int> out;
    out.reserve(200);
    const int* const outData = out.data();
    std::uint64_t sequence = 0;
    REQUIRE(slot.copyLatest(out, sequence));
    CHECK(out.data() == outData);
    CHECK(out.size() == 100);
}

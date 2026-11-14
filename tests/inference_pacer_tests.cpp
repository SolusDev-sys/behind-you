#include "inference_pacer.hpp"

#include <chrono>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using behind_you::InferencePacer;
using namespace std::chrono_literals;

namespace {

const InferencePacer::Clock::time_point kStart = InferencePacer::Clock::time_point{} + 1s;

}  // namespace

TEST_CASE("InferencePacer allows the next start one interval after the first") {
    InferencePacer pacer(100ms);
    CHECK(pacer.nextStart(kStart) == kStart + 100ms);
}

TEST_CASE("InferencePacer keeps its schedule when a start is late") {
    // A wait ends up to a timer tick late. Timed from the late start, every interval would be
    // that much longer and the rate lower than asked for.
    InferencePacer pacer(100ms);
    CHECK(pacer.nextStart(kStart) == kStart + 100ms);
    CHECK(pacer.nextStart(kStart + 115ms) == kStart + 200ms);
    CHECK(pacer.nextStart(kStart + 200ms) == kStart + 300ms);
    CHECK(pacer.nextStart(kStart + 399ms) == kStart + 400ms);
}

TEST_CASE("InferencePacer begins a new schedule after a start a whole interval late") {
    // Otherwise a pause would be followed by a burst of inferences to catch up.
    InferencePacer pacer(100ms);
    CHECK(pacer.nextStart(kStart) == kStart + 100ms);
    CHECK(pacer.nextStart(kStart + 200ms) == kStart + 300ms);
    CHECK(pacer.nextStart(kStart + 5s) == kStart + 5s + 100ms);
}

TEST_CASE("InferencePacer begins a new schedule after reset") {
    InferencePacer pacer(100ms);
    CHECK(pacer.nextStart(kStart) == kStart + 100ms);
    pacer.reset();
    CHECK(pacer.nextStart(kStart + 110ms) == kStart + 210ms);
}

TEST_CASE("InferencePacer does not pace with an interval of zero or less") {
    const auto interval = GENERATE(0ms, -5ms);
    InferencePacer pacer(interval);
    CHECK(pacer.nextStart(kStart) == kStart);
    CHECK(pacer.nextStart(kStart + 1ms) == kStart + 1ms);
}

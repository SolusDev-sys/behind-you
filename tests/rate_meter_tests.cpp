#include "rate_meter.hpp"

#include <chrono>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using behind_you::RateMeter;
using Catch::Matchers::WithinRel;
using std::chrono::milliseconds;

namespace {

const RateMeter::Clock::time_point kStart{};

}  // namespace

TEST_CASE("RateMeter reads 0 until it has an interval") {
    RateMeter meter;
    CHECK(meter.perSecond() == 0.0f);
    meter.tick(kStart);
    CHECK(meter.perSecond() == 0.0f);
}

TEST_CASE("RateMeter measures a steady rate") {
    RateMeter meter;
    auto t = kStart;
    for (int i = 0; i < 100; ++i) {
        meter.tick(t);
        t += milliseconds(40);
    }
    CHECK_THAT(meter.perSecond(), WithinRel(25.0f, 0.01f));
}

TEST_CASE("RateMeter is not inflated by frames that arrive in bursts") {
    // Regression: averaging 1/interval turned 1 ms + 65 ms pairs (30 FPS on average) into a
    // readout of ~150-500 FPS; the probe saw 152.7 FPS from a 30 FPS camera.
    RateMeter meter;
    auto t = kStart;
    for (int i = 0; i < 300; ++i) {
        meter.tick(t);
        t += (i % 2 == 0) ? milliseconds(1) : milliseconds(65);
    }
    // 10%: with this much jitter the average ripples by a few percent per interval; the old
    // method was off by a factor of 5 or more.
    CHECK_THAT(meter.perSecond(), WithinRel(1.0f / 0.033f, 0.10f));
}

TEST_CASE("RateMeter reset forgets the gap") {
    RateMeter meter;
    meter.tick(kStart);
    meter.tick(kStart + milliseconds(33));
    meter.reset();
    CHECK(meter.perSecond() == 0.0f);

    meter.tick(kStart + milliseconds(5000));
    meter.tick(kStart + milliseconds(5033));
    CHECK_THAT(meter.perSecond(), WithinRel(1.0f / 0.033f, 0.01f));
}

TEST_CASE("RateMeter with a max interval recovers at once after a long pause") {
    // Regression: the detection FPS meter was never reset, so after a 10 s camera gap the
    // readout fell to ~1 FPS and took dozens of results to climb back to ~20.
    //
    // The ticks after the gap are written out, not looped: MSVC 19.51.36257 at /O2 drops the
    // time increments of that fully unrolled 3-iteration loop and passes the same time point
    // three times (reproduced in a standalone program with RateMeter; /Od is correct).
    auto run = [](RateMeter& meter) {
        auto t = kStart;
        for (int i = 0; i < 20; ++i) {
            meter.tick(t);
            t += milliseconds(50);
        }
        const auto reconnect = t + milliseconds(10000);
        meter.tick(reconnect);
        meter.tick(reconnect + milliseconds(50));
        meter.tick(reconnect + milliseconds(100));
    };
    RateMeter withLimit(0.1f, milliseconds(1000));
    run(withLimit);
    CHECK_THAT(withLimit.perSecond(), WithinRel(20.0f, 0.01f));

    // Without a limit the gap is averaged in: what the detection readout used to do.
    RateMeter withoutLimit;
    run(withoutLimit);
    CHECK(withoutLimit.perSecond() < 2.0f);
}

TEST_CASE("RateMeter keeps intervals up to the max interval") {
    RateMeter meter(0.1f, milliseconds(1000));
    auto t = kStart;
    for (int i = 0; i < 100; ++i) {
        meter.tick(t);
        t += milliseconds(900);
    }
    CHECK_THAT(meter.perSecond(), WithinRel(1.0f / 0.9f, 0.01f));
}

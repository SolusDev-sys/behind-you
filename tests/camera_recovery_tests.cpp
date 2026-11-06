#include "camera_recovery.hpp"

#include <chrono>

#include <catch2/catch_test_macros.hpp>

using behind_you::CameraRecovery;
using behind_you::RecoveryTimings;
using Decision = behind_you::CameraRecovery::Decision;
using std::chrono::milliseconds;

namespace {

const CameraRecovery::Clock::time_point kStart{};

CameraRecovery::Clock::time_point at(int ms) {
    return kStart + milliseconds(ms);
}

RecoveryTimings testTimings() {
    RecoveryTimings timings;
    timings.startupGrace = milliseconds(3000);
    timings.stallTimeout = milliseconds(1000);
    timings.initialBackoff = milliseconds(500);
    timings.maxBackoff = milliseconds(5000);
    return timings;
}

}  // namespace

TEST_CASE("CameraRecovery waits out the startup grace by time, not by attempt count") {
    // Regression: 30 back-to-back empty reads during MSMF warm-up took microseconds, so a
    // working camera that needed a moment to start was reported as failed.
    CameraRecovery recovery(testTimings());
    recovery.deviceOpened(kStart);

    for (int i = 0; i < 1000; ++i) {
        REQUIRE(recovery.readFailed(at(0)) == Decision::KeepReading);
    }
    CHECK(recovery.readFailed(at(2999)) == Decision::KeepReading);
}

TEST_CASE("CameraRecovery reopens a device that never delivered a frame") {
    // Another app may be holding the camera at startup; it should be picked up once released.
    CameraRecovery recovery(testTimings());
    recovery.deviceOpened(kStart);
    CHECK(recovery.readFailed(at(3000)) == Decision::Reopen);
}

TEST_CASE("CameraRecovery tolerates a brief read failure on a running device") {
    // Regression: a single failed read after the first frame stopped capture until restart.
    CameraRecovery recovery(testTimings());
    recovery.deviceOpened(kStart);
    recovery.frameReceived(at(100));

    CHECK(recovery.readFailed(at(133)) == Decision::KeepReading);
    CHECK(recovery.readFailed(at(1099)) == Decision::KeepReading);
}

TEST_CASE("CameraRecovery reopens a stalled device instead of giving up") {
    CameraRecovery recovery(testTimings());
    recovery.deviceOpened(kStart);
    recovery.frameReceived(at(100));
    CHECK(recovery.readFailed(at(1100)) == Decision::Reopen);

    // A reopened device gets the startup grace again, and is still never given up on.
    recovery.deviceOpened(at(2000));
    CHECK(recovery.readFailed(at(4999)) == Decision::KeepReading);
    CHECK(recovery.readFailed(at(5000)) == Decision::Reopen);
}

TEST_CASE("CameraRecovery backs off exponentially up to the cap and resets on a frame") {
    CameraRecovery recovery(testTimings());
    CHECK(recovery.nextBackoff() == milliseconds(500));
    CHECK(recovery.nextBackoff() == milliseconds(1000));
    CHECK(recovery.nextBackoff() == milliseconds(2000));
    CHECK(recovery.nextBackoff() == milliseconds(4000));
    CHECK(recovery.nextBackoff() == milliseconds(5000));
    CHECK(recovery.nextBackoff() == milliseconds(5000));

    recovery.frameReceived(at(0));
    CHECK(recovery.nextBackoff() == milliseconds(500));
}

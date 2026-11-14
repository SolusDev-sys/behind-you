#include "failure_log.hpp"

#include <sstream>
#include <string>

#include <catch2/catch_test_macros.hpp>

using behind_you::FailureLog;

namespace {

// Everything print() writes, as one string.
std::string printed(FailureLog& log) {
    std::ostringstream out;
    log.print(out);
    return out.str();
}

// Enough successes in a row to end a burst.
void recover(FailureLog& log) {
    for (int i = 0; i < FailureLog::kSuccessesToRecover; ++i) {
        log.recordSuccess();
    }
}

}  // namespace

TEST_CASE("FailureLog prints a run of failures once, not once per frame") {
    // Regression: detect() printed every failure from the detection thread, ~20 lines/s.
    FailureLog log;
    for (int i = 0; i < 20; ++i) {
        log.recordFailure("forward failed");
    }
    CHECK(printed(log) == "detection: inference failed: forward failed\n");

    // Still failing: nothing new to say.
    log.recordFailure("forward failed");
    CHECK(printed(log).empty());

    recover(log);
    CHECK(printed(log) == "detection: recovered after 21 failed frames\n");
    CHECK(printed(log).empty());
}

TEST_CASE("FailureLog prints nothing while frames succeed") {
    FailureLog log;
    log.recordSuccess();
    log.recordSuccess();
    CHECK(printed(log).empty());
}

TEST_CASE("FailureLog reports a burst that started and ended between two prints") {
    FailureLog log;
    log.recordFailure("first");
    log.recordFailure("second");  // same burst: the first message is kept
    recover(log);
    CHECK(printed(log) ==
          "detection: inference failed: first\n"
          "detection: recovered after 2 failed frames\n");
}

TEST_CASE("FailureLog reports failures that alternate with successes as one burst") {
    // Regression: a burst ended with the first success, so every failed frame followed by a
    // good one printed a "failed" and a "recovered" line: two lines per pair, the flood this
    // class exists to prevent.
    FailureLog log;
    std::string text;
    for (int i = 0; i < 20; ++i) {
        log.recordFailure("forward failed");
        text += printed(log);
        log.recordSuccess();
        text += printed(log);
    }
    CHECK(text == "detection: inference failed: forward failed\n");

    // One success in a row so far; one short of enough is still not a recovery.
    for (int i = 1; i < FailureLog::kSuccessesToRecover - 1; ++i) {
        log.recordSuccess();
    }
    CHECK(printed(log).empty());
    log.recordSuccess();
    CHECK(printed(log) == "detection: recovered after 20 failed frames\n");
}

TEST_CASE("FailureLog continues a burst whose end has not been printed yet") {
    FailureLog log;
    log.recordFailure("first");
    CHECK(printed(log) == "detection: inference failed: first\n");
    recover(log);
    // Nobody printed the recovery before the next failure, so there is nothing to take back.
    log.recordFailure("second");
    CHECK(printed(log).empty());
    recover(log);
    CHECK(printed(log) == "detection: recovered after 2 failed frames\n");
}

TEST_CASE("FailureLog truncates long messages instead of allocating") {
    FailureLog log;
    const std::string longMessage(1000, 'x');
    log.recordFailure(longMessage.c_str());
    const std::string text = printed(log);
    const std::string prefix = "detection: inference failed: ";
    REQUIRE(text.size() > prefix.size());
    CHECK(text.size() == prefix.size() + FailureLog::kMaxMessage - 1 + 1);  // + newline
}

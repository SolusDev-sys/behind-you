#include "notification_stack.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "allocation_counter.hpp"
#include "image_layout.hpp"

using behind_you::ImageRect;
using behind_you::kMaxNotifications;
using behind_you::Notification;
using behind_you::NotificationKind;
using behind_you::NotificationMetrics;
using behind_you::notificationRect;
using behind_you::NotificationStack;
using behind_you::NotificationTimings;
using behind_you::test::AllocationCounter;
using Catch::Matchers::WithinAbs;
using std::chrono::milliseconds;

namespace {

using TimePoint = NotificationStack::Clock::time_point;

constexpr TimePoint kStart = TimePoint{} + std::chrono::seconds(100);

// 5 s held, then 300 ms of fading: the app's values, written out so the tests below read
// against numbers.
constexpr NotificationTimings kTimings{milliseconds(5000), milliseconds(300)};

std::string_view title(const Notification& notification) {
    return notification.title.data();
}

std::string_view text(const Notification& notification) {
    return notification.text.data();
}

// A 1920x1080 monitor with a 40 px taskbar at the bottom.
constexpr ImageRect kWorkArea{0.0f, 0.0f, 1920.0f, 1040.0f};

}  // namespace

TEST_CASE("NotificationStack starts empty") {
    const NotificationStack stack;
    CHECK(stack.empty());
    CHECK(stack.items().empty());
}

TEST_CASE("NotificationStack keeps notifications oldest first, each with its own id") {
    NotificationStack stack(kTimings);
    stack.add(NotificationKind::Alert, "first", "one", kStart);
    stack.add(NotificationKind::Info, "second", "two", kStart + milliseconds(100));

    REQUIRE(stack.items().size() == 2);
    const Notification& first = stack.items()[0];
    const Notification& second = stack.items()[1];
    CHECK(first.kind == NotificationKind::Alert);
    CHECK(title(first) == "first");
    CHECK(text(first) == "one");
    CHECK(first.shownAt == kStart);
    CHECK(second.kind == NotificationKind::Info);
    CHECK(title(second) == "second");
    CHECK(text(second) == "two");
    CHECK(first.id != 0);
    CHECK(second.id > first.id);
}

TEST_CASE("NotificationStack drops the oldest when a notification is added to a full stack") {
    NotificationStack stack(kTimings);
    REQUIRE(kMaxNotifications == 3);
    stack.add(NotificationKind::Info, "a", "", kStart);
    stack.add(NotificationKind::Info, "b", "", kStart);
    stack.add(NotificationKind::Info, "c", "", kStart);
    const std::uint64_t idOfB = stack.items()[1].id;

    stack.add(NotificationKind::Alert, "d", "", kStart);

    REQUIRE(stack.items().size() == 3);
    CHECK(title(stack.items()[0]) == "b");
    CHECK(title(stack.items()[1]) == "c");
    CHECK(title(stack.items()[2]) == "d");
    // The ones that stay keep their identity; the new one never takes over an old id.
    CHECK(stack.items()[0].id == idOfB);
    CHECK(stack.items()[2].id > stack.items()[1].id);
}

TEST_CASE("A full NotificationStack drops the oldest notification that is not an alert") {
    // Regression guard: a flaky camera's "lost" / "reconnected" notifications pushed an alert
    // off screen during its hold.
    NotificationStack stack(kTimings);
    REQUIRE(kMaxNotifications == 3);
    stack.add(NotificationKind::Alert, "alert", "", kStart);
    stack.add(NotificationKind::Warning, "lost", "", kStart + milliseconds(1000));
    stack.add(NotificationKind::Info, "back", "", kStart + milliseconds(2000));
    const std::uint64_t idOfAlert = stack.items()[0].id;

    stack.add(NotificationKind::Warning, "lost again", "", kStart + milliseconds(3000));

    REQUIRE(stack.items().size() == 3);
    CHECK(title(stack.items()[0]) == "alert");
    CHECK(stack.items()[0].id == idOfAlert);
    CHECK(title(stack.items()[1]) == "back");
    CHECK(title(stack.items()[2]) == "lost again");
}

TEST_CASE("A NotificationStack full of alerts drops the oldest alert") {
    // The newest alert is the one the user must not miss.
    NotificationStack stack(kTimings);
    stack.add(NotificationKind::Alert, "a", "", kStart);
    stack.add(NotificationKind::Alert, "b", "", kStart);
    stack.add(NotificationKind::Alert, "c", "", kStart);

    stack.add(NotificationKind::Alert, "d", "", kStart);

    REQUIRE(stack.items().size() == 3);
    CHECK(title(stack.items()[0]) == "b");
    CHECK(title(stack.items()[1]) == "c");
    CHECK(title(stack.items()[2]) == "d");
}

TEST_CASE("NotificationStack removes a notification once its hold and fade are over") {
    NotificationStack stack(kTimings);
    stack.add(NotificationKind::Alert, "a", "", kStart);

    stack.expire(kStart + milliseconds(5299));
    CHECK(stack.items().size() == 1);

    stack.expire(kStart + milliseconds(5300));
    CHECK(stack.empty());
}

TEST_CASE("NotificationStack expires each notification on its own time") {
    NotificationStack stack(kTimings);
    stack.add(NotificationKind::Info, "a", "", kStart);
    stack.add(NotificationKind::Info, "b", "", kStart + milliseconds(1000));
    stack.add(NotificationKind::Info, "c", "", kStart + milliseconds(2000));

    stack.expire(kStart + milliseconds(5300));
    REQUIRE(stack.items().size() == 2);
    CHECK(title(stack.items()[0]) == "b");
    CHECK(title(stack.items()[1]) == "c");

    stack.expire(kStart + milliseconds(7300));
    CHECK(stack.empty());
}

TEST_CASE("NotificationStack expires by each notification's time, not by its place") {
    // The times given to add() need not be in order.
    NotificationStack stack(kTimings);
    stack.add(NotificationKind::Info, "late", "", kStart + milliseconds(2000));
    stack.add(NotificationKind::Info, "early", "", kStart);

    stack.expire(kStart + milliseconds(5300));
    REQUIRE(stack.items().size() == 1);
    CHECK(title(stack.items()[0]) == "late");
}

TEST_CASE("NotificationStack has room again after notifications expire") {
    NotificationStack stack(kTimings);
    for (int i = 0; i < 3; ++i) {
        stack.add(NotificationKind::Info, "old", "", kStart);
    }
    stack.expire(kStart + milliseconds(6000));
    REQUIRE(stack.empty());

    stack.add(NotificationKind::Alert, "new", "", kStart + milliseconds(6000));
    REQUIRE(stack.items().size() == 1);
    CHECK(title(stack.items()[0]) == "new");
}

TEST_CASE("A notification is fully visible while held, then fades out linearly") {
    NotificationStack stack(kTimings);
    stack.add(NotificationKind::Alert, "a", "", kStart);
    const Notification& shown = stack.items()[0];

    // No fade-in: readable from the first frame.
    CHECK(stack.opacity(shown, kStart) == 1.0f);
    CHECK(stack.opacity(shown, kStart + milliseconds(2500)) == 1.0f);
    CHECK(stack.opacity(shown, kStart + milliseconds(5000)) == 1.0f);
    CHECK_THAT(stack.opacity(shown, kStart + milliseconds(5075)), WithinAbs(0.75, 1e-4));
    CHECK_THAT(stack.opacity(shown, kStart + milliseconds(5150)), WithinAbs(0.5, 1e-4));
    CHECK_THAT(stack.opacity(shown, kStart + milliseconds(5225)), WithinAbs(0.25, 1e-4));
    CHECK(stack.opacity(shown, kStart + milliseconds(5300)) == 0.0f);
    CHECK(stack.opacity(shown, kStart + milliseconds(9000)) == 0.0f);
}

TEST_CASE("A notification without a fade-out disappears at the end of its hold") {
    NotificationStack stack({milliseconds(1000), milliseconds(0)});
    stack.add(NotificationKind::Info, "a", "", kStart);
    const Notification& shown = stack.items()[0];

    CHECK(stack.opacity(shown, kStart + milliseconds(1000)) == 1.0f);
    CHECK(stack.opacity(shown, kStart + milliseconds(1001)) == 0.0f);
    stack.expire(kStart + milliseconds(999));
    CHECK(stack.items().size() == 1);
    stack.expire(kStart + milliseconds(1000));
    CHECK(stack.empty());
}

TEST_CASE("NotificationStack clamps negative timings to zero") {
    const NotificationStack stack({milliseconds(-5), milliseconds(-1)});
    CHECK(stack.timings().hold == milliseconds(0));
    CHECK(stack.timings().fadeOut == milliseconds(0));
}

TEST_CASE("NotificationStack cuts text that does not fit") {
    NotificationStack stack(kTimings);
    const std::string longText(500, 'x');
    stack.add(NotificationKind::Info, longText, longText, kStart);

    const Notification& shown = stack.items()[0];
    CHECK(title(shown) == std::string(shown.title.size() - 1, 'x'));
    CHECK(text(shown) == std::string(shown.text.size() - 1, 'x'));
}

TEST_CASE("NotificationStack does not allocate") {
    NotificationStack stack(kTimings);
    const std::string longText(500, 'x');
    float opacity = 0.0f;
    ImageRect rect;

    AllocationCounter allocations;
    for (int i = 0; i < 10; ++i) {
        const TimePoint now = kStart + i * milliseconds(1000);
        stack.add(NotificationKind::Alert, longText, longText, now);
        stack.expire(now);
        for (const Notification& shown : stack.items()) {
            opacity += stack.opacity(shown, now);
        }
        rect = notificationRect(stack.items().size() - 1, kWorkArea, 1.25f);
    }
    const std::uint64_t count = allocations.count();

    CHECK(count == 0);
    CHECK(opacity > 0.0f);
    CHECK(rect.width > 0.0f);
}

TEST_CASE("notificationRect puts the first notification in the bottom-right corner") {
    const ImageRect rect = notificationRect(0, kWorkArea, 1.0f);
    CHECK(rect.width == 320.0f);
    CHECK(rect.height == 72.0f);
    // 20 px from the right edge and from the top of the taskbar.
    CHECK(rect.x == 1920.0f - 20.0f - 320.0f);
    CHECK(rect.y == 1040.0f - 20.0f - 72.0f);
}

TEST_CASE("notificationRect stacks later notifications upward with a gap") {
    const ImageRect first = notificationRect(0, kWorkArea, 1.0f);
    const ImageRect second = notificationRect(1, kWorkArea, 1.0f);
    const ImageRect third = notificationRect(2, kWorkArea, 1.0f);

    CHECK(second.x == first.x);
    CHECK(third.x == first.x);
    CHECK(second.y + second.height + 10.0f == first.y);
    CHECK(third.y + third.height + 10.0f == second.y);
}

TEST_CASE("notificationRect follows a work area that does not start at the origin") {
    // A second monitor to the left of the primary, with its taskbar on top.
    const ImageRect workArea{-1280.0f, 40.0f, 1280.0f, 984.0f};
    const ImageRect rect = notificationRect(0, workArea, 1.0f);
    CHECK(rect.x == -20.0f - 320.0f);
    CHECK(rect.y == 40.0f + 984.0f - 20.0f - 72.0f);
}

TEST_CASE("notificationRect scales with the monitor's DPI and stays on whole pixels") {
    // 125%: the 10 px gap becomes 12.5 px, which must not put every other one on a half pixel.
    const ImageRect first = notificationRect(0, kWorkArea, 1.25f);
    const ImageRect second = notificationRect(1, kWorkArea, 1.25f);
    const ImageRect third = notificationRect(2, kWorkArea, 1.25f);

    CHECK(first.width == 400.0f);
    CHECK(first.height == 90.0f);
    CHECK(first.x == 1920.0f - 25.0f - 400.0f);
    CHECK(first.y == 1040.0f - 25.0f - 90.0f);
    CHECK(first.y - (second.y + second.height) == 13.0f);
    CHECK(second.y - (third.y + third.height) == 13.0f);
}

TEST_CASE("notificationRect uses the metrics it is given") {
    const NotificationMetrics metrics{200.0f, 50.0f, 8.0f, 4.0f};
    const ImageRect rect = notificationRect(1, kWorkArea, 1.0f, metrics);
    CHECK(rect.width == 200.0f);
    CHECK(rect.height == 50.0f);
    CHECK(rect.x == 1920.0f - 8.0f - 200.0f);
    CHECK(rect.y == 1040.0f - 8.0f - 50.0f - (50.0f + 4.0f));
}

TEST_CASE("notificationRect returns an empty rect for a scale that is not positive") {
    for (const float scale : {0.0f, -1.0f}) {
        const ImageRect rect = notificationRect(0, kWorkArea, scale);
        CHECK(rect.width == 0.0f);
        CHECK(rect.height == 0.0f);
    }
}

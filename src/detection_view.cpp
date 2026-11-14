#include "detection_view.hpp"

#include <format>

namespace behind_you {

void pollDetection(DetectionView& view, std::chrono::steady_clock::time_point now,
                   std::ostream& log) {
    if (view.worker == nullptr) {
        return;
    }
    view.worker->printFailures(log);
    if (view.worker->copyLatestAlert(view.alert, view.alertCount)) {
        view.alertUntil = now + kAlertDisplay;
        logAlert(log, view.alert);
    }
    view.worker->copyLatest(view.result, view.sequence);
}

DetectionStatus detectionStatus(const DetectionWorker* worker, CameraState camera) {
    if (worker == nullptr) {
        return DetectionStatus::Off;
    }
    if (worker->stopped()) {
        return DetectionStatus::Stopped;
    }
    // Before Failing: without frames nothing updates that flag either.
    if (camera != CameraState::Running) {
        return DetectionStatus::Paused;
    }
    return worker->failing() ? DetectionStatus::Failing : DetectionStatus::Running;
}

void logAlert(std::ostream& out, const AlertEvent& alert) {
    // Both times, because the popup target is measured from the person appearing, which
    // happened somewhere between those two frames.
    out << std::format("alert: {} people; {:.0f} ms after taking the first frame that showed them",
                       alert.result.people.size(), alert.sinceFirstSeenMs);
    if (alert.sinceLastUnseenMs) {
        out << std::format(", {:.0f} ms after the last that did not", *alert.sinceLastUnseenMs);
    }
    out << '\n';
    for (const Detection& p : alert.result.people) {
        out << std::format("  person {:.2f} at x={:.0f} y={:.0f} w={:.0f} h={:.0f}\n", p.score,
                           p.box.x, p.box.y, p.box.width, p.box.height);
    }
}

void printDetectionSummary(std::ostream& out, const DetectionStats& stats) {
    const double seconds = stats.runningTime.count();
    if (stats.results == 0 || stats.intervals == 0 || seconds <= 0.0) {
        return;
    }
    out << std::format(
        "detection: {} results; {:.1f} FPS over {:.1f} s without pauses; mean inference "
        "{:.1f} ms\n",
        stats.results, static_cast<double>(stats.intervals) / seconds, seconds,
        stats.inferenceMsTotal / static_cast<double>(stats.results));
}

}  // namespace behind_you

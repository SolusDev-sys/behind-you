#include "status_text.hpp"

#include <cstddef>
#include <format>
#include <utility>

namespace behind_you {

namespace {

// Appends to what `out` already holds up to `used`; cuts at the end of `out` less one byte,
// which is kept for the terminator.
class Writer {
public:
    explicit Writer(std::span<char> out) : out_(out) {}

    template <typename... Args>
    void append(std::format_string<Args...> format, Args&&... args) {
        if (out_.empty()) {
            return;
        }
        const auto room = static_cast<std::ptrdiff_t>(out_.size() - 1 - used_);
        const auto result =
            std::format_to_n(out_.data() + used_, room, format, std::forward<Args>(args)...);
        used_ = static_cast<std::size_t>(result.out - out_.data());
    }

    std::string_view finish() {
        if (out_.empty()) {
            return {};
        }
        out_[used_] = '\0';
        return {out_.data(), used_};
    }

private:
    std::span<char> out_;
    std::size_t used_ = 0;
};

}  // namespace

StatusText cameraStatus(CameraState state) {
    switch (state) {
    case CameraState::Opening:
        return {"Connecting", StatusTone::Pending};
    case CameraState::Running:
        return {"Connected", StatusTone::Good};
    case CameraState::Retrying:
        return {"Reconnecting", StatusTone::Pending};
    case CameraState::Failed:
        return {"Failed", StatusTone::Bad};
    }
    return {"Unknown", StatusTone::Neutral};
}

std::string_view formatStatsText(std::span<char> out, CameraState camera, float cameraFps,
                                 DetectionStatus detection, float detectionFps,
                                 float inferenceMs) {
    Writer writer(out);
    if (camera == CameraState::Running) {
        writer.append("Camera {:.1f} FPS", static_cast<double>(cameraFps));
    } else {
        writer.append("Camera --");
    }
    if (detection == DetectionStatus::Running) {
        writer.append(" | Detection {:.1f} FPS | {:.1f} ms", static_cast<double>(detectionFps),
                      static_cast<double>(inferenceMs));
    } else {
        writer.append(" | Detection {}", toString(detection));
    }
    return writer.finish();
}

std::string_view formatCameraLabel(std::span<char> out, int cameraIndex, int width, int height) {
    Writer writer(out);
    writer.append("CAM {:02}  {}x{}", cameraIndex, width, height);
    return writer.finish();
}

StatusText detectionNotice(std::span<char> out, DetectionStatus detection, CameraState camera) {
    Writer writer(out);
    StatusTone tone = StatusTone::Neutral;
    switch (detection) {
    case DetectionStatus::Off:
        writer.append("Detection off: model not loaded (see the console).");
        break;
    case DetectionStatus::Stopped:
        writer.append("Detection stopped after an error (see the console).");
        tone = StatusTone::Bad;
        break;
    case DetectionStatus::Paused:
        writer.append("Detection paused: camera {}", toString(camera));
        break;
    case DetectionStatus::Failing:
        writer.append("Detection failing (see the console).");
        tone = StatusTone::Bad;
        break;
    case DetectionStatus::Running:
        break;
    }
    return {writer.finish(), tone};
}

}  // namespace behind_you

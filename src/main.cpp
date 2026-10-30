// Milestone 0 smoke test: proves OpenCV, the webcam and Dear ImGui are wired up.
// Replaced by the real app in later milestones.

#include <cstdio>

#include <imgui.h>
#include <opencv2/core.hpp>
#include <opencv2/dnn.hpp>
#include <opencv2/videoio.hpp>

namespace {

bool checkCamera() {
    cv::VideoCapture cap(0, cv::CAP_MSMF);
    if (!cap.isOpened()) {
        std::fprintf(stderr, "camera: failed to open device 0 (MSMF)\n");
        return false;
    }

    // The first few frames can be empty while the sensor starts up.
    cv::Mat frame;
    for (int attempt = 0; attempt < 30 && frame.empty(); ++attempt) {
        cap.read(frame);
    }
    if (frame.empty()) {
        std::fprintf(stderr, "camera: opened but returned no frames\n");
        return false;
    }

    std::printf("camera: %dx%d, reported %.1f FPS\n", frame.cols, frame.rows,
                cap.get(cv::CAP_PROP_FPS));
    return true;
}

}  // namespace

int main() {
    std::printf("opencv: %s\n", cv::getVersionString().c_str());

    std::printf("dnn backends (backend/target ids):");
    for (const auto& [backend, target] : cv::dnn::getAvailableBackends()) {
        std::printf(" %d/%d", static_cast<int>(backend), static_cast<int>(target));
    }
    std::printf("\n");

    const bool cameraOk = checkCamera();

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    std::printf("imgui: %s\n", ImGui::GetVersion());
    ImGui::DestroyContext();

    return cameraOk ? 0 : 1;
}

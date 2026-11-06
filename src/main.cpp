// Milestone 1: live webcam preview in a Dear ImGui window.

#include <cstdint>
#include <cstdio>

#include <imgui.h>
#include <opencv2/core.hpp>
#include <opencv2/dnn.hpp>

#include "app_window.hpp"
#include "camera_capture.hpp"
#include "frame_texture.hpp"
#include "image_layout.hpp"

namespace behind_you {

namespace {

constexpr int kCameraIndex = 0;
constexpr int kWindowWidth = 1000;
constexpr int kWindowHeight = 720;

const char* backendName(cv::dnn::Backend backend) {
    switch (backend) {
    case cv::dnn::DNN_BACKEND_DEFAULT:
        return "DEFAULT";
    case cv::dnn::DNN_BACKEND_INFERENCE_ENGINE:
        return "OPENVINO";
    case cv::dnn::DNN_BACKEND_OPENCV:
        return "OPENCV";
    case cv::dnn::DNN_BACKEND_VKCOM:
        return "VULKAN";
    case cv::dnn::DNN_BACKEND_CUDA:
        return "CUDA";
    default:
        return nullptr;
    }
}

const char* targetName(cv::dnn::Target target) {
    switch (target) {
    case cv::dnn::DNN_TARGET_CPU:
        return "CPU";
    case cv::dnn::DNN_TARGET_OPENCL:
        return "OPENCL";
    case cv::dnn::DNN_TARGET_OPENCL_FP16:
        return "OPENCL_FP16";
    case cv::dnn::DNN_TARGET_VULKAN:
        return "VULKAN";
    case cv::dnn::DNN_TARGET_CUDA:
        return "CUDA";
    case cv::dnn::DNN_TARGET_CUDA_FP16:
        return "CUDA_FP16";
    case cv::dnn::DNN_TARGET_NPU:
        return "NPU";
    case cv::dnn::DNN_TARGET_CPU_FP16:
        return "CPU_FP16";
    default:
        return nullptr;
    }
}

// Which backend/target pairs exist decides where inference can run on this machine.
void printDiagnostics() {
    std::printf("opencv: %s\n", cv::getVersionString().c_str());
    std::printf("imgui: %s\n", IMGUI_VERSION);

    std::printf("dnn backends:");
    for (const auto& [backend, target] : cv::dnn::getAvailableBackends()) {
        const char* b = backendName(backend);
        const char* t = targetName(target);
        if (b != nullptr && t != nullptr) {
            std::printf(" %s/%s", b, t);
        } else {
            std::printf(" %d/%d", static_cast<int>(backend), static_cast<int>(target));
        }
    }
    std::printf("\n");
}

void drawCameraWindow(const CameraCapture& camera, const FrameTexture& texture) {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(viewport->WorkSize, ImGuiCond_FirstUseEver);

    if (ImGui::Begin("Camera")) {
        const CameraState state = camera.state();
        if (texture.valid()) {
            ImGui::Text("Camera %s  |  %dx%d  |  %.1f FPS", toString(state), texture.width(),
                        texture.height(), camera.captureFps());
        } else {
            ImGui::Text("Camera %s", toString(state));
        }
        if (state == CameraState::Failed) {
            ImGui::TextDisabled("See the console for the reason.");
        }

        const ImVec2 avail = ImGui::GetContentRegionAvail();
        const ImageSize size =
            fitPreservingAspect(static_cast<float>(texture.width()),
                                static_cast<float>(texture.height()), avail.x, avail.y);
        if (texture.valid() && size.width > 0.0f) {
            const ImVec2 cursor = ImGui::GetCursorPos();
            ImGui::SetCursorPos(ImVec2(cursor.x + (avail.x - size.width) * 0.5f,
                                       cursor.y + (avail.y - size.height) * 0.5f));
            ImGui::Image(texture.imTextureId(), ImVec2(size.width, size.height));
        }
    }
    ImGui::End();
}

int run() {
    printDiagnostics();

    const auto window = AppWindow::create(L"behind-you", kWindowWidth, kWindowHeight);
    if (!window) {
        return 1;
    }

    // Declared after the window so they are released while the D3D device still exists.
    CameraCapture camera(kCameraIndex);
    FrameTexture texture;
    cv::Mat frame;
    std::uint64_t frameSequence = 0;

    while (window->pumpMessages()) {
        if (!window->beginFrame()) {
            continue;
        }
        if (camera.copyLatest(frame, frameSequence)) {
            texture.update(window->device(), window->context(), frame);
        }
        drawCameraWindow(camera, texture);
        window->endFrame();
    }
    return 0;
}

}  // namespace

}  // namespace behind_you

int main() {
    return behind_you::run();
}

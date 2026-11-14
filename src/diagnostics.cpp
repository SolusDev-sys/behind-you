#include "diagnostics.hpp"

#include <format>

#include <imgui.h>
#include <opencv2/core.hpp>

namespace behind_you {

namespace {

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

}  // namespace

void printDnnBackends(std::ostream& out,
                      const std::vector<std::pair<cv::dnn::Backend, cv::dnn::Target>>& backends) {
    out << "dnn backends:";
    for (const auto& [backend, target] : backends) {
        const char* b = backendName(backend);
        const char* t = targetName(target);
        if (b != nullptr && t != nullptr) {
            out << std::format(" {}/{}", b, t);
        } else {
            out << std::format(" {}/{}", static_cast<int>(backend), static_cast<int>(target));
        }
    }
    out << '\n';
}

void printDiagnostics(std::ostream& out) {
    out << std::format("opencv: {}\n", cv::getVersionString());
    out << std::format("imgui: {}\n", IMGUI_VERSION);
    printDnnBackends(out, cv::dnn::getAvailableBackends());
}

}  // namespace behind_you

#include "app_options.hpp"

#include <string_view>
#include <system_error>

#include <windows.h>

namespace behind_you {

std::optional<Options> parseArguments(int argc, const char* const* argv, std::ostream& err) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--model" && i + 1 < argc) {
            options.model = argv[++i];
        } else if (arg == "--demo-notifications") {
            options.demoNotifications = true;
        } else {
            err << "usage: behind-you [--model <path to YOLOv8 .onnx>] [--demo-notifications]\n";
            return std::nullopt;
        }
    }
    return options;
}

std::filesystem::path resolveModelPath(const std::optional<std::filesystem::path>& requested,
                                       const std::filesystem::path& defaultModel,
                                       std::span<const std::filesystem::path> searchDirs) {
    if (requested) {
        return *requested;
    }
    for (const std::filesystem::path& dir : searchDirs) {
        std::error_code ec;
        if (std::filesystem::exists(dir / defaultModel, ec)) {
            return dir / defaultModel;
        }
    }
    return searchDirs.empty() ? defaultModel : searchDirs.front() / defaultModel;
}

std::filesystem::path executableDir() {
    wchar_t buffer[MAX_PATH];
    const DWORD length = GetModuleFileNameW(nullptr, buffer, MAX_PATH);
    if (length == 0 || length == MAX_PATH) {
        return {};
    }
    return std::filesystem::path(buffer).parent_path();
}

}  // namespace behind_you

#pragma once

#include <filesystem>
#include <optional>
#include <ostream>
#include <span>

namespace behind_you {

struct Options {
    // --model <path>; empty to use the default export.
    std::optional<std::filesystem::path> model;
    // --demo-notifications: raise one notification of each kind at start-up, to see them
    // stack and vanish without a second person or a failing camera.
    bool demoNotifications = false;
};

// Reads the command line. For anything it does not understand it writes the usage to `err` and
// returns nullopt.
std::optional<Options> parseArguments(int argc, const char* const* argv, std::ostream& err);

// The model file to load. A `requested` path (--model) is used as given. Otherwise
// `defaultModel`, a relative path, is looked for in each of `searchDirs` in turn; if it is in
// none of them the result is its place in the first, so the "not found" message names where it
// was expected. An empty directory stands for the working directory.
std::filesystem::path resolveModelPath(const std::optional<std::filesystem::path>& requested,
                                       const std::filesystem::path& defaultModel,
                                       std::span<const std::filesystem::path> searchDirs);

// The folder the running executable is in; empty if Windows does not say.
std::filesystem::path executableDir();

}  // namespace behind_you

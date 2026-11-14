#pragma once

#include <filesystem>
#include <string>

namespace behind_you {

// `path` as UTF-8 text, for messages. Not path::string(): that converts to the ANSI code page
// and throws std::system_error when a character has no place in it, e.g. a user folder named in
// another script than the system's.
inline std::string toUtf8(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return std::string(reinterpret_cast<const char*>(text.data()), text.size());
}

}  // namespace behind_you

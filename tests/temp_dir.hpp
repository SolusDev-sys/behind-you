#pragma once

#include <filesystem>
#include <system_error>

namespace behind_you::test {

// A directory under the system's temporary one, removed again with everything in it.
class TempDir {
public:
    explicit TempDir(const wchar_t* name)
        : path_(std::filesystem::temp_directory_path() / name) {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);  // left over from a run that was killed
        std::filesystem::create_directories(path_);
    }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;

    const std::filesystem::path& path() const { return path_; }

private:
    std::filesystem::path path_;
};

}  // namespace behind_you::test

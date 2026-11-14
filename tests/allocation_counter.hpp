#pragma once

#include <cstdint>

namespace behind_you::test {

// Counts heap allocations (malloc, calloc, realloc, _aligned_malloc and, in Debug builds, the
// debug CRT's _dbg variants of them) made on any thread from the moment it is constructed. It
// hooks the UCRT imports of every module loaded at the time, whether the module uses the release
// CRT or the debug one, so OpenCV's own DLLs are counted too; an operator new override in the
// test exe would only see allocations made by code compiled into the exe.
//
// Used to check the CLAUDE.md rule "no heap allocation per frame in the capture or detection
// loop". The hooks are installed on first use and stay for the rest of the test run.
class AllocationCounter {
public:
    AllocationCounter();

    // Allocations since construction.
    std::uint64_t count() const;

private:
    std::uint64_t start_;
};

}  // namespace behind_you::test

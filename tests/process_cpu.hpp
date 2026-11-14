#pragma once

#include <windows.h>

namespace behind_you::test {

// CPU time this process has used so far (user + kernel, all threads), in seconds.
inline double processCpuSeconds() {
    FILETIME created{}, exited{}, kernel{}, user{};
    GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user);
    const auto toSeconds = [](const FILETIME& t) {
        return static_cast<double>((static_cast<unsigned long long>(t.dwHighDateTime) << 32) |
                                   t.dwLowDateTime) *
               1e-7;
    };
    return toSeconds(kernel) + toSeconds(user);
}

}  // namespace behind_you::test

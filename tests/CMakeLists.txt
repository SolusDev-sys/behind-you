find_package(Catch2 3 CONFIG REQUIRED)
include(Catch)

add_executable(behind-you-tests
    app_window_tests.cpp
    camera_capture_tests.cpp
    camera_recovery_tests.cpp
    frame_texture_benchmarks.cpp
    frame_texture_tests.cpp
    image_layout_tests.cpp
)
target_link_libraries(behind-you-tests PRIVATE behind-you-core Catch2::Catch2WithMain)
behind_you_set_warnings(behind-you-tests)

# PRE_TEST: listing tests runs the exe, which needs the OpenCV DLLs that vcpkg copies post-build.
catch_discover_tests(behind-you-tests DISCOVERY_MODE PRE_TEST)

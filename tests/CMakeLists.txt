find_package(Catch2 3 CONFIG REQUIRED)
include(Catch)

set(BEHIND_YOU_MODELS_DIR "${PROJECT_SOURCE_DIR}/models")
configure_file(test_paths.hpp.in "${CMAKE_CURRENT_BINARY_DIR}/generated/test_paths.hpp" @ONLY)

add_executable(behind-you-tests
    allocation_counter.cpp
    allocation_counter_tests.cpp
    app_options_tests.cpp
    app_window_tests.cpp
    camera_capture_tests.cpp
    camera_recovery_tests.cpp
    clock_text_tests.cpp
    detection_view_tests.cpp
    detection_worker_benchmarks.cpp
    detection_worker_tests.cpp
    diagnostics_tests.cpp
    event_log_tests.cpp
    failure_log_tests.cpp
    fixed_text_tests.cpp
    frame_slot_tests.cpp
    frame_texture_benchmarks.cpp
    frame_texture_tests.cpp
    image_layout_tests.cpp
    inference_pacer_tests.cpp
    latest_slot_tests.cpp
    main_layout_tests.cpp
    main_view_tests.cpp
    notification_benchmarks.cpp
    notification_stack_tests.cpp
    notification_view_tests.cpp
    opencv_threads_tests.cpp
    person_detector_benchmarks.cpp
    person_detector_tests.cpp
    presence_tracker_tests.cpp
    rate_meter_tests.cpp
    status_notifications_tests.cpp
    status_text_tests.cpp
    yolo_postprocess_tests.cpp
)
target_include_directories(behind-you-tests PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(behind-you-tests PRIVATE behind-you-core Catch2::Catch2WithMain)
behind_you_set_warnings(behind-you-tests)

# PRE_TEST: listing tests runs the exe, which needs the OpenCV DLLs that vcpkg copies post-build.
catch_discover_tests(behind-you-tests DISCOVERY_MODE PRE_TEST)

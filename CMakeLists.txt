cmake_minimum_required(VERSION 3.25)

# The toolchain is loaded inside project(), so check it first for a readable error.
if(DEFINED CMAKE_TOOLCHAIN_FILE AND NOT EXISTS "${CMAKE_TOOLCHAIN_FILE}")
    message(FATAL_ERROR
        "vcpkg toolchain not found: '${CMAKE_TOOLCHAIN_FILE}'\n"
        "Set the VCPKG_ROOT environment variable to a vcpkg checkout.")
endif()

# Before project(): the vcpkg toolchain installs the manifest's features during project().
option(BEHIND_YOU_BUILD_TESTS "Build the Catch2 test suite" ON)
if(BEHIND_YOU_BUILD_TESTS)
    list(APPEND VCPKG_MANIFEST_FEATURES tests)
endif()

project(behind-you LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(OpenCV CONFIG REQUIRED COMPONENTS core imgproc dnn videoio)
find_package(imgui CONFIG REQUIRED)

function(behind_you_set_warnings target)
    if(MSVC)
        # Strict warnings for our code; headers included with <> (third-party) are silenced.
        target_compile_options(${target} PRIVATE
            /W4 /WX /permissive- /utf-8
            /external:anglebrackets /external:W0
        )
    endif()
endfunction()

# Everything except main() lives here so the tests link the same code the app runs.
add_library(behind-you-core STATIC
    src/app_options.cpp
    src/app_window.cpp
    src/camera_capture.cpp
    src/camera_recovery.cpp
    src/clock_text.cpp
    src/detection_view.cpp
    src/detection_worker.cpp
    src/diagnostics.cpp
    src/event_log.cpp
    src/failure_log.cpp
    src/frame_texture.cpp
    src/image_layout.cpp
    src/inference_pacer.cpp
    src/main_layout.cpp
    src/main_view.cpp
    src/notification_stack.cpp
    src/notification_view.cpp
    src/rate_meter.cpp
    src/person_detector.cpp
    src/presence_tracker.cpp
    src/status_notifications.cpp
    src/status_text.cpp
    src/ui_theme.cpp
    src/yolo_postprocess.cpp
)
target_include_directories(behind-you-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_definitions(behind-you-core PUBLIC WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
target_link_libraries(behind-you-core PUBLIC
    opencv_core opencv_imgproc opencv_dnn opencv_videoio
    imgui::imgui
    d3d11 dxgi
)
behind_you_set_warnings(behind-you-core)

add_executable(behind-you src/main.cpp src/behind_you.rc)
target_link_libraries(behind-you PRIVATE behind-you-core)
behind_you_set_warnings(behind-you)

if(BEHIND_YOU_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

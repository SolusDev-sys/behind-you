cmake_minimum_required(VERSION 3.25)

# The toolchain is loaded inside project(), so check it first for a readable error.
if(DEFINED CMAKE_TOOLCHAIN_FILE AND NOT EXISTS "${CMAKE_TOOLCHAIN_FILE}")
    message(FATAL_ERROR
        "vcpkg toolchain not found: '${CMAKE_TOOLCHAIN_FILE}'\n"
        "Set the VCPKG_ROOT environment variable, or use the 'local' preset from "
        "CMakeUserPresets.json.")
endif()

project(behind-you LANGUAGES CXX)

# Must be set before any target is created, or it is not applied.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(OpenCV CONFIG REQUIRED COMPONENTS core imgproc dnn videoio)
find_package(imgui CONFIG REQUIRED)

add_executable(behind-you src/main.cpp)

target_link_libraries(behind-you PRIVATE
    opencv_core opencv_imgproc opencv_dnn opencv_videoio
    imgui::imgui
    d3d11 dxgi
)

if(MSVC)
    # Strict warnings for our code; headers included with <> (third-party) are silenced.
    target_compile_options(behind-you PRIVATE
        /W4 /WX /permissive- /utf-8
        /external:anglebrackets /external:W0
    )
endif()

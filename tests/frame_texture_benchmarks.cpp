// Hidden benchmarks: run with  behind-you-tests.exe "[benchmark]"
// Not part of ctest; they exist to back performance decisions with numbers.

#include <catch2/benchmark/catch_benchmark.hpp>
#include <catch2/catch_test_macros.hpp>
#include <d3d11.h>
#include <opencv2/core.hpp>
#include <wrl/client.h>

#include "frame_texture.hpp"

using behind_you::FrameTexture;
using Microsoft::WRL::ComPtr;

namespace {

struct Device {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
};

// The real GPU: its mapped memory is write-combined, unlike WARP's, which changes upload cost.
Device createHardwareDevice() {
    Device d;
    const HRESULT hr =
        D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
                          D3D11_SDK_VERSION, &d.device, nullptr, &d.context);
    REQUIRE(SUCCEEDED(hr));
    return d;
}

void benchmarkResolution(int width, int height) {
    const Device gpu = createHardwareDevice();
    cv::Mat source(height, width, CV_8UC3);
    cv::randu(source, cv::Scalar::all(0), cv::Scalar::all(255));
    cv::Mat copy(height, width, CV_8UC3);
    FrameTexture texture;
    REQUIRE(texture.update(gpu.device.Get(), gpu.context.Get(), source));

    BENCHMARK("copyTo (the extra copy in copyLatest)") {
        source.copyTo(copy);
        return copy.data;
    };
    BENCHMARK("FrameTexture::update (convert into mapped texture)") {
        return texture.update(gpu.device.Get(), gpu.context.Get(), source);
    };
}

}  // namespace

TEST_CASE("Frame hand-off cost 640x480", "[.][benchmark]") {
    benchmarkResolution(640, 480);
}

TEST_CASE("Frame hand-off cost 1280x720", "[.][benchmark]") {
    benchmarkResolution(1280, 720);
}

TEST_CASE("Frame hand-off cost 1920x1080", "[.][benchmark]") {
    benchmarkResolution(1920, 1080);
}

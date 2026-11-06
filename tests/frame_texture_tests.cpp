#include "frame_texture.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <d3d11.h>
#include <opencv2/core.hpp>
#include <wrl/client.h>

using behind_you::convertBgrToBgra;
using behind_you::FrameTexture;
using Microsoft::WRL::ComPtr;

namespace {

constexpr std::uint8_t kPadding = 0xAB;

struct WarpDevice {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
};

// WARP is a software rasteriser, so the GPU tests run on machines (and CI) without a GPU.
WarpDevice createWarpDevice() {
    WarpDevice warp;
    const HRESULT hr =
        D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                          D3D11_SDK_VERSION, &warp.device, nullptr, &warp.context);
    REQUIRE(SUCCEEDED(hr));
    return warp;
}

D3D11_TEXTURE2D_DESC describe(ID3D11Texture2D* texture) {
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    return desc;
}

}  // namespace

TEST_CASE("convertBgrToBgra honours a padded row pitch") {
    // GPU row pitch is usually wider than width * 4; writing tightly packed rows would skew
    // the image diagonally.
    cv::Mat bgr(2, 3, CV_8UC3);
    for (int y = 0; y < bgr.rows; ++y) {
        for (int x = 0; x < bgr.cols; ++x) {
            bgr.at<cv::Vec3b>(y, x) = cv::Vec3b(static_cast<std::uint8_t>(10 * x + 1),
                                                static_cast<std::uint8_t>(10 * y + 2),
                                                static_cast<std::uint8_t>(100 + x + y));
        }
    }
    constexpr std::size_t kPitch = 3 * 4 + 8;
    std::vector<std::uint8_t> dst(kPitch * 2, kPadding);

    REQUIRE(convertBgrToBgra(bgr, dst.data(), kPitch));

    for (int y = 0; y < bgr.rows; ++y) {
        const std::uint8_t* row = dst.data() + static_cast<std::size_t>(y) * kPitch;
        for (int x = 0; x < bgr.cols; ++x) {
            const cv::Vec3b src = bgr.at<cv::Vec3b>(y, x);
            const std::uint8_t* px = row + static_cast<std::size_t>(x) * 4;
            CHECK(px[0] == src[0]);
            CHECK(px[1] == src[1]);
            CHECK(px[2] == src[2]);
            CHECK(px[3] == 255);
        }
        for (std::size_t i = 3 * 4; i < kPitch; ++i) {
            CHECK(row[i] == kPadding);
        }
    }
}

TEST_CASE("convertBgrToBgra rejects unusable input") {
    std::vector<std::uint8_t> dst(64, 0);
    const cv::Mat bgr(2, 4, CV_8UC3, cv::Scalar::all(1));

    CHECK_FALSE(convertBgrToBgra(cv::Mat(), dst.data(), 16));
    CHECK_FALSE(convertBgrToBgra(cv::Mat(2, 4, CV_8UC1), dst.data(), 16));
    CHECK_FALSE(convertBgrToBgra(bgr, dst.data(), 15));
    CHECK_FALSE(convertBgrToBgra(bgr, nullptr, 16));
}

TEST_CASE("FrameTexture creates a BGRA texture matching the frame") {
    const WarpDevice warp = createWarpDevice();
    FrameTexture texture;
    CHECK_FALSE(texture.valid());

    REQUIRE(texture.update(warp.device.Get(), warp.context.Get(),
                           cv::Mat(48, 64, CV_8UC3, cv::Scalar(1, 2, 3))));

    CHECK(texture.valid());
    CHECK(texture.imTextureId() != 0);
    CHECK(texture.width() == 64);
    CHECK(texture.height() == 48);
    const auto desc = describe(texture.texture());
    CHECK(desc.Width == 64);
    CHECK(desc.Height == 48);
    CHECK(desc.Format == DXGI_FORMAT_B8G8R8A8_UNORM);
}

TEST_CASE("FrameTexture reuses the texture until the frame size changes") {
    const WarpDevice warp = createWarpDevice();
    FrameTexture texture;
    const cv::Mat small(48, 64, CV_8UC3, cv::Scalar::all(0));

    REQUIRE(texture.update(warp.device.Get(), warp.context.Get(), small));
    ID3D11Texture2D* const first = texture.texture();
    REQUIRE(texture.update(warp.device.Get(), warp.context.Get(), small));
    CHECK(texture.texture() == first);

    REQUIRE(texture.update(warp.device.Get(), warp.context.Get(),
                           cv::Mat(96, 128, CV_8UC3, cv::Scalar::all(0))));
    CHECK(texture.width() == 128);
    CHECK(texture.height() == 96);
    CHECK(describe(texture.texture()).Width == 128);
}

TEST_CASE("FrameTexture ignores an empty frame") {
    const WarpDevice warp = createWarpDevice();
    FrameTexture texture;
    CHECK_FALSE(texture.update(warp.device.Get(), warp.context.Get(), cv::Mat()));
    CHECK_FALSE(texture.valid());
}

TEST_CASE("FrameTexture leaves the texture alone for a frame that is not BGR") {
    // Regression: the texture was recreated and mapped with WRITE_DISCARD before the type was
    // checked, so a wrong-type frame left a valid-looking texture with undefined contents.
    const WarpDevice warp = createWarpDevice();
    FrameTexture texture;

    CHECK_FALSE(texture.update(warp.device.Get(), warp.context.Get(),
                               cv::Mat(48, 64, CV_8UC1, cv::Scalar::all(0))));
    CHECK_FALSE(texture.valid());

    REQUIRE(texture.update(warp.device.Get(), warp.context.Get(),
                           cv::Mat(48, 64, CV_8UC3, cv::Scalar::all(0))));
    ID3D11Texture2D* const before = texture.texture();

    CHECK_FALSE(texture.update(warp.device.Get(), warp.context.Get(),
                               cv::Mat(96, 128, CV_8UC4, cv::Scalar::all(0))));
    CHECK(texture.texture() == before);
    CHECK(texture.width() == 64);
    CHECK(texture.height() == 48);
}

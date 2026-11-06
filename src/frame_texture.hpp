#pragma once

#include <cstddef>

#include <d3d11.h>
#include <imgui.h>
#include <opencv2/core.hpp>
#include <wrl/client.h>

namespace behind_you {

// Writes a CV_8UC3 BGR image as BGRA rows starting at `dst`, `rowPitch` bytes apart. Padding
// bytes past each row are left untouched. Returns false if the input or pitch is unusable.
bool convertBgrToBgra(const cv::Mat& bgr, void* dst, std::size_t rowPitch);

// A GPU texture that mirrors the latest camera frame, ready to pass to ImGui::Image.
class FrameTexture {
public:
    // Uploads `bgr`, recreating the texture only if the frame size changed. A frame that is
    // empty or not CV_8UC3 is rejected and leaves the texture untouched.
    bool update(ID3D11Device* device, ID3D11DeviceContext* context, const cv::Mat& bgr);

    bool valid() const { return srv_ != nullptr; }
    int width() const { return width_; }
    int height() const { return height_; }
    ID3D11Texture2D* texture() const { return texture_.Get(); }
    ImTextureID imTextureId() const;

private:
    bool recreate(ID3D11Device* device, int width, int height);

    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv_;
    int width_ = 0;
    int height_ = 0;
};

}  // namespace behind_you

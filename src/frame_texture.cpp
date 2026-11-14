#include "frame_texture.hpp"

#include <cstdint>
#include <format>
#include <iostream>

#include <opencv2/imgproc.hpp>

namespace behind_you {

bool convertBgrToBgra(const cv::Mat& bgr, void* dst, std::size_t rowPitch) {
    if (bgr.empty() || bgr.type() != CV_8UC3 || dst == nullptr ||
        rowPitch < static_cast<std::size_t>(bgr.cols) * 4) {
        return false;
    }
    try {
        // A header over the caller's memory with its pitch: cvtColor sees a matching size and
        // type, so it writes in place instead of allocating.
        cv::Mat bgra(bgr.rows, bgr.cols, CV_8UC4, dst, rowPitch);
        cv::cvtColor(bgr, bgra, cv::COLOR_BGR2BGRA);
        return bgra.data == dst;
    } catch (const cv::Exception& e) {
        std::cerr << std::format("frame texture: conversion failed: {}\n", e.what());
        return false;
    }
}

bool FrameTexture::update(ID3D11Device* device, ID3D11DeviceContext* context,
                          const cv::Mat& bgr) {
    // Checked before recreate/Map: WRITE_DISCARD throws away the old contents, so a frame that
    // can't be converted must not get that far.
    if (bgr.empty() || bgr.type() != CV_8UC3) {
        return false;
    }
    if ((bgr.cols != width_ || bgr.rows != height_ || !valid()) &&
        !recreate(device, bgr.cols, bgr.rows)) {
        return false;
    }

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(texture_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        std::cerr << "frame texture: Map failed\n";
        return false;
    }
    const bool converted = convertBgrToBgra(bgr, mapped.pData, mapped.RowPitch);
    context->Unmap(texture_.Get(), 0);
    return converted;
}

ImTextureID FrameTexture::imTextureId() const {
    // The DX11 backend expects the shader resource view as the texture id.
    return static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(srv_.Get()));
}

bool FrameTexture::recreate(ID3D11Device* device, int width, int height) {
    srv_.Reset();
    texture_.Reset();
    width_ = 0;
    height_ = 0;

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = static_cast<UINT>(width);
    desc.Height = static_cast<UINT>(height);
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    // Matches OpenCV's BGRA byte order, so no swizzle is needed on upload.
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

    if (FAILED(device->CreateTexture2D(&desc, nullptr, &texture_))) {
        std::cerr << std::format("frame texture: CreateTexture2D {}x{} failed\n", width, height);
        return false;
    }
    if (FAILED(device->CreateShaderResourceView(texture_.Get(), nullptr, &srv_))) {
        std::cerr << "frame texture: CreateShaderResourceView failed\n";
        texture_.Reset();
        return false;
    }
    width_ = width;
    height_ = height;
    return true;
}

}  // namespace behind_you

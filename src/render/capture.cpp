#include "render/capture.h"

#include <windows.h>

#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <vector>

namespace anycockpit {

namespace {

bool save_png(const std::string& path, UINT width, UINT height, std::vector<uint8_t>& bgra) {
    using Microsoft::WRL::ComPtr;
    const bool started = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    const bool ok = [&] {
        for (size_t i = 3; i < bgra.size(); i += 4) bgra[i] = 255;
        ComPtr<IWICImagingFactory> factory;
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapEncoder> encoder;
        ComPtr<IWICBitmapFrameEncode> frame;
        WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
        return SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) &&
               SUCCEEDED(factory->CreateStream(&stream)) &&
               SUCCEEDED(stream->InitializeFromFilename(std::filesystem::path(path).c_str(), GENERIC_WRITE)) &&
               SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) &&
               SUCCEEDED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) && SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) &&
               SUCCEEDED(frame->Initialize(nullptr)) && SUCCEEDED(frame->SetSize(width, height)) && SUCCEEDED(frame->SetPixelFormat(&format)) &&
               SUCCEEDED(frame->WritePixels(height, width * 4, static_cast<UINT>(bgra.size()), bgra.data())) && SUCCEEDED(frame->Commit()) &&
               SUCCEEDED(encoder->Commit());
    }();
    if (started) CoUninitialize();
    return ok;
}

bool save_bmp(const std::string& path, UINT width, UINT height, const std::vector<uint8_t>& bgra) {
    BITMAPFILEHEADER fh{0x4D42, 0, 0, 0, sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER)};
    BITMAPINFOHEADER ih{sizeof ih, static_cast<LONG>(width), -static_cast<LONG>(height), 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    fh.bfSize = fh.bfOffBits + static_cast<DWORD>(bgra.size());
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    std::fwrite(&fh, sizeof fh, 1, f);
    std::fwrite(&ih, sizeof ih, 1, f);
    std::fwrite(bgra.data(), 1, bgra.size(), f);
    return std::fclose(f) == 0;
}

}  // namespace

bool save_picture(ID3D11Device* device, ID3D11Texture2D* source, const std::string& path, unsigned max_width) {
    using Microsoft::WRL::ComPtr;
    ComPtr<ID3D11Texture2D> staging;
    D3D11_TEXTURE2D_DESC d;
    source->GetDesc(&d);
    ComPtr<ID3D11DeviceContext> context;
    device->GetImmediateContext(&context);
    const UINT width = max_width ? std::min(max_width, d.Width) : d.Width;
    d.Usage = D3D11_USAGE_STAGING;
    d.BindFlags = d.MiscFlags = 0;
    d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    D3D11_MAPPED_SUBRESOURCE map{};
    bool ok = SUCCEEDED(device->CreateTexture2D(&d, nullptr, &staging));
    if (ok) {
        context->CopyResource(staging.Get(), source);
        ok = SUCCEEDED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &map));
    }
    if (ok) {
        const bool bgra = d.Format >= DXGI_FORMAT_B8G8R8A8_UNORM && d.Format <= DXGI_FORMAT_B8G8R8X8_UNORM_SRGB;
        std::vector<uint8_t> pixels(size_t{width} * d.Height * 4);
        for (UINT y = 0; y < d.Height; ++y)
            std::memcpy(pixels.data() + size_t{y} * width * 4, static_cast<const uint8_t*>(map.pData) + size_t{y} * map.RowPitch, size_t{width} * 4);
        if (!bgra)
            for (size_t x = 0; x < pixels.size(); x += 4) std::swap(pixels[x], pixels[x + 2]);
        ok = path.ends_with(".png") ? save_png(path, width, d.Height, pixels) : save_bmp(path, width, d.Height, pixels);
        context->Unmap(staging.Get(), 0);
    }
    return ok;
}

}  // namespace anycockpit

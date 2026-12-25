#include "vr/mirror.h"

#include <openvr.h>
#include <wrl/client.h>

#include "platform/log.h"
#include "render/capture.h"

namespace anycockpit {

ID3D11ShaderResourceView* open_mirror(ID3D11Device* device, int eye) {
    ID3D11ShaderResourceView* view = nullptr;
    const auto e = vr::VRCompositor()->GetMirrorTextureD3D11(static_cast<vr::EVREye>(eye), device, reinterpret_cast<void**>(&view));
    if (e != vr::VRCompositorError_None || !view) {
        logf("Mirror texture: error %d", static_cast<int>(e));
        return nullptr;
    }
    return view;
}

bool save_mirror(ID3D11Device* device, ID3D11ShaderResourceView* view, const std::string& path) {
    if (!view) return false;
    bool ok = false;
    {
        Microsoft::WRL::ComPtr<ID3D11Resource> resource;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        view->GetResource(&resource);
        ok = SUCCEEDED(resource.As(&texture)) && save_picture(device, texture.Get(), path);
    }
    vr::VRCompositor()->ReleaseMirrorTextureD3D11(view);
    return ok;
}

}  // namespace anycockpit

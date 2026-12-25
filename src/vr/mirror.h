// Pictures of what the SteamVR compositor shows in each eye, for checks without looking into the headset.
#pragma once

#include <d3d11.h>

#include <string>

namespace anycockpit {

// The compositor starts filling a mirror texture only after it has been requested, so open it early.
ID3D11ShaderResourceView* open_mirror(ID3D11Device* device, int eye);
bool save_mirror(ID3D11Device* device, ID3D11ShaderResourceView* view, const std::string& path);  // also closes it

}  // namespace anycockpit

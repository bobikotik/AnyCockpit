#pragma once

#include <d3d11.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace anycockpit {

bool save_png(const std::filesystem::path& file, unsigned width, unsigned height, std::vector<uint8_t>& bgra);  // makes it opaque

// Saves an 8-bit RGBA or BGRA texture as a bitmap, or as PNG if the path ends so; `max_width` > 0 keeps only the left part.
bool save_picture(ID3D11Device* device, ID3D11Texture2D* source, const std::string& path, unsigned max_width = 0);

}  // namespace anycockpit

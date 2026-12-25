// Flat text as meshes over a glyph atlas. A letter is drawn into the atlas when it is first needed, in Segoe UI or in the font that
// Windows puts in its place, so any language written from left to right in separate letters works.
#pragma once

#include <map>
#include <memory>
#include <string>

#include "render/renderer.h"

namespace anycockpit {

class TextRenderer {
public:
    explicit TextRenderer(Renderer& renderer);
    ~TextRenderer();
    TextRenderer(const TextRenderer&) = delete;
    TextRenderer& operator=(const TextRenderer&) = delete;
    // A mesh in the XZ plane, centred, facing +Y and read from +Z; one line is 1 unit high. -1: nothing to draw.
    int mesh(const std::string& utf8);
    float width(const std::string& utf8);  // for a line 1 unit high

private:
    struct Glyph { float u0 = 0, v0 = 0, u1 = 0, v1 = 0, width = 0; };
    struct Canvas;  // of Windows
    void need(const std::wstring& characters);  // draws those that are missing

    Renderer& renderer_;
    std::unique_ptr<Canvas> canvas_;
    int x_ = 4, y_ = 4;  // where the next one goes, pixels
    bool full_ = false;
    std::map<wchar_t, Glyph> glyphs_;
    std::map<std::string, int> cache_;
};

}  // namespace anycockpit

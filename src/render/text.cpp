#include "render/text.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "platform/log.h"

namespace anycockpit {

namespace {

constexpr int kAtlas = 2048, kLine = 72;

std::wstring widen(const std::string& s) {
    std::wstring w(static_cast<size_t>(MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), static_cast<int>(w.size()));
    return w;
}

}  // namespace

struct TextRenderer::Canvas {
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bitmap = nullptr;
    HFONT font = nullptr;
    HGDIOBJ old_bitmap = nullptr, old_font = nullptr;
    const uint8_t* bits = nullptr;  // 4 bytes a pixel

    Canvas() {
        BITMAPINFO info{};
        info.bmiHeader = {sizeof info.bmiHeader, kAtlas, -kAtlas, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        void* memory = nullptr;
        bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &memory, nullptr, 0);
        font = CreateFontW(kLine - 8, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                           ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        if (!bitmap || !font) return;
        bits = static_cast<const uint8_t*>(memory);
        old_bitmap = SelectObject(dc, bitmap), old_font = SelectObject(dc, font);
        SetTextColor(dc, RGB(255, 255, 255));
        SetBkMode(dc, TRANSPARENT);
    }
    ~Canvas() {
        if (old_bitmap) SelectObject(dc, old_bitmap), SelectObject(dc, old_font);
        DeleteObject(font);
        DeleteObject(bitmap);
        DeleteDC(dc);
    }
};

TextRenderer::TextRenderer(Renderer& renderer) : renderer_(renderer), canvas_(std::make_unique<Canvas>()) {
    if (!canvas_->bits || !renderer.make_text_atlas(kAtlas)) {
        logf("Text: the glyph atlas could not be created");
        full_ = true;
        return;
    }
    // The usual ones at once, so that nothing waits for them in flight.
    std::wstring characters;
    for (wchar_t c = 32; c < 127; ++c) characters += c;
    for (wchar_t c = 0x410; c <= 0x44F; ++c) characters += c;
    need(characters + L"\x401\x451\x2190\x2191\x2192\x2193\x00B0\x00D7");
}

TextRenderer::~TextRenderer() = default;

void TextRenderer::need(const std::wstring& characters) {
    int top = kAtlas, bottom = 0;  // of what has changed
    for (const wchar_t c : characters) {
        if (full_ || glyphs_.count(c)) continue;
        SIZE size{};
        GetTextExtentPoint32W(canvas_->dc, &c, 1, &size);
        if (x_ + size.cx + 4 > kAtlas) x_ = 4, y_ += kLine;
        if (y_ + kLine > kAtlas) {
            logf("Text: the glyph atlas is full, other letters are not shown");
            full_ = true;
            break;
        }
        TextOutW(canvas_->dc, x_, y_, &c, 1);
        glyphs_[c] = {static_cast<float>(x_) / kAtlas, static_cast<float>(y_) / kAtlas, static_cast<float>(x_ + size.cx) / kAtlas,
                      static_cast<float>(y_ + size.cy) / kAtlas, static_cast<float>(size.cx) / static_cast<float>(size.cy)};
        x_ += size.cx + 6;
        top = std::min(top, y_), bottom = std::max(bottom, y_ + kLine);
    }
    if (bottom <= top) return;
    GdiFlush();
    std::vector<uint8_t> coverage(static_cast<size_t>(bottom - top) * kAtlas);
    const uint8_t* from = canvas_->bits + static_cast<size_t>(top) * kAtlas * 4;
    for (size_t i = 0; i < coverage.size(); ++i) coverage[i] = from[i * 4 + 1];
    renderer_.update_text_atlas(static_cast<unsigned>(top), static_cast<unsigned>(bottom), coverage);
}

float TextRenderer::width(const std::string& utf8) {
    const std::wstring text = widen(utf8);
    need(text);
    float width = 0;
    for (const wchar_t c : text)
        if (const auto g = glyphs_.find(c); g != glyphs_.end()) width += g->second.width;
    return width;
}

int TextRenderer::mesh(const std::string& utf8) { return bent(utf8, 0); }

int TextRenderer::bent(const std::string& utf8, float radius) {
    const auto [it, added] = cache_.try_emplace({utf8, radius}, -1);
    if (!added) return it->second;
    const std::wstring text = widen(utf8);
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    float x = -width(utf8) / 2;
    const auto corner = [&](float along, float down, float u, float v) {
        const float angle = radius > 0 ? along / radius : 0;
        if (radius > 0) vertices.push_back({{radius * std::sin(angle), -down, radius * std::cos(angle)}, {std::sin(angle), 0, std::cos(angle)}, u, v, {1, 1, 1}});
        else vertices.push_back({{along, 0, down}, {0, 1, 0}, u, v, {1, 1, 1}});
    };
    for (const wchar_t c : text) {
        const auto g = glyphs_.find(c);
        if (g == glyphs_.end()) continue;
        const auto& q = g->second;
        constexpr float kStraight = 0.1f;  // radians: a longer piece of a letter would cut into the wall
        const int parts = radius > 0 ? static_cast<int>(std::ceil(q.width / radius / kStraight)) : 1;
        for (int k = 0; k < parts; ++k) {
            const auto first = static_cast<uint32_t>(vertices.size());
            const float from = static_cast<float>(k) / static_cast<float>(parts), to = static_cast<float>(k + 1) / static_cast<float>(parts), wide = q.u1 - q.u0;
            corner(x + q.width * from, -0.5f, q.u0 + wide * from, q.v0);
            corner(x + q.width * to, -0.5f, q.u0 + wide * to, q.v0);
            corner(x + q.width * to, 0.5f, q.u0 + wide * to, q.v1);
            corner(x + q.width * from, 0.5f, q.u0 + wide * from, q.v1);
            for (const uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) indices.push_back(first + i);
        }
        x += q.width;
    }
    if (!vertices.empty()) it->second = renderer_.add_mesh(vertices, indices, false);
    return it->second;
}

}  // namespace anycockpit

#include "app/ui.h"

#include <wincodec.h>

#include "render/capture.h"

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace anycockpit {

using Microsoft::WRL::ComPtr;

namespace {

constexpr Vec3 kBack{0.055f, 0.067f, 0.086f}, kCard{0.086f, 0.106f, 0.133f}, kLine{0.155f, 0.185f, 0.225f}, kField{0.125f, 0.150f, 0.185f}, kFieldHot{0.165f, 0.195f, 0.240f};
constexpr float kOption = 30;
constexpr int kShownOptions = 10;

D2D1_COLOR_F color_of(Vec3 c, float alpha = 1) { return {c.x, c.y, c.z, alpha}; }
D2D1_RECT_F rect_of(Ui::Rect r) { return {r.x, r.y, r.x + r.w, r.y + r.h}; }
bool inside(Ui::Rect r, float x, float y) { return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h; }

}  // namespace

std::wstring wide(const std::string& s) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

std::string narrow(const std::wstring& w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

Ui::Ui(HWND window) : window_(window) {
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory_.GetAddressOf())) ||
        FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(write_.GetAddressOf()))))
        throw std::runtime_error("Direct2D is not available");
    const auto font = [&](Font f, const wchar_t* family, float size, DWRITE_FONT_WEIGHT weight) {
        if (FAILED(write_->CreateTextFormat(family, nullptr, weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"", fonts_[f].GetAddressOf())))
            throw std::runtime_error("DirectWrite is not available");
    };
    font(Font::Body, L"Segoe UI", 13.5f, DWRITE_FONT_WEIGHT_NORMAL);
    font(Font::Strong, L"Segoe UI", 13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    font(Font::Title, L"Segoe UI", 20, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    font(Font::Small, L"Segoe UI", 12, DWRITE_FONT_WEIGHT_NORMAL);
    font(Font::Icon, L"Segoe MDL2 Assets", 12, DWRITE_FONT_WEIGHT_NORMAL);
}

// ---- drawing

ComPtr<IDWriteTextLayout> Ui::layout(const std::string& s, Font font, float w, float h) {
    const std::wstring text = wide(s);
    ComPtr<IDWriteTextLayout> l;
    write_->CreateTextLayout(text.data(), static_cast<UINT32>(text.size()), fonts_[font].Get(), w, h, l.GetAddressOf());
    return l;
}

float Ui::width(const std::string& s, Font font) {
    const auto l = layout(s, font, 10000, 100);
    DWRITE_TEXT_METRICS m{};
    if (l) l->GetMetrics(&m);
    return std::ceil(m.widthIncludingTrailingWhitespace);
}

float Ui::height(const std::string& s, float w) {
    const auto l = layout(s, Font::Body, w, 10000);
    DWRITE_TEXT_METRICS m{};
    if (l) l->GetMetrics(&m);
    return std::ceil(m.height);
}

void Ui::fill(Rect r, float radius, Vec3 color, float alpha) {
    brush_->SetColor(color_of(color, alpha));
    target_->FillRoundedRectangle({rect_of(r), radius, radius}, brush_.Get());
}

void Ui::outline(Rect r, float radius, Vec3 color, float alpha) {
    brush_->SetColor(color_of(color, alpha));
    target_->DrawRoundedRectangle({rect_of({r.x + 0.5f, r.y + 0.5f, r.w - 1, r.h - 1}), radius, radius}, brush_.Get(), 1);
}

void Ui::text(Rect r, const std::string& s, Font font, std::optional<Vec3> color, Align align, bool wrap) {
    if (s.empty()) return;
    const auto l = layout(s, font, r.w, r.h);
    if (!l) return;
    l->SetTextAlignment(align == Align::Left ? DWRITE_TEXT_ALIGNMENT_LEADING : align == Align::Center ? DWRITE_TEXT_ALIGNMENT_CENTER : DWRITE_TEXT_ALIGNMENT_TRAILING);
    if (!wrap) {
        l->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        l->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        ComPtr<IDWriteInlineObject> dots;
        write_->CreateEllipsisTrimmingSign(fonts_[font].Get(), dots.GetAddressOf());
        const DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
        l->SetTrimming(&trimming, dots.Get());
    }
    brush_->SetColor(color_of(color.value_or(kText)));
    target_->DrawTextLayout({r.x, r.y}, l.Get(), brush_.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

void Ui::dot(float x, float y, Vec3 color) {
    brush_->SetColor(color_of(color, 0.22f));
    target_->FillEllipse({{x, y}, 7, 7}, brush_.Get());
    brush_->SetColor(color_of(color));
    target_->FillEllipse({{x, y}, 4, 4}, brush_.Get());
}

void Ui::card(Rect r, const std::string& title) {
    fill(r, 10, kCard);
    outline(r, 10, kLine);
    text({r.x + 16, r.y + 10, r.w - 32, 24}, title, Font::Strong, accent);
}

// ---- widgets

void Ui::add(Item item) {
    item.layer = layer_;
    added_ = true;
    if (in_area_) {  // what is outside of it cannot be reached
        const Rect& a = areas_.back().r;
        const Rect r = on_screen(item.r);
        const float x = std::max(r.x, a.x), y = std::max(r.y, a.y);
        item.r = {x, y, std::min(r.x + r.w, a.x + a.w) - x, std::min(r.y + r.h, a.y + a.h) - y};
        if (added_ = item.r.w > 0 && item.r.h > 0; !added_) return;
    }
    items_.push_back(std::move(item));
}

Ui::Rect Ui::on_screen(Rect r) const {
    if (!in_area_) return r;
    const auto& [a, view, drawing, height] = areas_.back();
    return {a.x + (r.x - view->x) * view->zoom, a.y + (r.y - view->y) * view->zoom, r.w * view->zoom, r.h * view->zoom};
}

void Ui::begin_area(Rect r, View& view, bool drawing) {
    areas_.push_back({r, &view, drawing, 0});
    in_area_ = true;
    target_->PushAxisAlignedClip(rect_of(r), D2D1_ANTIALIAS_MODE_ALIASED);
    target_->SetTransform(D2D1::Matrix3x2F::Scale(view.zoom, view.zoom) * D2D1::Matrix3x2F::Translation(r.x - view.x * view.zoom, r.y - view.y * view.zoom));
}

void Ui::end_area(float height) {
    Area& a = areas_.back();
    in_area_ = false;
    target_->SetTransform(D2D1::Matrix3x2F::Identity());
    target_->PopAxisAlignedClip();
    if (a.drawing) return;
    a.height = height;
    const float most = std::max(0.0f, height - a.r.h);
    if (a.view->y > most) a.view->y = most, changed();
    if (most > 0) fill({a.r.x + a.r.w - 4, a.r.y + a.r.h * a.view->y / height, 3, a.r.h * a.r.h / height}, 1.5f, kDim, 0.6f);
}

void Ui::box(const std::string& id, Rect r, float radius, Vec3 color, Vec3 edge, Action action) {
    fill(r, radius, hot(id) ? color * 1.25f : color);
    outline(r, radius, edge);
    add({id, r, 0, std::move(action), nullptr});
}

void Ui::graph(Rect r, const std::function<float(float)>& y) {
    fill(r, 6, kField);
    brush_->SetColor(color_of(kLine));
    target_->DrawLine({r.x, r.y + r.h}, {r.x + r.w, r.y}, brush_.Get(), 1);
    brush_->SetColor(color_of(accent));
    constexpr int kSteps = 60;
    const auto at = [&](int i) {
        const float x = static_cast<float>(i) / kSteps;
        return D2D1_POINT_2F{r.x + r.w * x, r.y + r.h * (1 - std::clamp(y(x), 0.0f, 1.0f))};
    };
    for (int i = 0; i < kSteps; ++i) target_->DrawLine(at(i), at(i + 1), brush_.Get(), 2);
    outline(r, 6, kLine);
}

void Ui::field(const std::string& id, Rect r, const std::string& value, size_t most, std::function<void(const std::string&, bool)> typed) {
    const bool on = typing_ == id;
    const std::string shown = on ? narrow(line_) : value;
    fill(r, 6, hot(id) || on ? kFieldHot : kField);
    outline(r, 6, on ? accent : kLine);
    text({r.x + 10, r.y, r.w - 16, r.h}, shown);
    if (on) fill({r.x + 10 + width(narrow(line_.substr(0, caret_)), Font::Body), r.y + 7, 1.5f, r.h - 14}, 0, kText);
    Item item{id, r, 0, nullptr, nullptr};
    item.text = value, item.most = most, item.typed = std::move(typed);
    add(std::move(item));
}

void Ui::type_into(const Item& field) {
    typing_ = field.id;
    line_ = wide(*field.text);
    caret_ = line_.size();
    first_ = true;
}

void Ui::typed() {
    const Item* i = find(typing_);
    if (!i || !i->typed) return;
    const auto tell = i->typed;
    tell(narrow(line_), std::exchange(first_, false));
}

void Ui::type(const std::wstring& s) {
    const Item* i = find(typing_);
    if (!i) return;
    const size_t caret = caret_;
    for (const wchar_t c : s)
        if (c >= L' ' && c != 127 && line_.size() < i->most) line_.insert(caret_++, 1, c);
    if (caret_ != caret) typed();
}

bool Ui::edit(WPARAM key) {
    const auto erase = [&](size_t at) {
        if (at < line_.size()) line_.erase(at, 1), caret_ = at, typed();
    };
    switch (key) {
        case VK_LEFT: caret_ -= caret_ > 0; return true;
        case VK_RIGHT: caret_ += caret_ < line_.size(); return true;
        case VK_HOME: caret_ = 0; return true;
        case VK_END: caret_ = line_.size(); return true;
        case VK_BACK: if (caret_ > 0) erase(caret_ - 1); return true;
        case VK_DELETE: erase(caret_); return true;
        case VK_RETURN:
        case VK_ESCAPE: typing_.clear(); return true;
        case 'V':
            if (GetKeyState(VK_CONTROL) < 0 && OpenClipboard(window_)) {
                std::wstring s;
                if (const HANDLE h = GetClipboardData(CF_UNICODETEXT))
                    if (const auto* p = static_cast<const wchar_t*>(GlobalLock(h))) s = p, GlobalUnlock(h);
                CloseClipboard();
                type(s);
            }
            return true;
        case VK_TAB:
        case VK_UP:
        case VK_DOWN: typing_.clear(); return false;
    }
    return true;  // a letter: it comes as WM_CHAR
}

bool Ui::wheel(float x, float y, float steps) {
    if (!open_.empty()) return first_option_ -= static_cast<int>(steps * 2), true;
    if (top_ > 0) return false;
    for (const Area& a : areas_) {
        if (!inside(a.r, x, y)) continue;
        View& v = *a.view;
        if (a.drawing) {
            const float zoom = std::clamp(v.zoom * std::pow(1.15f, steps), 0.1f, 2.5f);
            v.x += (x - a.r.x) * (1 / v.zoom - 1 / zoom), v.y += (y - a.r.y) * (1 / v.zoom - 1 / zoom);  // what is under the mouse stays there
            v.zoom = zoom;
        } else {
            v.y = std::clamp(v.y - steps * 60, 0.0f, std::max(0.0f, a.height - a.r.h));
        }
        return true;
    }
    return false;
}

void Ui::focus_ring(const std::string& id, Rect r, float radius) {
    if (keyboard_ && focused_ == id) outline({r.x - 3, r.y - 3, r.w + 6, r.h + 6}, radius + 3, kText);
}

void Ui::button(const std::string& id, Rect r, const std::string& s, Action action, bool primary, Font font) {
    const bool on = static_cast<bool>(action), strong = primary && on;
    fill(r, 6, strong ? accent : hot(id) && on ? kFieldHot : kField, strong && hot(id) ? 0.85f : 1);
    if (!strong) outline(r, 6, kLine);
    text({r.x + 6, r.y, r.w - 12, r.h}, s, font, strong ? kBack : on ? kText : kDim * 0.7f, Align::Center);
    focus_ring(id, r, 6);
    add({id, r, 0, std::move(action), nullptr});
}

void Ui::toggle(const std::string& id, Rect r, const std::string& s, bool on, Action action) {
    const bool usable = static_cast<bool>(action);
    const Rect track{r.x + r.w - 38, r.y + (r.h - 20) / 2, 38, 20};
    text({r.x, r.y, r.w - 50, r.h}, s, Font::Body, usable ? kText : kDim * 0.8f);
    fill(track, 10, on ? accent : hot(id) && usable ? kFieldHot : kField, usable ? 1.0f : 0.4f);
    if (!on) outline(track, 10, kDim, usable ? 0.7f : 0.3f);
    brush_->SetColor(color_of(on ? kBack : kDim, usable ? 1.0f : 0.5f));
    target_->FillEllipse({{on ? track.x + 28 : track.x + 10, track.y + 10}, on ? 7.0f : 6.0f, on ? 7.0f : 6.0f}, brush_.Get());
    focus_ring(id, track, 10);
    add({id, r, 0, std::move(action), nullptr});
}

void Ui::slider(const std::string& id, Rect r, float value, float high, Slide slide) {
    const float part = std::clamp(value / high, 0.0f, 1.0f), y = r.y + r.h / 2, x = r.x + 8 + (r.w - 16) * part;
    fill({r.x, y - 2, r.w, 4}, 2, kLine);
    fill({r.x, y - 2, x - r.x, 4}, 2, accent);
    brush_->SetColor(color_of(kText));
    const float radius = hot(id) || dragged_ == id ? 8.0f : 7.0f;
    target_->FillEllipse({{x, y}, radius, radius}, brush_.Get());
    focus_ring(id, r, 4);
    Item item{id, r, 0, nullptr, std::move(slide)};
    item.value = value;
    item.high = high;
    add(std::move(item));
}

void Ui::choice(const std::string& id, Rect r, const std::string& shown, std::vector<Option> options, std::optional<Vec3> color) {
    fill(r, 6, hot(id) || open_ == id ? kFieldHot : kField);
    outline(r, 6, open_ == id ? accent : kLine);
    if (color) fill({r.x + 11, r.y + r.h / 2 - 6, 12, 12}, 6, *color);
    text({r.x + (color ? 32 : 12), r.y, r.w - (color ? 60 : 40), r.h}, shown);
    text({r.x + r.w - 28, r.y, 18, r.h}, "\xEE\x9C\x8D", Font::Icon, kDim, Align::Center);  // a chevron
    focus_ring(id, r, 6);
    if (open_ == id) {
        options_ = std::move(options);
        anchor_ = on_screen(r);
    }
    int chosen = 0;
    for (size_t i = 0; i < options.size(); ++i)
        if (options[i].chosen) chosen = static_cast<int>(i);
    add({id, r, 0, [this, id, chosen] {
        open_ = id;
        first_option_ = std::max(0, chosen - kShownOptions + 2);
        focused_ = "option" + std::to_string(chosen);
    }, nullptr});
}

void Ui::close_popup() {
    focused_ = std::exchange(open_, "");
    options_.clear();
}

void Ui::popup() {
    if (open_.empty() || options_.empty()) return;
    const D2D1_SIZE_F size = target_->GetSize();
    const int all = static_cast<int>(options_.size()), rows = std::min(all, kShownOptions);
    first_option_ = std::clamp(first_option_, 0, all - rows);
    Rect r{anchor_.x, anchor_.y + anchor_.h + 4, anchor_.w, rows * kOption + 8};
    if (r.y + r.h > size.height - 8) r.y = std::max(8.0f, anchor_.y - 4 - r.h);
    layer_ = 1;
    add({"", {0, 0, size.width, size.height}, 0, [this] { close_popup(); }, nullptr});  // a click elsewhere
    fill({r.x + 2, r.y + 4, r.w, r.h}, 8, {0, 0, 0}, 0.45f);
    fill(r, 8, kField);
    outline(r, 8, kLine);
    for (int i = 0; i < rows; ++i) {
        const int n = first_option_ + i;
        const Option& o = options_[n];
        const std::string id = "option" + std::to_string(n);
        const Rect row{r.x + 4, r.y + 4 + i * kOption, r.w - 8, kOption};
        if (hot(id) || (keyboard_ && focused_ == id)) fill(row, 5, kLine);
        if (o.color) fill({row.x + 8, row.y + kOption / 2 - 6, 12, 12}, 6, *o.color);
        text({row.x + (o.color ? 28 : 9), row.y, row.w - (o.color ? 36 : 24), kOption}, o.text, o.chosen ? Font::Strong : Font::Body, o.chosen ? accent : kText);
        add({id, row, 0, [this, action = o.action] { close_popup(); if (action) action(); }, nullptr});
    }
    if (rows < all) {
        const float h = r.h - 12;
        fill({r.x + r.w - 6, r.y + 6 + h * static_cast<float>(first_option_) / static_cast<float>(all), 3, h * static_cast<float>(rows) / static_cast<float>(all)}, 1.5f, kDim, 0.6f);
    }
}

void Ui::ask(const std::string& title, const std::string& s, std::vector<Option> buttons) {
    open_.clear();
    options_.clear();
    dialog_ = Dialog{title, s, std::move(buttons)};
    focused_ = "answer0";
    changed();
}

void Ui::dialog() {
    if (!dialog_) return;
    const Dialog& d = *dialog_;
    const D2D1_SIZE_F size = target_->GetSize();
    constexpr float kWidth = 520, kPad = 24;
    const float text_height = height(d.text, kWidth - 2 * kPad);
    const Rect r{(size.width - kWidth) / 2, std::round((size.height - text_height - 142) / 2), kWidth, text_height + 142};
    layer_ = 2;
    add({"", {0, 0, size.width, size.height}, 0, [] {}, nullptr});
    fill({0, 0, size.width, size.height}, 0, {0, 0, 0}, 0.6f);
    fill(r, 12, kCard);
    outline(r, 12, kLine);
    text({r.x + kPad, r.y + 18, r.w - 2 * kPad, 30}, d.title, Font::Title);
    text({r.x + kPad, r.y + 60, r.w - 2 * kPad, text_height + 4}, d.text, Font::Body, kText * 0.93f, Align::Left, true);
    float x = r.x + r.w - kPad;
    for (size_t i = d.buttons.size(); i-- > 0;) {
        const Option& o = d.buttons[i];
        const float w = std::max(button_width(o.text), 84.0f);
        x -= w;
        button("answer" + std::to_string(i), {x, r.y + r.h - 52, w, 32}, o.text, [this, action = o.action] {
            dialog_.reset();
            focused_.clear();
            if (action) action();
        }, i == 0);
        x -= 10;
    }
}

void Ui::paint() {
    if (!target_) {
        RECT r{};
        GetClientRect(window_, &r);
        const float dpi = static_cast<float>(GetDpiForWindow(window_));
        const auto how = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(), dpi, dpi);
        ComPtr<ID2D1HwndRenderTarget> made;
        if (FAILED(factory_->CreateHwndRenderTarget(how, D2D1::HwndRenderTargetProperties(window_, D2D1::SizeU(r.right, r.bottom)), &made)) || FAILED(made.As(&target_)) ||
            FAILED(target_->CreateSolidColorBrush(color_of(kText), brush_.ReleaseAndGetAddressOf()))) {
            target_.Reset();
            return;
        }
    }
    items_.clear();
    areas_.clear();
    layer_ = 0;
    target_->BeginDraw();
    target_->Clear(color_of(kBack));
    if (content) content(*this);
    popup();
    dialog();
    top_ = layer_;
    if (!typing_.empty() && !find(typing_)) typing_.clear();
    if (target_->EndDraw() == D2DERR_RECREATE_TARGET) {
        target_.Reset();
        changed();
    }
}

bool Ui::picture(const std::filesystem::path& file, int width, int height, const std::function<void()>& draw) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool ok = [&] {
        ComPtr<IWICImagingFactory> wic;
        ComPtr<IWICBitmap> bitmap;
        ComPtr<ID2D1RenderTarget> target;
        ComPtr<ID2D1SolidColorBrush> brush;
        const UINT w = static_cast<UINT>(width), h = static_cast<UINT>(height);
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) || FAILED(wic->CreateBitmap(w, h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap)) ||
            FAILED(factory_->CreateWicBitmapRenderTarget(bitmap.Get(), D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96), &target)) ||
            FAILED(target->CreateSolidColorBrush(color_of(kText), &brush)))
            return false;
        target_.Swap(target), brush_.Swap(brush);
        const auto items = items_;
        const auto areas = areas_;
        const std::string hovered = std::exchange(hovered_, "");
        target_->BeginDraw();
        target_->Clear(color_of(kBack));
        draw();
        const bool drawn = SUCCEEDED(target_->EndDraw());
        target_.Swap(target), brush_.Swap(brush);
        items_ = items, areas_ = areas, hovered_ = hovered;
        std::vector<uint8_t> pixels(static_cast<size_t>(w) * h * 4);
        return drawn && SUCCEEDED(bitmap->CopyPixels(nullptr, w * 4, static_cast<UINT>(pixels.size()), pixels.data())) && save_png(file, w, h, pixels);
    }();
    if (SUCCEEDED(com)) CoUninitialize();
    return ok;
}

// ---- input

const Ui::Item* Ui::at(float x, float y) const {
    for (size_t i = items_.size(); i-- > 0;)
        if (inside(items_[i].r, x, y)) return &items_[i];
    return nullptr;
}

const Ui::Item* Ui::find(const std::string& id) const {
    const auto it = std::find_if(items_.begin(), items_.end(), [&](const Item& i) { return !id.empty() && i.id == id; });
    return it == items_.end() ? nullptr : &*it;
}

void Ui::slide_to(float x) {
    const Item* i = find(dragged_);
    if (!i || !i->slide) return;
    const float part = std::clamp((x - i->r.x - 8) / (i->r.w - 16), 0.0f, 1.0f);
    const auto slide = i->slide;
    slide(std::round(part * i->high * 100) / 100, false);
}

void Ui::move_focus(int by) {
    std::vector<const Item*> all;
    for (const Item& i : items_)
        if (i.layer == top_ && !i.id.empty() && usable(i)) all.push_back(&i);
    if (all.empty()) return;
    const int n = static_cast<int>(all.size());
    const auto now = std::find_if(all.begin(), all.end(), [&](const Item* i) { return i->id == focused_; });
    const int next = now == all.end() ? (by > 0 ? 0 : n - 1) : (static_cast<int>(now - all.begin()) + by + n) % n;
    focused_ = all[next]->id;
    if (all[next]->typed) type_into(*all[next]);
}

bool Ui::key(WPARAM key) {
    if (!typing_.empty()) {
        changed();
        if (edit(key)) return true;
    }
    if (carry_ && key == VK_ESCAPE) return ReleaseCapture(), true;
    if (top_ == 0 && shortcut && shortcut(key, GetKeyState(VK_CONTROL) < 0)) return changed(), true;
    const bool shown = std::exchange(keyboard_, true);
    changed();
    const Item* i = find(focused_);
    switch (key) {
        case VK_TAB: move_focus(GetKeyState(VK_SHIFT) < 0 ? -1 : 1); return true;
        case VK_UP:
        case VK_DOWN: {
            const int by = key == VK_UP ? -1 : 1;
            if (open_.empty()) return move_focus(by), true;
            const int n = std::clamp((focused_.starts_with("option") ? std::atoi(focused_.c_str() + 6) : 0) + by, 0, static_cast<int>(options_.size()) - 1);
            focused_ = "option" + std::to_string(n);
            first_option_ = std::clamp(first_option_, n - kShownOptions + 1, n);
            return true;
        }
        case VK_LEFT:
        case VK_RIGHT:
            if (i && i->slide) {
                const auto slide = i->slide;
                slide(std::clamp(std::round((i->value + (key == VK_LEFT ? -0.05f : 0.05f)) * 100) / 100, 0.0f, i->high), true);
            } else if (dialog_) {
                move_focus(key == VK_LEFT ? -1 : 1);
            }
            return true;
        case VK_RETURN:
        case VK_SPACE:
            if (i && i->layer == top_ && i->action) {
                const Action action = i->action;
                action();
            }
            return true;
        case VK_ESCAPE:
            if (!open_.empty()) close_popup();
            else dialog_.reset();
            return true;
    }
    keyboard_ = shown;
    return false;
}

bool Ui::handle(UINT message, WPARAM wp, LPARAM lp) {
    const float scale = 96.0f / static_cast<float>(GetDpiForWindow(window_));
    const float x = static_cast<float>(GET_X_LPARAM(lp)) * scale, y = static_cast<float>(GET_Y_LPARAM(lp)) * scale;
    if (keys && (message == WM_KEYDOWN || message == WM_KEYUP || message == WM_SYSKEYDOWN || message == WM_SYSKEYUP || message == WM_CHAR || message == WM_SYSCHAR))
        if (const auto first = keys; first(message, wp, lp)) return changed(), true;
    switch (message) {
        case WM_ERASEBKGND: return true;
        case WM_PAINT: {
            PAINTSTRUCT p;
            BeginPaint(window_, &p);
            paint();
            EndPaint(window_, &p);
            return true;
        }
        case WM_SIZE:
        case WM_DPICHANGED: target_.Reset(); changed(); return false;
        case WM_MOUSEMOVE: {
            if (!tracking_) {
                TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, window_, 0};
                tracking_ = TrackMouseEvent(&t) != 0;
            }
            if (!dragged_.empty()) return slide_to(x), changed(), true;
            if (carry_ && (moving_ || std::hypot(x - down_x_, y - down_y_) > 4)) {
                moving_ = true;
                pressed_.clear();
                return carry_(Carry::Move, x, y), changed(), true;
            }
            if (moved_ && (moving_ || std::hypot(x - down_x_, y - down_y_) > 4)) {
                moving_ = true;
                pressed_.clear();
                moved_->view->x = moved_from_.x - (x - down_x_) / moved_->view->zoom, moved_->view->y = moved_from_.y - (y - down_y_) / moved_->view->zoom;
                return changed(), true;
            }
            const Item* i = at(x, y);
            const std::string now = i && usable(*i) ? i->id : "";
            if (now != hovered_) hovered_ = now, changed();
            return true;
        }
        case WM_MOUSELEAVE:
            tracking_ = false;
            hovered_.clear();
            changed();
            return true;
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK: {
            keyboard_ = false;
            keys = nullptr;
            typing_.clear();
            changed();
            const Item* i = at(x, y);
            down_x_ = x, down_y_ = y, moving_ = false;
            carry_ = i ? i->carry : nullptr;
            if (top_ == 0 && !carry_)
                for (const Area& a : areas_)
                    if (a.drawing && inside(a.r, x, y)) moved_ = a, moved_from_ = *a.view, SetCapture(window_);
            if (!i || !usable(*i)) return true;
            focused_ = pressed_ = i->id;
            SetCapture(window_);
            if (i->slide) {
                dragged_ = i->id;
                const auto slide = i->slide;
                slide(i->value, true);
                slide_to(x);
            } else if (i->typed) {
                type_into(*i);
            } else if (i->id.empty()) {
                const Action action = i->action;
                action();
            }
            changed();
            return true;
        }
        case WM_LBUTTONUP: {
            const std::string pressed = std::exchange(pressed_, "");
            const bool dragged = !std::exchange(dragged_, "").empty();
            moved_.reset();
            if (const auto carry = std::exchange(carry_, nullptr); carry && moving_) carry(Carry::Drop, x, y);
            ReleaseCapture();
            const Item* i = at(x, y);
            if (!dragged && i && !pressed.empty() && i->id == pressed && i->action) {
                const Action action = i->action;
                action();
            }
            changed();
            return true;
        }
        case WM_CAPTURECHANGED:
            dragged_.clear();
            moved_.reset();
            if (const auto carry = std::exchange(carry_, nullptr); carry && moving_) carry(Carry::Cancel, 0, 0), changed();
            return true;
        case WM_MOUSEWHEEL: {
            POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};  // on the screen
            ScreenToClient(window_, &p);
            if (wheel(static_cast<float>(p.x) * scale, static_cast<float>(p.y) * scale, static_cast<float>(GET_WHEEL_DELTA_WPARAM(wp)) / WHEEL_DELTA)) changed();
            return true;
        }
        case WM_CHAR:
            if (!typing_.empty() && GetKeyState(VK_CONTROL) >= 0) type(std::wstring(1, static_cast<wchar_t>(wp))), changed();
            return true;
        case WM_KEYDOWN: return key(wp);
    }
    return false;
}

}  // namespace anycockpit

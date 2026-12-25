// The tab "Look".
#include "editor/editor.h"

#include <algorithm>
#include <cmath>

#include "core/language.h"
#include "editor/layout.h"

namespace anycockpit {

const std::array<NamedColor, 8> kColors{{
    {"Orange", {1, 0.36f, 0.05f}}, {"Amber", {1, 0.62f, 0.05f}},   {"Green", {0.12f, 1, 0.25f}},  {"Turquoise", {0.05f, 0.9f, 0.7f}},
    {"Blue", {0.08f, 0.55f, 1}},   {"Violet", {0.5f, 0.2f, 1}}, {"Red", {1, 0.08f, 0.05f}}, {"White", {0.65f, 0.8f, 1}}}};

namespace {

float hue(Vec3 c) {  // degrees, 0 is red
    const float high = std::max({c.x, c.y, c.z}), range = high - std::min({c.x, c.y, c.z});
    if (range < 1e-4f) return 0;
    const float h = high == c.x ? (c.y - c.z) / range : high == c.y ? 2 + (c.z - c.x) / range : 4 + (c.x - c.y) / range;
    return std::fmod(h * 60 + 360, 360.0f);
}

Vec3 with_hue(Vec3 c, float degrees) {  // equally bright and saturated
    const float high = std::max({c.x, c.y, c.z}), low = std::min({c.x, c.y, c.z});
    const auto part = [&](float offset) {
        const float k = std::fmod(offset + degrees / 60 + 12, 6.0f);
        return high - (high - low) * std::clamp(std::min(k, 4 - k), 0.0f, 1.0f);
    };
    return {part(5), part(3), part(1)};
}

}  // namespace

void Editor::look_page() {
    header(tr("Look and feel"));
    const auto adjust = [this](float Profile::*field, float by, float high) {
        return [this, field, by, high] {
            change([&](Profile& p) { p.*field = std::round(std::clamp(p.*field + by, 0.0f, high) * 100) / 100; });
        };
    };
    menu_.button(2, 0, 6, tr("Hologram"), [this] { change([](Profile& p) { p.style = Style::Hologram; }); }, profile_.style == Style::Hologram);
    const auto made = std::find_if(materials_.begin(), materials_.end(), [&](const Material& m) { return m.id == profile_.material; });
    menu_.button(2, 6, 12, profile_.style == Style::Metal && made != materials_.end() ? tr("Material: {}", tr(made->name)) : tr("Material"), [this] { go(Page::Materials); },
                 profile_.style == Style::Metal);
    menu_.button(3, 0, 6, tr("Gloves and watch"), [this] { go(Page::Gloves); });
    menu_.button(3, 6, 12, tr("Colour of the light"), [this] { go(Page::Colors); });
    const auto fade = [this](float by) {
        return [this, by] { change([&](Profile& p) { p.opacity = 1 - std::clamp(std::round((1 - p.opacity + by) * 10) / 10, 0.0f, 1.0f); }); };
    };
    add_stepper(menu_, 4, tr("Transparency"), number(std::round((1 - profile_.opacity) * 100)) + "%", fade(-0.1f), fade(0.1f));
    menu_.button(5, 0, 12, profile_.reveal ? tr("Show near a hand: yes") : tr("Show near a hand: no"), [this] {
        change([](Profile& p) { p.reveal = !p.reveal; });
    }, profile_.reveal);
    add_stepper(menu_, 6, tr("Vibration"), number(profile_.haptics), adjust(&Profile::haptics, -0.1f, 2), adjust(&Profile::haptics, 0.1f, 2));
    add_stepper(menu_, 7, tr("Click sound"), number(profile_.sound), adjust(&Profile::sound, -0.1f, 1), adjust(&Profile::sound, 0.1f, 1));
}

void Editor::colors_page() {
    header(tr("Colour of the light"), Page::Look);
    for (int n = 0; n < 8; ++n) {
        const auto& [name, color] = kColors[n];
        const float from = n % 2 ? 6.0f : 0.0f;
        menu_.button(kFirstRow + n / 2, from, from + 6, tr(name), [this, c = color] { change([&](Profile& p) { p.color = c; }); },
                     length(profile_.color - color) < 0.02f, color);
    }
    const auto turn = [this](float by) {
        return [this, by] {
            change([&](Profile& p) { p.color = with_hue(p.color, std::fmod(std::round(hue(p.color) / 10) * 10 + by + 360, 360.0f)); });
        };
    };
    add_stepper(menu_, 6, tr("Hue"), number(std::round(hue(profile_.color))) + "°", turn(-10), turn(10));
}

void Editor::materials_page() {
    header(tr("Material"), Page::Look);
    std::vector<Entry> entries;
    for (const Material& m : materials_)
        entries.push_back({tr(m.name), [this, id = m.id] { change([&](Profile& p) { p.style = Style::Metal, p.material = id; }); }, profile_.style == Style::Metal && m.id == profile_.material});
    add_list(menu_, entries, 2, 2, 7);
}

void Editor::gloves_page() {
    header(tr("Gloves and watch"), Page::Look);
    std::vector<Entry> entries;
    for (const Glove& g : gloves_)
        entries.push_back({tr(g.name), [this, id = g.id] { change([&](Profile& p) { p.gloves = id; }); }, g.id == profile_.gloves});
    add_list(menu_, entries, 1, 2, 6);
    const std::pair<const char*, Wrist> wrists[] = {{"No watch", Wrist::None}, {"On the left", Wrist::Left}, {"On the right", Wrist::Right}};
    for (int i = 0; i < 3; ++i) {
        const float from = 4.0f * static_cast<float>(i);
        menu_.button(8, from, from + 4, tr(wrists[i].first), [this, w = wrists[i].second] { change([&](Profile& p) { p.watch = w; }); }, profile_.watch == wrists[i].second);
    }
}

}  // namespace anycockpit

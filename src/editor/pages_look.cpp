// The tab "Look".
#include "editor/editor.h"

#include <algorithm>
#include <cmath>

#include "controls/size.h"
#include "core/board.h"
#include "core/language.h"
#include "editor/layout.h"

namespace anycockpit {

const std::array<NamedColor, 8> kColors{{
    {"Orange", {1, 0.36f, 0.05f}}, {"Amber", {1, 0.62f, 0.05f}},   {"Green", {0.12f, 1, 0.25f}},  {"Turquoise", {0.05f, 0.9f, 0.7f}},
    {"Blue", {0.08f, 0.55f, 1}},   {"Violet", {0.5f, 0.2f, 1}}, {"Red", {1, 0.08f, 0.05f}}, {"White", {0.65f, 0.8f, 1}}}};

// Linear, as they are in the files: not as bright as they seem.
const std::array<NamedColor, 12> kCovers{{
    {"Black", {0.018f, 0.018f, 0.02f}}, {"Graphite", {0.06f, 0.064f, 0.072f}}, {"Grey", {0.2f, 0.205f, 0.215f}}, {"White", {0.62f, 0.62f, 0.61f}},
    {"Sand", {0.36f, 0.27f, 0.15f}},    {"Brown", {0.13f, 0.055f, 0.022f}},     {"Olive green", {0.1f, 0.12f, 0.045f}}, {"Green", {0.03f, 0.22f, 0.06f}},
    {"Deep blue", {0.025f, 0.1f, 0.42f}},    {"Red", {0.45f, 0.02f, 0.015f}},       {"Orange", {0.62f, 0.17f, 0.015f}},     {"Yellow", {0.65f, 0.44f, 0.03f}}}};

namespace {

std::string percent(float v) { return number(std::round(v * 100)) + "%"; }

float strongest(Vec3 c) { return std::max({c.x, c.y, c.z}); }
bool colourless(Vec3 c) { return strongest(c) - std::min({c.x, c.y, c.z}) < 0.15f * strongest(c); }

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
    const auto worn = std::find_if(gloves_.begin(), gloves_.end(), [&](const Glove& g) { return g.id == profile_.gloves; });
    menu_.button(2, 0, 12, tr("Controls: {}", cover_name(profile_.cover)), [this] { go(Page::Materials); });
    menu_.button(3, 0, 12, tr("Gloves: {}", worn != gloves_.end() ? tr(worn->name) : profile_.gloves), [this] { go(Page::Gloves); });
    menu_.button(4, 0, 12, tr("Colour of the light"), [this] { open_colors(Tint::Light); });
    const std::pair<const char*, Wrist> wrists[] = {{"No watch", Wrist::None}, {"On the left", Wrist::Left}, {"On the right", Wrist::Right}};
    for (int i = 0; i < 3; ++i) {
        const float from = 4.0f * static_cast<float>(i);
        menu_.button(5, from, from + 4, tr(wrists[i].first), [this, w = wrists[i].second] { change([&](Profile& p) { p.watch = w; }); }, profile_.watch == wrists[i].second);
    }
    menu_.hint(6, 0, 12, tr("Clicks and stops of the cockpit, felt in the hand; 0: off"));
    add_stepper(menu_, 6, tr("Vibration"), percent(profile_.haptics), adjust(&Profile::haptics, -0.1f, 2), adjust(&Profile::haptics, 0.1f, 2));
    int row = 7;
    if (std::any_of(profile_.bindings.begin(), profile_.bindings.end(), [](const Binding& b) { return b.target.starts_with("xbox:"); })) {
        menu_.hint(row, 0, 12, tr("What the game sends to the gamepad, felt by the hand on a control"));
        add_stepper(menu_, row++, tr("Vibration of the game"), percent(profile_.game_vibration), adjust(&Profile::game_vibration, -0.1f, 1), adjust(&Profile::game_vibration, 0.1f, 1));
    }
    add_stepper(menu_, row, tr("Click sound"), percent(profile_.sound), adjust(&Profile::sound, -0.1f, 1), adjust(&Profile::sound, 0.1f, 1));
}

void Editor::open_colors(Tint tint) {
    colors_from_ = page_;
    tint_ = tint;
    go(Page::Colors);
}

Cover& Editor::colored(Profile& p) const {
    return colors_from_ == Page::Dress ? *p.controls[cockpit_.selected()].cover : p.cover;
}

std::optional<Vec3>& Editor::chosen(Profile& p) const {
    Paint& paint = tint_ == Tint::Controls || tint_ == Tint::Grips ? colored(p).paint : p.glove_paint;
    return tint_ == Tint::Controls || tint_ == Tint::Glove ? paint.main : paint.second;
}

Vec3 Editor::cover_color() const {
    if (tint_ == Tint::Controls || tint_ == Tint::Grips) {
        Profile now = profile_;
        const Cover& cover = colored(now);
        for (const Material& m : materials_)
            if (m.id == cover.material) return color_of(painted(m, cover.paint), tint_ == Tint::Grips);
    }
    for (const Glove& g : gloves_)
        if ((tint_ == Tint::Glove || tint_ == Tint::GloveSecond) && g.id == profile_.gloves) return color_of(painted(g, profile_.glove_paint), tint_ == Tint::GloveSecond);
    return {};
}

void Editor::cover_page() {
    const bool controls = tint_ == Tint::Controls || tint_ == Tint::Grips;
    header(tint_ == Tint::Controls ? tr("Controls: main colour") : tint_ == Tint::Grips ? tr("Controls: colour of the handles")
           : tint_ == Tint::Glove ? tr("Gloves: main colour") : tr("Gloves: second colour"), !controls ? Page::Gloves : colors_from_ == Page::Dress ? Page::Dress : Page::Materials);
    Profile now = profile_;
    const bool own = chosen(now).has_value();
    const Vec3 color = cover_color();
    menu_.button(2, 0, 12, tr("Original colour"), [this] { change([&](Profile& p) { chosen(p).reset(); }); }, !own);
    for (int n = 0; n < 12; ++n) {
        const auto& [name, c] = kCovers[static_cast<size_t>(n)];
        const float from = 4.0f * static_cast<float>(n % 3);
        menu_.button(3 + n / 3, from, from + 4, tr(name), [this, c = c] { change([&](Profile& p) { chosen(p) = c; }); }, own && length(color - c) < 0.005f, c);
    }
    const auto paint = [this](Vec3 c) { return [this, c] { change([&](Profile& p) { chosen(p) = c; }); }; };
    if (colourless(color)) add_stepper(menu_, 7, tr("Hue"), "-", nullptr, nullptr);
    else {
        const float at = std::round(hue(color) / 10) * 10;
        add_stepper(menu_, 7, tr("Hue"), number(std::round(hue(color))) + "°", paint(with_hue(color, std::fmod(at + 350, 360.0f))), paint(with_hue(color, std::fmod(at + 10, 360.0f))));
    }
    // As the eye sees it: in even steps.
    const float seen = std::pow(std::max(strongest(color), 1e-4f), 1 / 2.2f);
    const auto brighter = [&](float by) { return color * (std::pow(std::clamp(std::round((seen + by) * 20) / 20, 0.1f, 1.0f), 2.2f) / std::max(strongest(color), 1e-4f)); };
    add_stepper(menu_, 8, tr("Brightness"), number(std::round(seen * 100)) + "%", paint(brighter(-0.05f)), paint(brighter(0.05f)));
}

void Editor::colors_page() {
    if (tint_ != Tint::Light) return cover_page();
    header(tr("Colour of the light"), colors_from_ == Page::Materials ? Page::Materials : Page::Look);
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

std::string Editor::cover_name(const Cover& cover) const {
    if (cover.style == Style::Hologram) return tr("Hologram");
    const auto made = std::find_if(materials_.begin(), materials_.end(), [&](const Material& m) { return m.id == cover.material; });
    return made != materials_.end() ? tr(made->name) : cover.material;
}

std::vector<Entry> Editor::covers(const Cover* now, const std::function<void(const std::function<void(Cover&)>&)>& pick) {
    const bool metal = now && now->style == Style::Metal;
    std::vector<Entry> entries{{tr("Hologram"), [pick] { pick([](Cover& c) { c.style = Style::Hologram; }); }, now && !metal}};
    for (const Material& m : materials_)
        entries.push_back({tr(m.name), [pick, id = m.id] { pick([&](Cover& c) { c.use_material(id); }); }, metal && m.id == now->material});
    return entries;
}

void Editor::materials_page() {
    header(tr("Look of the controls"), Page::Look);
    const bool metal = profile_.cover.style == Style::Metal;
    add_list(menu_, covers(&profile_.cover, [this](const std::function<void(Cover&)>& edit) { change([&](Profile& p) { edit(p.cover); }); }), 3, 2, 3);
    if (metal) {
        menu_.button(5, 0, 6, tr("Main colour"), [this] { open_colors(Tint::Controls); }, profile_.cover.paint.main.has_value());
        menu_.button(5, 6, 12, tr("Colour of the handles"), [this] { open_colors(Tint::Grips); }, profile_.cover.paint.second.has_value());
        const auto lamp = [this](float by) {
            return [this, by] { change([&](Profile& p) { p.backlight = std::clamp(std::round((p.backlight + by) * 10) / 10, 0.0f, 1.0f); }); };
        };
        menu_.hint(6, 0, 12, tr("In the dark: the cockpit dims and its lamps shine"));
        add_stepper(menu_, 6, tr("Backlight"), number(std::round(profile_.backlight * 100)) + "%", lamp(-0.1f), lamp(0.1f));
    } else {
        menu_.button(5, 0, 12, tr("Colour of the light"), [this] { open_colors(Tint::Light); });
    }
    const auto fade = [this](float by) {
        return [this, by] { change([&](Profile& p) { p.opacity = 1 - std::clamp(std::round((1 - p.opacity + by) * 10) / 10, 0.0f, 1.0f); }); };
    };
    add_stepper(menu_, 7, tr("Transparency"), number(std::round((1 - profile_.opacity) * 100)) + "%", fade(-0.1f), fade(0.1f));
    menu_.hint(8, 0, 12, tr("Faint controls get clear when a hand comes near"));
    menu_.button(8, 0, 12, profile_.reveal ? tr("Show near a hand: yes") : tr("Show near a hand: no"), [this] {
        change([](Profile& p) { p.reveal = !p.reveal; });
    }, profile_.reveal);
}

std::string Editor::look_name(const Placement& p) const {
    std::string name = p.cover ? cover_name(*p.cover) : p.panel.empty() ? tr("as all") : tr("as the panel");
    if (p.opacity) name += ", " + number(std::round((1 - *p.opacity) * 100)) + "%";
    return name;
}

void Editor::dress_page() {
    const Placement p = *selected();
    const int n = cockpit_.selected();
    header(tr("{}: look", display_name(p)), Page::Control);
    const Look look = look_of(p, profile_);
    std::vector<Entry> entries = covers(p.cover ? &*p.cover : nullptr, [this, n, now = look.cover](const std::function<void(Cover&)>& edit) {
        change([&](Profile& q) {
            Cover cover = now;
            edit(cover);
            q.controls[n].cover = cover;
        });
    });
    const std::string otherwise = p.panel.empty() ? tr("As all") : tr("As the panel");
    entries.insert(entries.begin(), {otherwise, [this, n] { change([n](Profile& q) { q.controls[n].cover.reset(); }); }, !p.cover});
    add_list(menu_, entries, 3, 2, 4);
    if (p.cover && p.cover->style == Style::Metal) {
        menu_.button(6, 0, 6, tr("Main colour"), [this] { open_colors(Tint::Controls); }, p.cover->paint.main.has_value());
        menu_.button(6, 6, 12, tr("Colour of the handles"), [this] { open_colors(Tint::Grips); }, p.cover->paint.second.has_value());
    }
    constexpr float kStepper = 8.6f;
    const int row = 7;
    const auto fade = [this, n, now = look.opacity](float by) {
        return [=, this] { change([&](Profile& q) { q.controls[n].opacity = 1 - std::clamp(std::round((1 - now + by) * 10) / 10, 0.0f, 1.0f); }); };
    };
    add_stepper(menu_, row, tr("Transparency"), number(std::round((1 - look.opacity) * 100)) + "%", fade(-0.1f), fade(0.1f), kStepper);
    menu_.button(row, kStepper, 12, otherwise, [this, n] { change([n](Profile& q) { q.controls[n].opacity.reset(); }); }, !p.opacity);
    if (cockpit_.instances()[n].control->grip_near({}, 0).radius <= 0) return;  // no hand holds it
    const auto hand = [this, n, now = look.hand.value_or(look.cover.style == Style::Hologram ? 0.6f : 1.0f)](float by) {
        return [=, this] { change([&](Profile& q) { q.controls[n].hand = std::clamp(std::round((now - by) * 10) / 10, 0.0f, 1.0f); }); };
    };
    menu_.hint(row + 1, 0, 12, tr("How transparent your hand is while it holds this control"));
    add_stepper(menu_, row + 1, tr("Hand on it"), look.hand ? number(std::round((1 - *look.hand) * 100)) + "%" : tr("auto"), hand(-0.1f), hand(0.1f), kStepper);
    menu_.button(row + 1, kStepper, 12, tr("As all"), [this, n] { change([n](Profile& q) { q.controls[n].hand.reset(); }); }, !p.hand);
}

void Editor::size_page() {
    const Placement p = *selected();
    const int n = cockpit_.selected();
    const nlohmann::json& type = cockpit_.types().at(p.type).params;
    header(tr("{}: size", display_name(p)), Page::Control);
    int row = kFirstRow;
    const auto line = [&](const std::string& name, const char* key, float low, float high) {
        const float now = p.params.value(key, 1.0f);
        const auto by = [&](float more) {
            const float to = std::round(std::clamp(now + more, low, high) * 10) / 10;
            return [this, n, key, to] {
                change([&](Profile& q) {
                    if (to == 1) q.controls[n].params.erase(key);
                    else q.controls[n].params[key] = std::round(to * 10.0) / 10.0;
                });
            };
        };
        add_stepper(menu_, row++, name, number(std::round(now * 100)) + "%", by(-0.1f), by(0.1f));
    };
    if (p.panel.empty()) {
        const SizeRange range = size_range({}, type.contains("width") ? nlohmann::json::object() : type);
        menu_.hint(row, 0, 12, tr("All of it; under a handle only the base"));
        line(tr("Size"), "size", range.low, range.high);
    }
    if (has_length(type) && p.panel.empty()) {
        menu_.hint(row, 0, 12, tr("Longer is finer, shorter is quicker"));
        line(tr("Length of the travel"), "base_length", kShortBase, kLongBase);
    }
    if (has_height(type)) {
        menu_.hint(row, 0, 12, tr("Down to 10%: a flat plate"));
        line(tr("Height of the base"), "base_height", kFlat, kHighest);
        menu_.text(row + 1, 0, 12, tr("The handle stays as large as your controller"));
    }
}

void Editor::gloves_page() {
    header(tr("Gloves"), Page::Look);
    std::vector<Entry> entries;
    bool plain = false;
    for (const Glove& g : gloves_) {
        const bool worn = g.id == profile_.gloves;
        plain = plain || (worn && g.zones.empty());
        entries.push_back({tr(g.name), [this, id = g.id] { change([&](Profile& p) { p.use_gloves(id); }); }, worn});
    }
    add_list(menu_, entries, 2, 2, 4);
    const auto fade = [this](int row, const std::string& name, std::optional<float> Profile::* what, float otherwise) {
        const std::optional<float> now = profile_.*what;
        const auto by = [&](float more) {
            const float to = std::clamp(std::round((now.value_or(otherwise) - more) * 10) / 10, 0.0f, 1.0f);
            return [this, what, to] { change([&](Profile& p) { p.*what = to; }); };
        };
        constexpr float kStepper = 8.6f;
        add_stepper(menu_, row, name, now ? number(std::round((1 - *now) * 100)) + "%" : tr("auto"), by(-0.1f), by(0.1f), kStepper);
        menu_.button(row, kStepper, 12, tr("Auto"), [this, what] { change([&](Profile& p) { (p.*what).reset(); }); }, !now);
    };
    menu_.hint(7, 0, 12, tr("Of a hand that holds nothing"));
    fade(7, tr("Transparency"), &Profile::glove_opacity, 1);
    menu_.hint(8, 0, 12, tr("Transparency of a hand that holds a control"));
    fade(8, tr("Holding a control"), &Profile::glove_opacity_held, profile_.cover.style == Style::Hologram ? 0.6f : 1.0f);
    if (plain) return menu_.text(6, 0, 12, tr("These have the colours of the controls"));
    menu_.button(6, 0, 6, tr("Main colour"), [this] { open_colors(Tint::Glove); }, profile_.glove_paint.main.has_value());
    menu_.button(6, 6, 12, tr("Second colour"), [this] { open_colors(Tint::GloveSecond); }, profile_.glove_paint.second.has_value());
}

}  // namespace anycockpit

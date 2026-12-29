#include "app/editor_tab.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

#include "core/keys.h"
#include "core/language.h"
#include "editor/assign.h"
#include "editor/changes.h"
#include "editor/layout.h"

namespace anycockpit {

namespace {

using Font = Ui::Font;
using Align = Ui::Align;
using Rect = Ui::Rect;

constexpr float kProperties = 380, kGap = 14, kLine = 34, kField = 28, kName = 148;
constexpr float kReadable = 0.5f;  // zoom: below it only names are shown, in large letters
constexpr Vec3 kGround{0.070f, 0.084f, 0.106f}, kPanel{0.100f, 0.122f, 0.152f}, kThing{0.140f, 0.170f, 0.210f}, kEdge{0.215f, 0.255f, 0.310f};

// "vjoy:1:button:5" -> "vJoy 1: 5", "key:Ctrl+G" -> "Ctrl+G": there is little room on a button.
std::string in_short(const std::string& target) {
    if (target.starts_with("key:")) return target.substr(4);
    char kind[16] = {}, name[32] = {};
    int device = 0;
    if (std::sscanf(target.c_str(), "vjoy:%d:%15[^:]:%31s", &device, kind, name) == 3) return "vJoy " + std::to_string(device) + ": " + name;
    return target.starts_with("xbox:") ? "Xbox " + target.substr(target.rfind(':') + 1) : target;
}

std::string targets(const Sheet::Line& line) {
    std::string s;
    for (const Sheet::Bound& b : line.bound) {
        if (!s.empty()) return s + " +" + std::to_string(line.bound.size() - 1);
        s = in_short(b.target);
    }
    return s;
}

float longest_word(const std::string& s) {
    size_t longest = 0;
    for (size_t from = 0; from < s.size();) {
        const size_t to = std::min(s.find(' ', from), s.size());
        longest = std::max(longest, wide(s.substr(from, to - from)).size());
        from = to + 1;
    }
    return static_cast<float>(longest);
}

std::string percent(float v) { return std::to_string(std::lround(v * 100)) + " %"; }

}  // namespace

void EditorTab::draw(Ui& ui, Rect r, const Status& now) {
    if (!now.sheet) return ui.text(r, tr("connecting…"), Font::Body, Ui::kDim, Align::Center);
    const Sheet& sheet = *now.sheet;
    if (now.file != file_) file_ = now.file, fitted_ = false, selected_.clear(), opened_.clear();
    if (now.selected != told_) {  // the player has taken another one in the headset
        told_ = now.selected;
        if (!told_.empty() && told_ != selected_) selected_ = told_, opened_.clear(), properties_ = {};
    }
    const Rect cockpit{r.x, r.y, r.w - kProperties - kGap, r.h};
    if (sheet_ != now.sheet) keep_view(now);
    if (!fitted_ || cockpit.w != width_ || cockpit.h != height_) fit(cockpit, sheet);
    ui.shortcut = [this, &ui](WPARAM key, bool ctrl) {
        if (ctrl && key == 'Z') return send_([](Engine& e) { e.editor().undo(); }), true;
        const Control* c = key == VK_DELETE && sheet_ ? sheet_->find(selected_) : nullptr;
        if (c) erase(ui, *c);
        return c != nullptr;
    };
    draw_cockpit(ui, cockpit, sheet);
    const Rect side{r.x + r.w - kProperties, r.y, kProperties, r.h};
    if (sheet.find(selected_)) draw_properties(ui, side, sheet);
    else draw_catalogue(ui, side, sheet);
    if (carried_) draw_carried(ui, cockpit, sheet);
}

void EditorTab::choose(const std::string& control) {
    if (control == selected_) return;
    selected_ = told_ = control;
    opened_.clear();
    properties_ = {};
    send_([control](Engine& e) { e.editor().select(control); });
}

void EditorTab::erase(Ui& ui, const Control& c) {
    const auto gone = [this, id = c.id] { send_([id](Engine& e) { e.editor().erase(id); }); };
    if (c.needed_by == 0) return gone();
    ui.ask(tr("Delete {}?", c.name), tr("Actions that depend on it: {}", std::to_string(c.needed_by)) + "\n" + tr("They will be deleted too"), {{tr("Delete"), gone, true}, {tr("Cancel"), [] {}}});
}

// ---- the cockpit

void EditorTab::fit(Rect r, const Sheet& sheet) {
    constexpr float kMargin = 24;
    cockpit_.zoom = std::clamp(std::min((r.w - 2 * kMargin) / std::max(sheet.width, 1.0f), (r.h - 2 * kMargin) / std::max(sheet.height, 1.0f)), 0.1f, 1.0f);
    cockpit_.x = (sheet.width - r.w / cockpit_.zoom) / 2, cockpit_.y = (sheet.height - r.h / cockpit_.zoom) / 2;
    width_ = r.w, height_ = r.h;
    fitted_ = true;
    fit_ = cockpit_;
}

// Everything is seen as before, or, if the player has gone nearer, what is in the middle stays there.
void EditorTab::keep_view(const Status& now) {
    const std::shared_ptr<const Sheet> old = std::exchange(sheet_, now.sheet);
    if (!old || !fitted_) return;
    if (cockpit_.x == fit_.x && cockpit_.y == fit_.y && cockpit_.zoom == fit_.zoom) return void(fitted_ = false);
    const float x = cockpit_.x + width_ / cockpit_.zoom / 2, y = cockpit_.y + height_ / cockpit_.zoom / 2;
    float nearest = 1e9f, dx = 0, dy = 0;
    for (const Control& c : old->controls) {
        const Control* same = sheet_->find(c.id);
        if (const float gap = std::hypot(c.place.mid_x - x, c.place.mid_y - y); same && gap < nearest) nearest = gap, dx = same->place.mid_x - c.place.mid_x, dy = same->place.mid_y - c.place.mid_y;
    }
    cockpit_.x += dx, cockpit_.y += dy;
}

// ---- carrying

void EditorTab::carry(Ui& ui, const Model& model, const std::string& id, const std::string& name) {
    ui.carried([this, model, id, name](Ui::Carry how, float x, float y) {
        if (how == Ui::Carry::Move) return void(carried_ = Carried{model, id, name, x, y});
        carried_.reset();
        const Rect& r = drawing_;
        if (how == Ui::Carry::Cancel || !sheet_ || x < r.x || y < r.y || x > r.x + r.w || y > r.y + r.h) return;
        const Drop drop = drop_at(*sheet_, model, id, cockpit_.x + (x - r.x) / cockpit_.zoom, cockpit_.y + (y - r.y) / cockpit_.zoom);
        if (drop.to == Drop::To::Nowhere) return;
        if (id.empty()) send_([type = model.type, drop](Engine& e) { e.editor().add_new(type, &drop); });
        else send_([id, drop](Engine& e) { e.editor().move_to(id, drop); });
    });
}

void EditorTab::draw_carried(Ui& ui, Rect r, const Sheet& sheet) {
    const Carried& c = *carried_;
    std::string note;
    if (c.x >= r.x && c.y >= r.y && c.x <= r.x + r.w && c.y <= r.y + r.h) {
        const Drop drop = drop_at(sheet, c.model, c.id, cockpit_.x + (c.x - drawing_.x) / cockpit_.zoom, cockpit_.y + (c.y - drawing_.y) / cockpit_.zoom);
        const bool good = drop.to != Drop::To::Nowhere;
        const Vec3 color = good ? ui.accent : Vec3{0.90f, 0.30f, 0.28f};
        if (drop.shown.w > 0) {
            ui.begin_area(drawing_, cockpit_, true);
            ui.shade({drop.shown.x, drop.shown.y, drop.shown.w, drop.shown.h}, 8, color, 0.45f);
            ui.end_area();
        }
        const Control* own = sheet.find(c.id);
        if (!good) note = own && own->on.empty() ? tr("Put it on a panel; what stands alone is moved in the headset") : tr("There is no place for it here");
        else if (!drop.swap.empty()) note = tr("They change places");
        else if (drop.to == Drop::To::Edge) note = tr("Joined to this edge");
        else if (drop.to == Drop::To::Air) note = tr("On its own");
    }
    const std::string s = c.name + (note.empty() ? "" : "  ·  " + note);
    const float w = std::min(ui.button_width(s), r.w);
    const Rect label{std::clamp(c.x + 14, r.x, r.x + r.w + kProperties + kGap - w), std::min(c.y + 16, r.y + r.h - 30), w, 28};
    ui.shade(label, 6, kThing, 1);
    ui.outline_of(label, 6);
    ui.text({label.x + 12, label.y, label.w - 16, label.h}, s);
}

// Shown while no control is chosen.
void EditorTab::draw_catalogue(Ui& ui, Rect r, const Sheet& sheet) {
    ui.card(r, tr("Add a control"));
    const Rect inside{r.x + 16, r.y + 42, r.w - 26, r.h - 54};
    ui.begin_area(inside, catalogue_, false);
    const float w = inside.w - 12, half = (w - 8) / 2;
    ui.text({0, 0, w, 56}, tr("Drag it onto the drawing: into a cell of a panel, to an edge or beside everything. A click puts it at its usual place."), Font::Small, Ui::kDim, Align::Left, true);
    float y = 56;
    for (const ModelGroup& shelf : sheet.catalogue) {
        if (shelf.models.empty()) continue;
        ui.text({0, y + 4, w, 24}, shelf.name, Font::Strong, ui.accent);
        y += 32;
        for (size_t i = 0; i < shelf.models.size(); ++i) {
            const Model& m = shelf.models[i];
            const Rect tile{i % 2 ? half + 8 : 0, y, half, 42};
            ui.box("new." + m.type, tile, 6, kThing, kEdge, [this, type = m.type] { send_([type](Engine& e) { e.editor().add_new(type, nullptr); }); });
            carry(ui, m, "", m.name);
            std::string more = m.variant;
            if (m.on_panels && !m.joins && m.cells.columns * m.cells.rows > 1) more += (more.empty() ? "" : "  ") + std::to_string(m.cells.columns) + "×" + std::to_string(m.cells.rows);
            ui.text({tile.x + 10, tile.y + (more.empty() ? 0 : 3), half - 16, more.empty() ? tile.h : 20}, m.name);
            if (!more.empty()) ui.text({tile.x + 10, tile.y + 21, half - 16, 17}, more, Font::Small, Ui::kDim);
            if (i % 2 || i + 1 == shelf.models.size()) y += 48;
        }
        y += 6;
    }
    ui.end_area(y);
}

void EditorTab::draw_cockpit(Ui& ui, Rect r, const Sheet& sheet) {
    ui.box("", r, 10, kGround, kEdge, nullptr);
    ui.ground(r, [this] { choose(""); });
    drawing_ = {r.x + 1, r.y + 1, r.w - 2, r.h - 2};
    ui.begin_area(drawing_, cockpit_, true);
    for (const Control& c : sheet.controls) draw_control(ui, c, sheet);
    ui.end_area();
    const std::string all = tr("Show all");
    const float w = ui.button_width(all);
    ui.button("fit", {r.x + r.w - w - 10, r.y + r.h - 40, w, 30}, all, [this] { fitted_ = false; });
    if (const std::string add = tr("Add a control"); sheet.find(selected_)) ui.button("add", {r.x + 10, r.y + r.h - 40, ui.button_width(add), 30}, add, [this] { choose(""); });
    if (sheet.controls.empty()) ui.text(r, tr("Drag the first control here"), Font::Body, Ui::kDim, Align::Center);
}

namespace {
// What has no room on the drawing: several bindings of one action, those that depend on something, sequences of keys.
std::vector<std::pair<std::string, std::string>> in_full(const Sheet& sheet) {
    std::vector<std::pair<std::string, std::string>> all;
    for (const Sheet::Control& c : sheet.controls)
        for (const Sheet::Line& l : c.lines) {
            if (l.bound.empty() || (l.bound.size() == 1 && l.bound[0].when.empty() && l.bound[0].target.find(',') == std::string::npos)) continue;
            std::string what;
            for (const Sheet::Bound& b : l.bound) what += (what.empty() ? "" : "\n") + (b.when.empty() ? "" : b.when_name + " → ") + b.shown;
            all.emplace_back((c.label.empty() ? c.name : c.label) + ", " + l.name, what);
        }
    return all;
}
}  // namespace

bool EditorTab::save_picture(Ui& ui, const std::filesystem::path& file, const std::string& title) {
    if (!has_picture()) return false;
    constexpr float kMargin = 30, kTitle = 60, kLargest = 8000;
    const Sheet& sheet = *sheet_;
    const float zoom = std::min({1.25f, kLargest / sheet.width, kLargest / sheet.height});
    const int width = static_cast<int>(std::max(sheet.width * zoom, 500.0f) + 2 * kMargin);
    // The list goes under the drawing, in columns: each entry into the shortest one.
    constexpr float kColumn = 440, kRow = 18;
    struct Entry { std::string title, text; float x, y, h; };
    std::vector<Entry> list;
    const float drawn = kMargin + kTitle + sheet.height * zoom + 20;
    std::vector<float> ends(static_cast<size_t>(std::max(1.0f, (static_cast<float>(width) - 2 * kMargin) / kColumn)), drawn + 40);
    for (const auto& [name, what] : in_full(sheet)) {
        const auto shortest = std::min_element(ends.begin(), ends.end());
        const float h = kRow * static_cast<float>(std::count(what.begin(), what.end(), '\n') + 1);
        list.push_back({name, what, kMargin + kColumn * static_cast<float>(shortest - ends.begin()), *shortest, h});
        *shortest += 22 + h + 12;
    }
    const int height = static_cast<int>((list.empty() ? drawn : *std::max_element(ends.begin(), ends.end())) + kMargin);
    const Ui::View seen = std::exchange(cockpit_, {0, 0, zoom});
    const std::string chosen = std::exchange(selected_, "");
    const bool ok = ui.picture(file, width, height, [&] {
        const float w = static_cast<float>(width) - 2 * kMargin;
        ui.text({kMargin, kMargin / 2, w - 120, kTitle}, title, Font::Title);
        ui.text({kMargin, kMargin / 2, w, kTitle}, "AnyCockpit", Font::Body, Ui::kDim, Align::Right);
        ui.begin_area({kMargin, kMargin + kTitle, w + 2, sheet.height * zoom + 2}, cockpit_, true);
        for (const Control& c : sheet.controls) draw_control(ui, c, sheet);
        ui.end_area();
        if (!list.empty()) ui.text({kMargin, drawn, w, 30}, tr("Several bindings in one place"), Font::Strong, ui.accent);
        for (const Entry& e : list) {
            ui.text({e.x, e.y, kColumn - 20, 22}, e.title, Font::Strong);
            float y = e.y + 22;
            for (size_t from = 0; from <= e.text.size(); y += kRow) {
                const size_t to = std::min(e.text.find('\n', from), e.text.size());
                ui.text({e.x, y, kColumn - 20, kRow}, e.text.substr(from, to - from), Font::Small, Ui::kDim);
                from = to + 1;
            }
        }
    });
    cockpit_ = seen, selected_ = chosen;
    return ok;
}

void EditorTab::draw_control(Ui& ui, const Control& c, const Sheet& sheet) {
    const Figure& f = c.place;
    const bool chosen = c.id == selected_, distant = cockpit_.zoom < kReadable;
    const Rect r{f.x, f.y, f.w, f.h};
    ui.box("c." + c.id, r, f.board ? 14.0f : 8.0f, f.board ? kPanel : kThing, chosen ? ui.accent : kEdge, [this, id = c.id] { choose(id); });
    if (movable(sheet, c)) carry(ui, c.model, c.id, c.label.empty() ? c.name : c.label);
    if (chosen) ui.outline_of({r.x + 1, r.y + 1, r.w - 2, r.h - 2}, f.board ? 13.0f : 7.0f);
    if (c.grid && !c.grid->free) {  // its cells
        const float unit = kUnfoldedMetre * c.grid->scale, w = Grid::kCellX * unit, h = Grid::kCellZ * unit;
        for (int row = 0; row < c.grid->rows; ++row)
            for (int column = 0; column < c.grid->columns; ++column) {
                const Vec3 at = c.grid->cell({column, row});
                ui.shade({f.mid_x + at.x * unit - w / 2 + 2, f.mid_y + at.z * unit - h / 2 + 2, w - 4, h - 4}, 7, kGround, 0.6f);
            }
    }
    if (f.board) return ui.text({r.x + 14, r.y + 2, r.w - 28, kBoardTitle}, c.name, distant ? Font::Title : Font::Strong, Ui::kDim);
    const std::string name = c.label.empty() ? (c.on_panel ? c.kind : c.name) : c.label;
    if (distant) return ui.text({r.x + 5, r.y + 4, r.w - 10, r.h - 8}, name, longest_word(name) * 15.5f < r.w ? Font::Title : Font::Strong, std::nullopt, Align::Center, true);
    const bool card = !c.on_panel;
    ui.text({r.x + 6, r.y + 5, r.w - 12, 20}, name, card ? Font::Strong : Font::Small, std::nullopt, card ? Align::Left : Align::Center);
    std::vector<const Sheet::Line*> shown;
    for (const Sheet::Line& l : c.lines)
        if (!l.bound.empty()) shown.push_back(&l);
    float y = r.y + 28;
    for (size_t i = 0; i < shown.size() && y + kSheetLine <= r.y + r.h; ++i, y += kSheetLine) {
        const Rect line{r.x + 6, y, r.w - 12, kSheetLine};
        const bool more = i + 1 < shown.size() && y + 2 * kSheetLine > r.y + r.h;
        const std::string target = more ? "… +" + std::to_string(shown.size() - i) : targets(*shown[i]);
        if (card && !more) {
            ui.text({line.x, y, line.w * 0.6f, kSheetLine}, shown[i]->name, Font::Small, Ui::kDim);
            ui.text({line.x + line.w * 0.6f, y, line.w * 0.4f, kSheetLine}, target, Font::Small, ui.accent, Align::Right);
        } else {
            ui.text(line, r.w < 180 || shown.size() == 1 || more ? target : shown[i]->name + ": " + target, Font::Small, ui.accent, Align::Center);
        }
    }
}

// ---- the control

void EditorTab::draw_properties(Ui& ui, Rect r, const Sheet& sheet) {
    const Control* c = sheet.find(selected_);
    ui.card(r, c->name);
    const Rect inside{r.x + 16, r.y + 42, r.w - 26, r.h - 54};
    ui.begin_area(inside, properties_, false);
    const float w = inside.w - 12;
    float y = names(ui, *c, w, 0);
    y = settings(ui, *c, w, y);
    y = bindings(ui, *c, sheet, w, y);
    y = response(ui, *c, w, y);
    const float half = (w - 8) / 2;
    ui.button("copy", {0, y + 12, half, kField + 2}, tr("Copy"), [this, id = c->id] { send_([id](Engine& e) { e.editor().copy(id); }); });
    ui.button("erase", {half + 8, y + 12, half, kField + 2}, tr("Delete"), [this, &ui, id = c->id] {
        if (const Control* now = sheet_ ? sheet_->find(id) : nullptr) erase(ui, *now);
    });
    ui.end_area(y + 52);
}

float EditorTab::names(Ui& ui, const Control& c, float w, float y) {
    const auto field = [&](const std::string& title, int mark, const std::string& now) {
        ui.text({0, y, kName, kField}, title);
        ui.field("name." + c.id + "." + std::to_string(mark), {kName, y, w - kName, kField}, now, longest_name(behavior(c.behavior), mark),
                 [this, id = c.id, mark](const std::string& s, bool first) { send_([id, mark, s, first](Engine& e) { e.editor().name_control(id, mark, s, first); }); });
        y += kLine;
    };
    field(c.params.contains("inscription") ? tr("Inscription") : tr("Name"), 0, c.label);
    const auto marks = c.params.value("marks", std::vector<std::string>{});
    for (int i = 1; i <= c.marks; ++i) field(tr("Mark {}", std::to_string(i)), i, i <= static_cast<int>(marks.size()) ? marks[static_cast<size_t>(i) - 1] : "");
    return y;
}

float EditorTab::settings(Ui& ui, const Control& c, float w, float y) {
    const float at = kName, wide = w - kName;
    const auto choice = [&](const std::string& id, const std::string& title, const std::string& shown, std::vector<Ui::Option> options) {
        ui.text({0, y, kName - 6, kField}, title);
        ui.choice(id, {at, y, wide, kField}, shown, std::move(options));
        y += kLine;
    };
    if (!c.models.empty()) {
        std::string shown;
        std::vector<Ui::Option> options;
        for (const auto& [type, name] : c.models) {
            if (type == c.type) shown = name;
            options.push_back({name, [this, id = c.id, type = type] { send_([id, type](Engine& e) { e.editor().set_model(id, type); }); }, type == c.type});
        }
        choice("model", tr("Model"), shown, std::move(options));
    }
    const auto cover = [this, id = c.id](const std::string& to) { return [this, id, to] { send_([id, to](Engine& e) { e.editor().set_cover(id, to); }); }; };
    const std::string otherwise = c.on_panel ? tr("As the panel") : tr("As all");
    std::string look = c.cover.empty() ? otherwise : c.cover == kHologram ? tr("Hologram") : c.cover;
    std::vector<Ui::Option> looks{{otherwise, cover(""), c.cover.empty()}, {tr("Hologram"), cover(kHologram), c.cover == kHologram}};
    for (const Material& m : materials_) {
        if (m.id == c.cover) look = tr(m.name);
        looks.push_back({tr(m.name), cover(m.id), m.id == c.cover});
    }
    choice("cover", tr("Material"), look, std::move(looks));

    for (const Setting& s : settings_of(behavior(c.behavior), c.params, c.follows)) {
        const std::string id = "set." + s.key;
        if (s.choices.empty()) {
            const float value = c.params.value(s.key, s.low);
            const auto step = [&](int by) { return [this, id = c.id, key = s.key, by] { send_([id, key, by](Engine& e) { e.editor().step_setting(id, key, by); }); }; };
            ui.text({0, y, w - 142, kField}, tr(s.name));
            ui.button(id + "-", {w - 136, y, 36, kField}, "−", value > s.low + 1e-4f ? Ui::Action(step(-1)) : nullptr);
            ui.text({w - 98, y, 60, kField}, number(value), Font::Body, std::nullopt, Align::Center);
            ui.button(id + "+", {w - 36, y, 36, kField}, "+", value < s.high - 1e-4f ? Ui::Action(step(1)) : nullptr);
            y += kLine;
            continue;
        }
        const nlohmann::json now = c.params.contains(s.key) ? c.params[s.key] : s.choices.front().second;
        std::string shown;
        std::vector<Ui::Option> options;
        for (const auto& [name, value] : s.choices) {
            if (value == now) shown = tr(name);
            options.push_back({tr(name), [this, id = c.id, key = s.key, value = value] { send_([id, key, value](Engine& e) { e.editor().set_setting(id, key, value); }); }, value == now});
        }
        choice(id, tr(s.name), shown, std::move(options));
    }
    return y;
}

float EditorTab::response(Ui& ui, const Control& c, float w, float y) {
    if (c.tunables.empty()) return y;
    ui.text({0, y + 6, w, 24}, tr("Sensitivity"), Font::Strong, ui.accent);
    y += 36;
    auto now = std::find_if(c.tunables.begin(), c.tunables.end(), [&](const auto& t) { return t.first.key == axis_; });
    if (now == c.tunables.end()) now = c.tunables.begin();
    const Tunable& t = now->first;
    std::vector<Ui::Option> axes;
    for (const auto& [one, name] : c.tunables) axes.push_back({name, [this, key = one.key] { axis_ = key; }, one.key == t.key});
    ui.choice("axis", {0, y, w - 116, kField}, now->second, std::move(axes));
    ui.button("reset", {w - 106, y, 106, kField}, tr("Reset"), [this, id = c.id, key = t.key] { send_([id, key](Engine& e) { e.editor().reset_response(id, key); }); });
    y += kLine;
    constexpr float kGraph = 130;
    ui.graph({(w - kGraph) / 2, y, kGraph, kGraph}, [&](float x) { return t.output(x); });
    y += kGraph + 8;
    struct Row { std::string name; const char* field; float value, low, high; };
    const Response& r = t.response;
    for (const Row& row : {Row{tr("Dead zone"), "deadzone", r.deadzone, 0, 0.4f}, {tr("Softness"), "curve", r.curve, 0.5f, 3}, {tr("Gain"), "gain", r.gain, 0.5f, 2}, {tr("Game threshold"), "out_min", r.out_min, 0, 0.4f}}) {
        ui.text({0, y, kName - 14, kField}, row.name);
        ui.slider(std::string("response.") + row.field, {kName - 10, y, w - kName - 44, kField}, row.value - row.low, row.high - row.low,
                  [this, id = c.id, key = t.key, field = std::string(row.field), low = row.low](float v, bool first) {
                      send_([=](Engine& e) { e.editor().set_response(id, key, field, v + low, first); });
                  });
        ui.text({w - 50, y, 50, kField}, row.field == std::string("curve") ? number(row.value) : percent(row.value), Font::Body, Ui::kDim, Align::Right);
        y += kLine;
    }
    return y;
}

// ---- its bindings

void EditorTab::bind(const std::string& channel, const std::string& when, const std::string& target) {
    send_([=](Engine& e) { e.editor().bind(channel, when, target); });
}

float EditorTab::bindings(Ui& ui, const Control& c, const Sheet& sheet, float w, float y) {
    if (c.keyboard || c.lines.empty()) return y;
    ui.text({0, y + 6, w, 24}, tr("Bindings"), Font::Strong, ui.accent);
    y += 36;
    for (const Sheet::Line& line : c.lines) {
        if (line.bound.empty()) y = binding(ui, line, nullptr, sheet, w, y);
        std::string last = "-";
        for (const Sheet::Bound& b : line.bound) {
            if (b.when == last) continue;  // of two targets under one condition: changed together, see Editor::bind()
            last = b.when;
            y = binding(ui, line, &b, sheet, w, y);
        }
    }
    return y;
}

float EditorTab::binding(Ui& ui, const Sheet::Line& line, const Sheet::Bound* b, const Sheet& sheet, float w, float y) {
    const std::string when = b ? b->when : "", key = line.channel + "|" + when, target = b ? b->target : "";
    const bool open = opened_ == key;
    std::string shown;
    for (const Sheet::Bound& one : line.bound)
        if (one.when == when) shown += (shown.empty() ? "" : ", ") + one.shown;
    if (!when.empty()) ui.text({0, y, w, 18}, line.name + ", " + tr("When {}", b->when_name), Font::Small, Ui::kDim), y += 18;
    else ui.text({0, y, kName - 6, kField}, line.name);
    ui.button("bind." + key, {kName, y, w - kName, kField}, b ? shown : tr("not bound"), [this, key, open] { opened_ = open ? "" : key; listening_ = false; }, false, Font::Body);
    if (open) ui.outline_of({kName, y, w - kName, kField}, 6);
    y += kLine;
    if (!open) return y;

    std::map<std::string, std::string> users;  // of the targets
    for (const Control& c : sheet.controls)
        for (const Sheet::Line& l : c.lines)
            for (const Sheet::Bound& one : l.bound) users.emplace(one.target, l.channel == line.channel ? "" : (c.label.empty() ? c.name : c.label));
    const float half = (w - 8) / 2;
    const auto choice = [&](const std::string& id, float x, float wide, const std::string& title, const std::vector<std::pair<std::string, std::string>>& all) {
        std::vector<Ui::Option> options;
        for (const auto& [to, name] : all) {
            const auto user = users.find(to);
            options.push_back({user == users.end() || user->second.empty() ? name : name + "  (" + user->second + ")", [this, channel = line.channel, when, to = to] { bind(channel, when, to); }, to == target});
        }
        ui.choice(id, {x, y, wide, kField}, title, std::move(options));
    };
    const bool hearing = listening_ && ui.keys;
    ui.button("listen", {0, y, w, kField}, hearing ? tr("Press the key now, Esc: none") : tr("Press a key"), [this, &ui, channel = line.channel, when] { listen(ui, channel, when); }, true);
    y += kLine;
    std::vector<std::pair<std::string, std::string>> all;
    for (int device = 1; device <= 2; ++device)
        for (const std::string& axis : kVJoyAxes) all.emplace_back("vjoy:" + std::to_string(device) + ":axis:" + axis, "vJoy " + std::to_string(device) + ": " + axis);
    choice("to.axis", 0, half, tr("Joystick axis"), all);
    all.clear();
    for (int device = 1; device <= 2; ++device)
        for (int n = 1; n <= 128; ++n) all.emplace_back("vjoy:" + std::to_string(device) + ":button:" + std::to_string(n), "vJoy " + std::to_string(device) + ": " + std::to_string(n));
    choice("to.button", half + 8, half, tr("Joystick button"), all);
    y += kLine;
    all.clear();
    for (const std::string& a : kXboxAxes) all.emplace_back("xbox:1:axis:" + a, tr("axis {}", a));
    for (const std::string& n : kXboxButtons) all.emplace_back("xbox:1:button:" + n, n);
    choice("to.xbox", 0, half, tr("Xbox gamepad"), all);
    all.clear();
    for (const std::string& k : kKeyNames) all.emplace_back("key:" + k, k);
    choice("to.key", half + 8, half, tr("Key"), all);
    y += kLine;
    ui.button("invert", {0, y, half, kField}, b && b->invert ? tr("Inverted: yes") : tr("Inverted: no"), b ? Ui::Action([this, channel = line.channel, when] { send_([=](Engine& e) { e.editor().invert(channel, when); }); }) : nullptr);
    ui.button("unbind", {half + 8, y, half, kField}, tr("Remove the binding"), b ? Ui::Action([this, channel = line.channel, when] { bind(channel, when, ""); }) : nullptr);
    return y + kLine + 8;
}

// A key by itself or with Ctrl, Shift and Alt; one of these alone counts when it is let go.
void EditorTab::listen(Ui& ui, const std::string& channel, const std::string& when) {
    listening_ = true;
    ui.keys = [this, &ui, channel, when](UINT message, WPARAM wp, LPARAM lp) {
        const bool down = message == WM_KEYDOWN || message == WM_SYSKEYDOWN, up = message == WM_KEYUP || message == WM_SYSKEYUP;
        const bool modifier = wp == VK_CONTROL || wp == VK_SHIFT || wp == VK_MENU;
        if (modifier ? !up : !down) return true;
        std::string chord;
        if (wp != VK_ESCAPE) {
            Key key{static_cast<unsigned short>(lp >> 16 & 0xFF), (lp >> 24 & 1) != 0};
            std::string name = key_name(key, kKeyNames);
            if (name.empty()) key.extended = !key.extended, name = key_name(key, kKeyNames);  // Windows is not quite consistent here
            if (name.empty()) return true;  // none that can be sent
            if (!modifier)
                for (const auto& [code, prefix] : {std::pair{VK_CONTROL, "Ctrl+"}, {VK_SHIFT, "Shift+"}, {VK_MENU, "Alt+"}})
                    if (GetKeyState(code) < 0) chord += prefix;
            chord += name;
        }
        listening_ = false;
        if (!chord.empty()) bind(channel, when, "key:" + chord);
        ui.keys = nullptr;  // the last: it is this very function
        return true;
    };
}

}  // namespace anycockpit

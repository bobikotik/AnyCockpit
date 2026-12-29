// What the tab "Editor" of the window does to the profile.
#include "editor/editor.h"

#include <algorithm>
#include <cmath>

#include "controls/control.h"
#include "editor/changes.h"

namespace anycockpit {

std::shared_ptr<const Sheet> Editor::sheet() const { return make_sheet(profile_, cockpit_); }

void Editor::select(const std::string& control) { cockpit_.select(index_of(profile_, control)); }

void Editor::name_control(const std::string& control, int mark, const std::string& text, bool undoable) {
    if (const int n = index_of(profile_, control); n >= 0) change([&](Profile& p) { put_name(p.controls[n], mark, text); }, undoable);
}

void Editor::set_setting(const std::string& control, const std::string& key, const nlohmann::json& value) {
    if (const int n = index_of(profile_, control); n >= 0) change([&](Profile& p) { put_setting(p, n, key, value, cockpit_.types()); });
}

void Editor::step_setting(const std::string& control, const std::string& key, int by) {
    const Placement* c = find_control(profile_, control);
    if (!c) return;
    const ControlType& type = cockpit_.types().at(c->type);
    const auto& all = behavior(type.behavior).settings;
    const auto s = std::find_if(all.begin(), all.end(), [&](const Setting& one) { return one.key == key && one.choices.empty(); });
    if (s != all.end()) set_setting(control, key, stepped(*s, all_params(type, c->params).value(key, s->low), static_cast<float>(by)));
}

void Editor::set_model(const std::string& control, const std::string& type) {
    if (const int n = index_of(profile_, control); n >= 0) change([&](Profile& p) { put_model(p.controls[n], type, cockpit_.types()); });
}

void Editor::bind(const std::string& channel, const std::string& when, const std::string& target) {
    if (names().owner(channel)) change([&](Profile& p) { anycockpit::set_target(p, channel, when, target); });
}

void Editor::invert(const std::string& channel, const std::string& when) {
    change([&](Profile& p) {
        for (Binding& b : p.bindings)
            if (b.channel == channel && b.when == when) b.invert = !b.invert;
    });
}

void Editor::set_cover(const std::string& control, const std::string& cover) {
    if (const int n = index_of(profile_, control); n >= 0) change([&](Profile& p) {
        const Cover now = look_of(p.controls[n], p).cover;
        std::optional<Cover>& own = p.controls[n].cover;
        if (cover.empty()) return own.reset();
        own = now;
        if (cover == kHologram) own->style = Style::Hologram;
        else own->use_material(cover);
    });
}

void Editor::set_response(const std::string& control, const std::string& axis, const std::string& field, float value, bool undoable) {
    if (const int n = index_of(profile_, control); n >= 0) change([&](Profile& p) { p.controls[n].params["response"][axis][field] = std::round(value * 100.0) / 100; }, undoable);
}

void Editor::reset_response(const std::string& control, const std::string& axis) {
    if (const int n = index_of(profile_, control); n >= 0) change([&](Profile& p) {
        if (p.controls[n].params.contains("response")) p.controls[n].params["response"].erase(axis);
    });
}

void Editor::add_new(const std::string& type, const Drop* drop) {
    const size_t before = profile_.controls.size();
    change([&](Profile& p) {
        add_bound(p, type, "");
        if (drop) put(p, std::string(p.controls.back().id), *drop, cockpit_.types());
    });
    if (profile_.controls.size() > before) cockpit_.select(static_cast<int>(before));
}

void Editor::move_to(const std::string& control, const Drop& drop) {
    if (index_of(profile_, control) >= 0) change([&](Profile& p) { put(p, control, drop, cockpit_.types()); });
}

void Editor::copy(const std::string& control) {
    select(control);
    copy_control();
}

void Editor::erase(const std::string& control) {
    select(control);
    remove_control();
}

void Editor::undo() {
    if (undo_.empty()) return;
    Profile last = std::move(undo_.back());
    undo_.pop_back();
    typing_ = false;
    change([&](Profile& p) { p = last; }, false);
}

}  // namespace anycockpit

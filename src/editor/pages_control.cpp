// The tab "Control": one control, its properties and response.
#include "editor/editor.h"

#include <algorithm>
#include <cmath>

#include "core/grid.h"
#include "core/language.h"
#include "editor/assign.h"
#include "editor/changes.h"
#include "editor/layout.h"

namespace anycockpit {

void Editor::control_page() {
    if (!selected()) {
        header(tr("Choose a control"));
        return controls_list();
    }
    const Placement p = *selected();
    const int n = cockpit_.selected();
    header(display_name(p), Page::Controls);
    const bool panel = is_grid(cockpit_.types().at(p.type));
    if (panel) menu_.button(2, 0, 6, tr("Add to the panel"), [this, id = p.id] { go(Page::Add); filling_ = id; });
    else menu_.button(2, 0, 6, tr("Bindings"), [this] { go(Page::Bindings); });
    menu_.button(2, 6, 12, tr("Properties"), behavior(cockpit_.types().at(p.type).behavior).settings.empty() ? nullptr : Menu::Action([this] { go(Page::Settings); }));
    menu_.button(7, 0, 6, panel ? tr("Copy with its buttons") : tr("Copy"), [this] { copy_control(); });
    menu_.button(7, 6, 12, tr("Delete"), [this] { remove_control(); });
    const bool editing = cockpit_.editing();
    menu_.button(8, 0, 12, editing ? tr("Arranging is on: the grip moves controls") : tr("Arrange controls"), [this, editing] { cockpit_.set_editing(!editing); }, editing);
    if (!cockpit_.instances()[n].control->tunables().empty())
        menu_.button(3, 0, 12, tr("Sensitivity and dead zones"), [this] {
            go(Page::Curves);
            cockpit_.set_editing(false);  // to try it
        });
    if (!p.panel.empty()) {  // its place is given by the panel
        menu_.button(4, 0, 6, tr("Whole panel"), [this, id = p.panel] {
            for (size_t k = 0; k < profile_.controls.size(); ++k)
                if (profile_.controls[k].id == id) cockpit_.select(static_cast<int>(k));
        });
        menu_.button(4, 6, 12, tr("Take off the panel"), [this, n] {
            change([n](Profile& q) {
                q.controls[n].panel.clear();
                q.controls[n].pose = q.controls[n].pose * translation({0, 0.06f, 0});
            });
        });
        return;
    }
    menu_.button(4, 0, 6, tr("Set level"), [this, n] {
        change([n](Profile& q) { q.controls[n].pose = with_angles(q.controls[n].pose.p, {angles(q.controls[n].pose).yaw, 0, 0}); });
    });
    menu_.button(4, 6, 12, tr("Turn to me"), [this, n] {
        change([n](Profile& q) {
            const Pose& at = q.controls[n].pose;
            q.controls[n].pose = with_angles(at.p, {std::round(std::atan2(-at.p.x, -at.p.z) * kDegreesPerRadian / 5) * 5, angles(at).pitch, 0});
        });
    });
    const auto nudge = [&](int row, const std::string& name, int axis) {
        const auto move = [this, n, axis](float by) {
            change([&](Profile& q) {
                Pose& pose = q.controls[n].pose;
                Angles a = angles(pose);
                (axis == 0 ? a.pitch : pose.p.y) += axis == 0 ? by * 5 : by * 0.01f;
                pose = with_angles(pose.p, a);
            });
        };
        const std::string value = axis == 0 ? number(std::round(angles(p.pose).pitch)) + "°" : tr("{} cm", number(std::round(p.pose.p.y * 100)));
        add_stepper(menu_, row, name, value, [move] { move(-1); }, [move] { move(1); });
    };
    nudge(5, tr("Tilt towards me"), 0);
    nudge(6, tr("Height from the eyes"), 1);
}

void Editor::settings_page() {
    const Placement p = *selected();
    const int n = cockpit_.selected();
    const ControlType& type = cockpit_.types().at(p.type);
    header(tr("{}: properties", display_name(p)), Page::Control);
    nlohmann::json params = type.params;
    params.merge_patch(p.params);
    const auto set = [this, n](const std::string& key, const nlohmann::json& value) {
        change([&](Profile& q) {
            q.controls[n].params[key] = value;
            if (key == "mode") q.controls[n].params.erase("initial");  // another mode rests elsewhere
        });
    };
    int row = kFirstRow;
    if (const auto models = models_of(p.type, cockpit_.types()); models.size() > 1) {
        std::vector<Entry> entries;
        for (const std::string& id : models)
            entries.push_back({tr(cockpit_.types().at(id).name), [this, n, id] { change([&](Profile& q) { q.controls[n].type = id; }); }, id == p.type});
        const int rows = static_cast<int>(models.size() + 1) / 2;
        add_list(menu_, entries, 2, row, rows);
        row += rows;
    }
    for (const Setting& s : behavior(type.behavior).settings) {
        if (!s.needs_key.empty() && params.value(s.needs_key, "") != s.needs_value) continue;
        if (s.choices.empty()) {
            const float value = params.value(s.key, s.low);
            const auto to = [set, s, value](float by) {
                const float v = std::clamp(value + by * s.step, s.low, s.high);
                set(s.key, std::round(v * 1000.0) / 1000.0);
            };
            add_stepper(menu_, row++, tr(s.name), number(value), [to] { to(-1); }, [to] { to(1); });
            continue;
        }
        menu_.text(row, 0, 4, tr(s.name));
        const float width = 8.0f / static_cast<float>(s.choices.size());
        const nlohmann::json now = params.contains(s.key) ? params[s.key] : s.choices.front().second;
        for (size_t i = 0; i < s.choices.size(); ++i) {
            const auto& [name, value] = s.choices[i];
            const float x = 4 + width * static_cast<float>(i);
            menu_.button(row, x, x + width, tr(name), [set, key = s.key, v = value] { set(key, v); }, now == value);
        }
        ++row;
    }
}

void Editor::curves_page() {
    const Placement p = *selected();
    const int n = cockpit_.selected();
    header(tr("{}: response", display_name(p)), Page::Control);
    const auto all = cockpit_.instances()[n].control->tunables();
    if (all.empty()) return go(Page::Control);
    auto now = std::find_if(all.begin(), all.end(), [&](const Tunable& t) { return t.key == tuned_; });
    if (now == all.end()) now = all.begin();
    const std::string key = tuned_ = now->key;
    const Response r = now->response;

    const float width = 12.0f / static_cast<float>(all.size());
    for (size_t i = 0; i < all.size(); ++i) {
        const float x = width * static_cast<float>(i);
        menu_.button(2, x, x + width, all[i].key == "mini" ? tr("Thumbstick") : channel_name("." + all[i].key), [this, k = all[i].key] { tuned_ = k; }, all[i].key == key);
    }
    constexpr float kLeft = 7.2f;
    const auto row = [&](int at, const std::string& name, const char* field, float value, float low, float high, float step) {
        const auto by = [this, n, key, field, value, low, high, step](float direction) {
            return [=, this] {
                const double v = std::clamp(value + direction * step, low, high);
                change([&](Profile& q) { q.controls[n].params["response"][key][field] = std::round(v * 100) / 100; });
            };
        };
        const bool percent = field != std::string("curve");
        add_stepper(menu_, at, name, percent ? number(std::round(value * 100)) + "%" : number(value), by(-1), by(1), kLeft);
    };
    row(3, tr("Dead zone"), "deadzone", r.deadzone, 0, 0.4f, 0.02f);
    row(4, tr("Softness"), "curve", r.curve, 0.5f, 3, 0.25f);
    row(5, tr("Gain"), "gain", r.gain, 0.5f, 2, 0.1f);
    row(6, tr("Game threshold"), "out_min", r.out_min, 0, 0.4f, 0.02f);
    menu_.button(7, 0, kLeft / 2, tr("Reset"), [this, n, key] {
        change([&](Profile& q) {
            if (q.controls[n].params.contains("response")) q.controls[n].params["response"].erase(key);
        });
    });
    menu_.button(7, kLeft / 2, kLeft, tr("To all axes"), all.size() < 2 ? nullptr : Menu::Action([this, n, r, all] {
        change([&](Profile& q) {
            const auto two = [](float v) { return std::round(v * 100.0) / 100; };
            for (const Tunable& t : all)
                if (t.key != "mini")
                    q.controls[n].params["response"][t.key] = {{"deadzone", two(r.deadzone)}, {"curve", two(r.curve)}, {"gain", two(r.gain)}, {"out_min", two(r.out_min)}};
        });
    }));
    menu_.text(8, 0, 12, tr("Take the control: the dot shows its response"));
    menu_.graph(3, kLeft + 0.2f, 12, [&now](float x) { return now->output(x); }, std::fabs(now->deflection));
}

}  // namespace anycockpit

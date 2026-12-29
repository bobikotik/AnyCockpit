// The tab "Control": one control, its properties and response.
#include "editor/editor.h"

#include <algorithm>
#include <cmath>
#include <set>

#include "controls/size.h"
#include "core/board.h"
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
    const bool follows = cockpit_.instances()[n].follows();
    const bool tuned = !follows && !cockpit_.instances()[n].control->tunables().empty();
    const bool board = panel && grid_of(p.params).free;  // no cells
    const auto screen = cockpit_.instances()[n].control->screen();
    const bool keys = screen && !cockpit_.instances()[n].control->pads().empty();  // besides the picture
    const float third = tuned || board || keys ? 4.0f : 6.0f;
    const auto window = [&](float from, float to) {
        menu_.button(2, from, to, tr("Window: {}", screen->source.empty() ? tr("choose") : screen_name(screen->source)), [this] { go(Page::Window); });
    };
    if (keys) window(8, 12);
    if (board) menu_.button(2, 8, 12, tr("Attach"), [this, n] {
        int taken = 0;
        change([&](Profile& q) { taken = gather(q, n, cockpit_.types()); });
        say(taken > 0 ? tr("Attached: {}", std::to_string(taken)) : tr("Nothing stands over it"));
    });
    if (board) menu_.button(2, 0, third, tr("Put on it"), [this, id = p.id] { go(Page::Add); filling_ = id; });
    else if (panel) menu_.button(2, 0, third, tr("Add to the panel"), [this, id = p.id] { go(Page::Add); filling_ = id; });
    else if (screen && !keys) window(0, third);
    else if (follows) menu_.button(2, 0, third, tr("Follows a real one"), [this] { go(Page::Follow); });
    else menu_.button(2, 0, third, tr("Bindings"), [this] { go(Page::Bindings); });
    if (tuned) {
        menu_.hint(2, 8, 12, tr("Dead zone, softness and gain of each axis"));
        menu_.button(2, 8, 12, tr("Sensitivity"), [this] {
            go(Page::Curves);
            cockpit_.set_editing(false);  // to try it
        });
    }
    if (!panel && !follows && !screen) menu_.hint(2, 0, third, tr("What each part of it sends to the game"));
    if (board) menu_.hint(2, 8, 12, tr("What stands over it moves with it from now on"));
    menu_.hint(2, third, 2 * third, tr("How it moves and what model it is"));
    menu_.button(2, third, 2 * third, tr("Properties"), behavior(cockpit_.types().at(p.type).behavior).settings.empty() ? nullptr : Menu::Action([this] { go(Page::Settings); }));
    menu_.button(7, 0, panel ? 5.0f : 4.0f, board ? tr("Copy with all on it") : panel ? tr("Copy with its buttons") : tr("Copy"), [this] { copy_control(); });
    menu_.button(7, panel ? 5.0f : 4.0f, 8, tr("Rename"), [this, p] {
        go(Page::Name);
        letters_of(typed_name());
    });
    menu_.button(7, 8, 12, tr("Delete"), [this, p] {
        const int heir = heir_of(p);
        if (heir < 0) return delete_control();
        ask(tr("Delete {}?", display_name(p)), {tr("You have added {}", display_name(profile_.controls[heir])), tr("It can take the axes and buttons"), tr("that the game already knows")},
            tr("Hand over, delete"), [this, heir] { remove_control(heir); }, Page::Control);
        question_.other = tr("Only delete"), question_.other_action = [this] { delete_control(); };
    });
    const bool editing = cockpit_.editing();
    menu_.button(8, 0, 12, editing ? tr("Arranging is on: the grip moves controls") : tr("Arrange controls"), [this, editing] { cockpit_.set_editing(!editing); }, editing);
    const bool size = p.panel.empty() || has_height(cockpit_.types().at(p.type).params);  // on a panel the size is that of the panel
    menu_.button(3, 0, size ? 8.0f : 12.0f, tr("Look: {}", look_name(p)), [this] { go(Page::Dress); });
    if (size) menu_.button(3, 8, 12, tr("Size"), [this] { go(Page::Size); });
    if (!p.panel.empty()) {  // its place is given by the panel
        menu_.button(4, 0, 6, tr("Open the panel"), [this, id = p.panel] {
            cockpit_.select(index_of(profile_, id));
        });
        menu_.hint(4, 6, 12, tr("It stands by itself then, a little above the panel"));
        menu_.button(4, 6, 12, tr("Take off the panel"), [this, n] {
            change([n](Profile& q) {
                q.controls[n].panel.clear();
                q.controls[n].pose = q.controls[n].pose * translation({0, 0.06f, 0});
            });
        });
        return;
    }
    if (!p.board.empty()) return on_board(p, n);
    const std::vector<int> others = panel ? joined_to(p.id) : std::vector<int>{};
    const float half = others.empty() ? 6.0f : 4.0f;
    if (!others.empty()) menu_.button(4, 8, 12, tr("Undock"), [this, others] { others.size() == 1 ? undock(others.front()) : go(Page::Undock); });
    menu_.hint(4, 0, half, tr("Upright again, without a tilt; it stays turned as it is"));
    menu_.button(4, 0, half, tr("Set level"), [this, n] {
        change([n](Profile& q) { q.controls[n].pose = with_angles(q.controls[n].pose.p, {angles(q.controls[n].pose).yaw, 0, 0}); });
    });
    menu_.hint(4, half, 2 * half, tr("Its front to your seat"));
    menu_.button(4, half, 2 * half, tr("Turn to me"), [this, n] {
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

std::vector<int> Editor::joined_to(const std::string& id) const {
    std::vector<int> all;
    std::vector<std::string> from{id};
    for (size_t k = 0; k < from.size() && k < profile_.controls.size(); ++k)
        for (size_t i = 0; i < profile_.controls.size(); ++i)
            if (const Placement& c = profile_.controls[i]; c.board == from[k] && hinged(c.mount)) all.push_back(static_cast<int>(i)), from.push_back(c.id);
    return all;
}

// With all that is on it or joined to it. It goes a little away, so that it is seen to be apart.
void Editor::undock(int n) {
    change([&](Profile& q) {
        Placement& c = q.controls[n];
        const bool joined = hinged(c.mount);
        const Pose turned = rotation({0, 1, 0}, -own_turn(c.mount));
        c.board.clear();
        c.mount = {};
        c.pose = c.pose * translation(joined ? turned.rotate({0, 0, -0.1f}) : Vec3{0, 0.08f, 0});
    });
}

void Editor::undock_page() {
    header(tr("What to undock"), Page::Control);
    std::vector<Entry> entries;
    for (const int n : joined_to(selected()->id)) {
        const Placement& c = profile_.controls[static_cast<size_t>(n)];
        const std::string label = c.params.value("label", "");
        entries.push_back({label.empty() ? display_name(c) : label, [this, n] { undock(n); go(Page::Control); }});
    }
    add_list(menu_, entries, 1, 2, 7);
}

// The part of the page about the place of what stands on a panel without a cell, or is joined to it.
void Editor::on_board(const Placement& p, int n) {
    const bool joined = p.mount.edge != Edge::None;
    menu_.button(4, 0, 4.5f, tr("What it is on"), [this, id = p.board] {
        cockpit_.select(index_of(profile_, id));
    });
    menu_.button(4, 4.5f, 8, hinged(p.mount) ? tr("Undock") : tr("Take off"), [this, n] { undock(n); });
    const auto put = [this, n](const Mount& mount) {
        return [this, n, mount] { change([&](Profile& q) { q.controls[n].mount = mount; }); };
    };
    if (joins(cockpit_.types().at(p.type))) {
        std::vector<std::pair<Edge, std::string>> edges{{Edge::Far, tr("Edge: far")}, {Edge::Right, tr("Edge: right")}, {Edge::Near, tr("Edge: near")}, {Edge::Left, tr("Edge: left")}};
        if (const int on = cockpit_.instances()[n].on; on >= 0 && cockpit_.instances()[on].board->free) edges.push_back({Edge::None, tr("In the middle")});
        for (size_t k = 0; k < edges.size(); ++k)
            if (edges[k].first == p.mount.edge) menu_.button(4, 8, 12, edges[k].second, put({edges[(k + 1) % edges.size()].first, 0, 0, 0, p.mount.angle, p.mount.own}));
    } else {
        Mount turned = p.mount;
        turned.turn = std::remainder(turned.turn + 45, 360.0f);
        menu_.button(4, 8, 12, tr("Turn by 45°"), put(turned));
    }
    const auto shift = [&](int row, const std::string& name, float Mount::* way) {
        const auto by = [&](float metres) {
            Mount to = p.mount;
            to.*way = std::round((to.*way + metres) * 100) / 100;
            return put(to);
        };
        add_stepper(menu_, row, name, tr("{} cm", number(std::round(p.mount.*way * 100))), by(-0.01f), by(0.01f));
    };
    shift(5, joined ? tr("Along the edge") : tr("To the right"), &Mount::x);
    if (!joined) shift(6, tr("Towards me"), &Mount::z);
    else add_turn(6, tr("Angle"), p, n, &Mount::angle, 5);
}

void Editor::add_turn(int row, const std::string& name, const Placement& p, int n, float Mount::* what, float step) {
    const auto by = [&](float degrees) {
        Mount to = p.mount;
        to.*what = what == &Mount::angle ? std::clamp(to.*what + degrees, -kMostAngle, kMostAngle) : std::remainder(to.*what + degrees, 360.0f);
        return [this, n, to] { change([&](Profile& q) { q.controls[n].mount = to; }); };
    };
    add_stepper(menu_, row, name, number(std::round(p.mount.*what)) + "°", by(-step), by(step));
}

void Editor::window_page() {
    header(tr("Which window to show"), Page::Control);
    const int n = cockpit_.selected();
    const WindowName now = cockpit_.instances()[n].control->screen()->source;
    std::vector<Entry> entries;
    const auto add = [&](const WindowName& w) {
        entries.push_back({screen_name(w), [this, n, w] { change([&](Profile& q) { q.controls[n].params["window"] = w; }); }, w == now});
    };
    if (!cockpit_.instances()[n].control->pads().empty()) entries.push_back({tr("No window"), [this, n] { change([&](Profile& q) { q.controls[n].params["window"] = ""; }); }, now.empty()});
    if (!now.empty() && std::find(windows_.begin(), windows_.end(), now) == windows_.end()) add(now);  // it is not open
    for (const WindowName& w : windows_) add(w);
    add_list(menu_, entries, 2, kFirstRow, kRows - 1);
    menu_.text(kFirstRow + kRows - 1, 0, 12, tr("Only to look at: a minimised window stands still"));
}

void Editor::delete_control() {
    const Placement p = *selected();
    const int others = dependents(profile_, p.id);
    if (others == 0) return remove_control();
    std::string who;
    for (const Placement& c : profile_.controls)
        if (c.id != p.id && std::any_of(profile_.bindings.begin(), profile_.bindings.end(), [&](const Binding& b) {
                return b.when.starts_with(p.id + ".") && b.channel.starts_with(c.id + ".");
            })) who += (who.empty() ? "" : ", ") + display_name(c);
    ask(tr("Delete {}?", display_name(p)), {tr("Actions that depend on it: {}", std::to_string(others)), who, tr("They will be deleted too")},
        tr("Delete"), [this] { remove_control(); }, Page::Control);
}

namespace {
void add_choices(Menu& menu, int row, const Setting& s, const nlohmann::json& now, const std::function<void(const nlohmann::json&)>& choose) {
    menu.text(row, 0, 4, tr(s.name));
    const float width = 8.0f / static_cast<float>(s.choices.size());
    for (size_t i = 0; i < s.choices.size(); ++i) {
        const auto& [name, value] = s.choices[i];
        const float x = 4 + width * static_cast<float>(i);
        menu.button(row, x, x + width, tr(name), [choose, v = value] { choose(v); }, now == value);
    }
}
}  // namespace

void Editor::settings_page() {
    const Placement p = *selected();
    const int n = cockpit_.selected();
    const ControlType& type = cockpit_.types().at(p.type);
    header(tr("{}: properties", display_name(p)), Page::Control);
    const nlohmann::json params = all_params(type, p.params);
    const auto set = [this, n](const std::string& key, const nlohmann::json& value) {
        change([&](Profile& q) {
            q.controls[n].params[key] = value;
            if (key == "layout" && value == "cells")  // what does not fit into cells stays where it is
                for (Placement& c : q.controls)
                    if (const ControlType& t = cockpit_.types().at(c.type); c.board == q.controls[n].id && !joins(t) && !behavior(t.behavior).on_panels) c.board.clear();
            if (key == "mode") q.controls[n].params.erase("initial");  // another mode rests elsewhere
        });
    };
    int row = kFirstRow;
    if (const auto models = models_of(p.type, cockpit_.types()); models.size() > 1) {
        std::vector<Entry> entries;
        for (const std::string& id : models) {
            const ControlType& t = cockpit_.types().at(id);
            entries.push_back({tr(t.variant.empty() ? t.name : t.variant), [this, n, id] { change([&](Profile& q) { put_model(q.controls[n], id, cockpit_.types()); }); }, id == p.type});
        }
        if (entries.size() == 2) {
            menu_.text(row, 0, 4, tr("Model"));
            for (size_t i = 0; i < 2; ++i) menu_.button(row, 4 + 4 * static_cast<float>(i), 8 + 4 * static_cast<float>(i), entries[i].text, entries[i].action, entries[i].active);
            ++row;
        } else {
            const int rows = static_cast<int>(models.size() + 1) / 2;
            add_list(menu_, entries, 2, row, rows);
            row += rows;
        }
    }
    static const std::set<std::string> by_hand{"lean", "centre_lock_deg", "returns", "ministick", "middle_zone"};  // say nothing of one that follows a real one
    const Behavior& b = behavior(type.behavior);
    for (const Setting& s : b.settings) {
        if (cockpit_.instances()[n].follows() && by_hand.count(s.key)) continue;
        if (!s.matters(params)) continue;
        if (!s.hint.empty()) menu_.hint(row, 0, 12, tr(s.hint));
        if (s.choices.empty()) {
            const float value = params.value(s.key, s.low);
            const auto to = [set, s, value](float by) {
                const float v = std::clamp(value + by * s.step, s.low, s.high);
                set(s.key, std::round(v * 1000.0) / 1000.0);
            };
            add_stepper(menu_, row++, tr(s.name), number(value), [to] { to(-1); }, [to] { to(1); });
            continue;
        }
        add_choices(menu_, row++, s, params.contains(s.key) ? params[s.key] : s.choices.front().second, [set, key = s.key](const nlohmann::json& v) { set(key, v); });
    }
    if (joins(type) && !p.board.empty() && p.mount.edge == Edge::None) {  // the page of the control has no room for them
        add_turn(row++, tr("Angle"), p, n, &Mount::angle, 5);
        add_turn(row++, tr("Turn"), p, n, &Mount::turn, 5);
    }
    if (!b.mark_settings.empty()) menu_.button(row, 0, 12, tr("Each position: place, trigger, lever"), [this] { go(Page::Marks); });
}

// The settings of one mark after the other.
void Editor::marks_page() {
    const Placement p = *selected();
    const int n = cockpit_.selected();
    const ControlType& type = cockpit_.types().at(p.type);
    header(tr("{}: positions", display_name(p)), Page::Settings);
    const nlohmann::json params = all_params(type, p.params);
    const Behavior& b = behavior(type.behavior);
    const int marks = b.marks ? b.marks(params) : 0;
    if (marks <= 0 || b.mark_settings.empty()) return go(Page::Settings);
    mark_ = std::clamp(mark_, 1, marks);
    const auto names = params.value("marks", std::vector<std::string>{});
    std::vector<Entry> entries;
    for (int i = 1; i <= marks; ++i) {
        const std::string name = i <= static_cast<int>(names.size()) ? names[i - 1] : "";
        entries.push_back({name.empty() ? std::to_string(i) : name, [this, i] { mark_ = i; }, i == mark_});
    }
    add_list(menu_, entries, 4, kFirstRow, 2);
    int row = kFirstRow + 2;
    const int at = mark_ - 1;
    for (const Setting& s : b.mark_settings) {
        if (s.row) {
            const std::vector<float> all = s.row(params);
            // Not past its neighbours: two steps away from them.
            const float low = at > 0 ? all[at - 1] + 2 * s.step : s.low, high = at + 1 < marks ? all[at + 1] - 2 * s.step : s.high;
            const auto to = [&](float by) -> Menu::Action {
                const float v = std::clamp(std::round(all[at] / s.step + by) * s.step, s.low, s.high);
                if (v < low - 0.01f || v > high + 0.01f || std::fabs(v - all[at]) < 0.01f) return nullptr;
                return [this, n, key = s.key, all, at, v] {
                    nlohmann::json changed = nlohmann::json::array();
                    for (const float one : all) changed.push_back(std::round(one));
                    changed[at] = v;
                    change([&](Profile& q) { q.controls[n].params[key] = changed; });
                };
            };
            add_stepper(menu_, row++, tr(s.name), number(std::round(all[at])), to(-1), to(1));
            continue;
        }
        nlohmann::json all = params.value(s.key, nlohmann::json::array());
        while (static_cast<int>(all.size()) < marks) all.push_back(s.choices.front().second);
        add_choices(menu_, row++, s, all[at], [this, n, key = s.key, all, at](const nlohmann::json& v) {
            nlohmann::json changed = all;
            changed[at] = v;
            change([&](Profile& q) { q.controls[n].params[key] = changed; });
        });
    }
}

std::string Editor::typed_name() const {
    const Placement& p = *selected();
    if (named_ == 0) return p.params.value("label", "");
    const auto marks = p.params.value("marks", std::vector<std::string>{});
    return named_ <= static_cast<int>(marks.size()) ? marks[named_ - 1] : "";
}

void Editor::type_name(const std::string& text) {
    change([&](Profile& q) {
        nlohmann::json& params = q.controls[cockpit_.selected()].params;
        if (named_ > 0) {
            auto marks = params.value("marks", std::vector<std::string>{});
            marks.resize(std::max(marks.size(), static_cast<size_t>(named_)));
            marks[named_ - 1] = text;
            params["marks"] = marks;
        } else if (text.empty()) {
            params.erase("label");
        } else {
            params["label"] = text;
        }
    }, !typing_);
    typing_ = true;
}

// Otherwise those that were used last stay.
void Editor::letters_of(const std::string& text) {
    for (const std::string& c : characters(text))
        for (const Language& l : languages())
            if (c.size() > 1 && std::any_of(l.letters.begin(), l.letters.end(), [&](const std::string& row) { return row.find(c) != std::string::npos; })) letters_ = l.code;
}

void Editor::name_page() {
    if (naming_profile_) {
        const bool game = naming_game_ != NamingGame::No;
        header(tr("{}: name", game ? tr("Game") : tr("Profile")), game ? Page::Games : Page::Profiles);
        menu_.text(2, 0, 12, draft_ + "_");
        letters(draft_, [this](const std::string& text) { draft_ = text; });
        menu_.button(8, 0, 8, naming_game_ == NamingGame::New ? tr("Move there") : tr("Rename"), draft_.empty() ? nullptr : Menu::Action([this] {
            if (naming_game_ == NamingGame::New) move_profile(draft_);
            else if (naming_game_ == NamingGame::Old) rename_game(draft_);
            else rename_profile(draft_);
        }), true);
        return;
    }
    const Placement p = *selected();
    const ControlType& type = cockpit_.types().at(p.type);
    header(tr("{}: name", display_name(p)), Page::Control);
    const nlohmann::json params = all_params(type, p.params);
    const Behavior& b = behavior(type.behavior);
    const int marks = b.marks ? b.marks(params) : 0;
    named_ = std::min(named_, marks);
    const std::string now = typed_name();
    menu_.text(2, 1.5f, 10.5f, (named_ > 0 ? tr("Mark {}", std::to_string(named_)) : tr("Name")) + ": " + now + "_");
    if (marks > 0) {
        const auto to = [this, marks](int by) { return [this, marks, by] { named_ = (named_ + by + marks + 1) % (marks + 1), typing_ = false; }; };
        menu_.button(2, 0, 1.5f, "←", to(-1));
        menu_.button(2, 10.5f, 12, "→", to(1));
    }
    letters(now, [this](const std::string& text) { type_name(text); });
    if (named_ == 0 && !type.params.contains("label")) menu_.text(8, 0, 8, tr("Seen only in the menu"));
}

void Editor::letters(const std::string& now, const std::function<void(const std::string&)>& type) {
    constexpr size_t kLongest = 16;
    const std::vector<std::string> typed = characters(now);
    std::vector<Language> alphabets;
    for (const Language& l : languages())
        if (l.code == "en" || !l.letters.empty()) alphabets.push_back(l);
    size_t shown = 0;
    for (size_t i = 0; i < alphabets.size(); ++i)
        if (alphabets[i].code == letters_) shown = i;
    std::vector<std::string> rows{"1234567890-/"};
    if (shown == 0) rows.insert(rows.end(), {"QWERTYUIOP", "ASDFGHJKL+", "ZXCVBNM.!?"});
    else rows.insert(rows.end(), alphabets[shown].letters.begin(), alphabets[shown].letters.end());
    const bool room = typed.size() < kLongest;
    for (size_t row = 0; row < std::min<size_t>(rows.size(), 4); ++row) {
        const std::vector<std::string> keys = characters(rows[row]);
        const float from = std::max(0.0f, (12 - static_cast<float>(keys.size())) / 2);
        for (size_t i = 0; i < std::min<size_t>(keys.size(), 12); ++i) {
            const float x = from + static_cast<float>(i);
            menu_.button(3 + static_cast<int>(row), x, x + 1, keys[i], room ? Menu::Action([type, text = now + keys[i]] { type(text); }) : nullptr);
        }
    }
    const std::string shorter = now.substr(0, now.size() - (typed.empty() ? 0 : typed.back().size()));
    if (alphabets.size() > 1) menu_.button(7, 0, 3, alphabets[(shown + 1) % alphabets.size()].name, [this, code = alphabets[(shown + 1) % alphabets.size()].code] { letters_ = code; });
    menu_.button(7, 3, 8, tr("Space"), room && !typed.empty() ? Menu::Action([type, now] { type(now + " "); }) : nullptr);
    menu_.button(7, 8, 12, tr("Erase"), typed.empty() ? nullptr : Menu::Action([type, shorter] { type(shorter); }));
    menu_.button(8, 8, 12, tr("Erase all"), typed.empty() ? nullptr : Menu::Action([type] { type(""); }));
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
    menu_.hint(3, 0, kLeft, tr("Near the centre nothing happens: against a shaking hand"));
    row(3, tr("Dead zone"), "deadzone", r.deadzone, 0, 0.4f, 0.02f);
    menu_.hint(4, 0, kLeft, tr("Above 1: finer near the centre, steeper at the edge"));
    row(4, tr("Softness"), "curve", r.curve, 0.5f, 3, 0.25f);
    menu_.hint(5, 0, kLeft, tr("Above 100%: the full signal before the end of the way"));
    row(5, tr("Gain"), "gain", r.gain, 0.5f, 2, 0.1f);
    menu_.hint(6, 0, kLeft, tr("Jumps over the dead zone that the game itself has"));
    row(6, tr("Game threshold"), "out_min", r.out_min, 0, 0.4f, 0.02f);
    menu_.button(7, 0, kLeft / 2, tr("Reset"), [this, n, key] {
        change([&](Profile& q) {
            if (q.controls[n].params.contains("response")) q.controls[n].params["response"].erase(key);
        });
    });
    menu_.hint(7, kLeft / 2, kLeft, tr("The other axes of this control get the same"));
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

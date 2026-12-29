#include "editor/changes.h"

#include <algorithm>
#include <cmath>
#include <functional>

#include "controls/size.h"
#include "editor/assign.h"

namespace anycockpit {

namespace {
Pose usual_place(const ControlType& t) { return t.place ? translation(*t.place) : behavior(t.behavior).place; }
}  // namespace

int free_cells(const Profile& profile, const std::string& panel, const ControlTypes& types) {
    int n = 0;
    for (const Placement& p : profile.controls) {
        if (p.id == panel) n += grid_of(p.params).columns * grid_of(p.params).rows;
        if (p.panel == panel) {
            const Cells size = cells_of(p, types);
            n -= size.columns * size.rows;
        }
    }
    return n;
}

bool has_room(const Profile& profile, const std::string& panel, const ControlType& type, const ControlTypes& types) {
    const Placement* p = find_control(profile, panel);
    return p && free_slot(profile, *p, type.cells, types).column >= 0;
}

bool add_control(Profile& profile, const std::string& type, const std::string& panel, const ControlTypes& types) {
    const ControlType& t = types.at(type);
    Placement c;
    c.type = type;
    c.id = unique_id(profile, type);
    const Behavior& b = behavior(t.behavior);
    c.pose = usual_place(t);
    const auto occupied = [&] {
        return std::any_of(profile.controls.begin(), profile.controls.end(), [&](const Placement& o) { return length(o.pose.p - c.pose.p) < 0.06f; });
    };
    for (int i = 1; i <= 8 && occupied(); ++i) c.pose.p.x = 0.07f * static_cast<float>((i + 1) / 2) * (i % 2 ? 1.0f : -1.0f);
    if (t.params.contains("label") && !b.label.empty()) {
        const auto same = std::count_if(profile.controls.begin(), profile.controls.end(), [&](const Placement& o) { return o.type == type; });
        c.params["label"] = b.label + " " + std::to_string(same + 1);
    }
    const bool own = is_grid(t);
    if (own) c.params = {{"columns", grid_of(t.params).columns}, {"rows", grid_of(t.params).rows}};
    const Placement* onto = find_control(profile, panel);
    if (onto && is_grid(types.at(onto->type)) && (joins(t) || board_of(*onto, types)->free)) c.board = panel, c.mount = free_mount(profile, *onto, type, types);
    else c.panel = panel;
    const auto control = make_control(t.behavior, t.params);
    Channels channels;
    control->publish(c.id, channels);
    std::erase_if(channels, [&](const auto& one) { return is_unused(one.first, t.params) || one.first.find(".press_") != std::string::npos; });
    profile.controls.push_back(c);
    return !control->default_bindings(c.id).empty() || channels.empty() || bind_free(profile, channels);
}

void copy_control(Profile& profile, int which, const Cockpit& cockpit) {
    const Placement source = profile.controls[static_cast<size_t>(which)];
    const auto source_board = board_of(source, cockpit.types());
    const auto copy = [&](size_t n, const std::string& onto, Slot slot, const Pose& pose) {
        Placement c = profile.controls[n];
        c.id = unique_id(profile, c.type);
        const bool on_panel = !c.panel.empty();
        c.panel = on_panel ? onto : "";
        c.board = on_panel || onto.empty() ? "" : onto;
        c.slot = slot;
        c.pose = pose;
        Channels channels;
        cockpit.instances()[n].control->publish(c.id, channels);
        profile.controls.push_back(c);
        if (cockpit.instances()[n].control->default_bindings(c.id).empty()) bind_free(profile, channels);
        return c.id;
    };
    const size_t before = profile.controls.size();
    Pose beside = source.pose;
    if (source_board) beside = source.pose * translation({2 * source_board->half_x + 0.02f, 0, 0});
    else beside.p.x += 0.07f;
    const std::string id = copy(static_cast<size_t>(which), source.panel.empty() ? source.board : source.panel, {}, beside);  // on a panel: into the next free cell
    if (!source.board.empty()) {
        if (source_board) profile.controls.back().mount = free_mount(profile, *find_control(profile, source.board), source.type, cockpit.types()), profile.controls.back().mount.angle = source.mount.angle;
        else profile.controls.back().mount.x += 0.07f;
    }
    const std::function<void(const std::string&, const std::string&)> fill = [&](const std::string& from, const std::string& to) {
        for (size_t n = 0; n < before; ++n)
            if (const Placement c = profile.controls[n]; c.panel == from || c.board == from) fill(c.id, copy(n, to, c.slot, {}));
    };
    fill(source.id, id);
}

int gather(Profile& profile, int which, const ControlTypes& types) {
    constexpr float kNear = 0.12f;
    const Placement on = profile.controls[static_cast<size_t>(which)];
    const Board board = *board_of(on, types);
    std::string root = on.id;  // it cannot stand on what it carries
    for (size_t left = profile.controls.size(); left > 0; --left)
        for (const Placement& c : profile.controls)
            if (c.id == root && !c.board.empty()) root = c.board;
    int n = 0;
    for (Placement& c : profile.controls) {
        if (!c.panel.empty() || !c.board.empty() || c.id == on.id || c.id == root) continue;
        const Pose there = inverse(on.pose) * c.pose;
        const auto own = board_of(c, types);
        if (const auto found = own ? join_to(board, *own, there, kNear) : place_on(board, there, foot_of(c, {}, types), kNear)) c.board = on.id, c.mount = rounded(found->mount), ++n;
    }
    return n;
}

const std::string& family_of(const std::string& type, const ControlTypes& types) {
    const std::string& of = types.at(type).variant_of;
    return types.count(of) && types.at(of).behavior == types.at(type).behavior ? of : type;
}

std::vector<std::string> models_of(const std::string& type, const ControlTypes& types) {
    const ControlType& own = types.at(type);
    std::vector<std::string> all;
    for (const auto& [id, t] : types) {
        const bool alike = t.behavior == own.behavior && t.cells.columns == own.cells.columns && t.cells.rows == own.cells.rows && !t.place && !own.place;
        if (alike || family_of(id, types) == family_of(type, types)) all.push_back(id);
    }
    return all;
}

void put_model(Placement& c, const std::string& type, const ControlTypes& types) {
    const auto grip = [&](const std::string& id) {
        const auto control = make_control(types.at(id).behavior, sized(types.at(id).params, size_of(c.params)).params);
        return control->two_handed() ? (control->grip_near({-1, 0, 0}, 0).center + control->grip_near({1, 0, 0}, 1).center) * 0.5f : control->grip().center;
    };
    const Pose was = usual_place(types.at(c.type));
    Pose fresh = usual_place(types.at(type));
    fresh.p.x = c.pose.p.x;
    const bool untouched = std::fabs(c.pose.p.y - was.p.y) < 1e-4f && std::fabs(c.pose.p.z - was.p.z) < 1e-4f;
    if (!c.board.empty()) return void(c.type = type);  // it stays where it stands
    c.pose = untouched ? fresh : c.pose * translation(grip(c.type) - grip(type));
    c.type = type;
}

Removed remove_control(Profile& profile, int which) {
    Removed gone;
    gone.control = profile.controls[static_cast<size_t>(which)];
    const std::string prefix = gone.control.id + ".";
    std::erase_if(profile.bindings, [&](const Binding& b) {
        const bool goes = b.channel.starts_with(prefix) || b.when.starts_with(prefix);
        if (goes) gone.bindings.push_back(b);
        return goes;
    });
    for (const Binding& b : gone.bindings)
        if (!user_of(profile, b.target).empty()) gone.shared.insert(b.target);
    profile.controls.erase(profile.controls.begin() + which);
    return gone;
}

bool take_over(Profile& profile, size_t which, const Removed& from, const nlohmann::json& own, const ControlTypes& types) {
    const Placement& c = profile.controls[which];
    if (family_of(c.type, types) != family_of(from.control.type, types)) return false;
    const std::string old = from.control.id + ".", prefix = c.id + ".";
    const auto starts = [](const std::string& s, const std::string& with) { return s.starts_with(with); };
    nlohmann::json params = from.control.params;
    for (const char* key : {"size", "base_height", "base_length"}) params.erase(key);  // this belongs to the place, not to the bindings
    params.merge_patch(own);

    std::vector<Binding> rest = profile.bindings, taken;
    std::erase_if(rest, [&](const Binding& b) { return starts(b.channel, prefix); });
    for (Binding b : from.bindings) {
        const bool mine = starts(b.channel, old);
        if (mine) b.channel = prefix + b.channel.substr(old.size());
        if (starts(b.when, old)) b.when = prefix + b.when.substr(old.size());
        const auto conflict = [&](const Binding& o) {
            if (o.channel == b.channel && o.when == b.when && !mine) return true;  // bound anew in the meantime
            return o.target == b.target && !b.target.starts_with("key:") && !from.shared.count(b.target);
        };
        const bool exists = mine || std::any_of(profile.controls.begin(), profile.controls.end(), [&](const Placement& o) { return starts(b.channel, o.id + "."); });
        if (exists && std::none_of(rest.begin(), rest.end(), conflict)) taken.push_back(std::move(b));
    }
    if (std::none_of(taken.begin(), taken.end(), [&](const Binding& b) { return starts(b.channel, prefix); })) return false;
    rest.insert(rest.end(), taken.begin(), taken.end());
    profile.bindings = std::move(rest);
    profile.controls[which].params = std::move(params);
    return true;
}

int dependents(const Profile& profile, const std::string& id) {
    const std::string prefix = id + ".";
    return static_cast<int>(std::count_if(profile.bindings.begin(), profile.bindings.end(), [&](const Binding& b) {
        return b.when.starts_with(prefix) && !b.channel.starts_with(prefix);
    }));
}

void put_name(Placement& control, int mark, const std::string& text) {
    nlohmann::json& params = control.params;
    if (mark > 0) {
        auto marks = params.value("marks", std::vector<std::string>{});
        marks.resize(std::max(marks.size(), static_cast<size_t>(mark)));
        marks[static_cast<size_t>(mark) - 1] = text;
        params["marks"] = marks;
    } else if (text.empty()) {
        params.erase("label");
    } else {
        params["label"] = text;
    }
}

void put_setting(Profile& profile, int which, const std::string& key, const nlohmann::json& value, const ControlTypes& types) {
    Placement& control = profile.controls[static_cast<size_t>(which)];
    control.params[key] = value;
    if (key == "layout" && value == "cells")  // what does not fit into cells stays where it is
        for (Placement& c : profile.controls)
            if (const ControlType& t = types.at(c.type); c.board == control.id && !joins(t) && !behavior(t.behavior).on_panels) c.board.clear();
    if (key == "mode") control.params.erase("initial");  // another mode rests elsewhere
}

double stepped(const Setting& s, float value, float by) { return std::round(std::clamp(value + by * s.step, s.low, s.high) * 1000.0) / 1000.0; }

std::vector<Setting> settings_of(const Behavior& b, const nlohmann::json& params, bool follows) {
    static const std::set<std::string> by_hand{"lean", "centre_lock_deg", "returns", "ministick", "middle_zone"};
    std::vector<Setting> all;
    for (const Setting& s : b.settings)
        if (s.matters(params) && !(follows && by_hand.count(s.key))) all.push_back(s);
    return all;
}

void set_target(Profile& profile, const std::string& channel, const std::string& when, const std::string& target) {
    const auto same = [&](const Binding& b) { return b.channel == channel && b.when == when; };
    const auto old = std::find_if(profile.bindings.begin(), profile.bindings.end(), same);
    const bool invert = old != profile.bindings.end() && old->invert;
    std::erase_if(profile.bindings, same);
    if (!target.empty()) profile.bindings.push_back({channel, target, invert, 0, when});
}

}  // namespace anycockpit

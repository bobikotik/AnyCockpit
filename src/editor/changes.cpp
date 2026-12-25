#include "editor/changes.h"

#include <algorithm>
#include <cmath>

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
    for (const Placement& p : profile.controls)
        if (p.id == panel) return free_slot(profile, p, type.cells, types).column >= 0;
    return false;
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
    if (t.params.contains("label")) {
        const auto same = std::count_if(profile.controls.begin(), profile.controls.end(), [&](const Placement& o) { return o.type == type; });
        c.params["label"] = b.label + " " + std::to_string(same + 1);
    }
    if (is_grid(t)) c.params = {{"columns", grid_of(t.params).columns}, {"rows", grid_of(t.params).rows}};
    c.panel = panel;
    const auto control = make_control(t.behavior, t.params);
    Channels channels;
    control->publish(c.id, channels);
    std::erase_if(channels, [&](const auto& one) { return is_unused(one.first, t.params) || one.first.find(".press_") != std::string::npos; });
    profile.controls.push_back(c);
    return !control->default_bindings(c.id).empty() || channels.empty() || bind_free(profile, channels);
}

void copy_control(Profile& profile, int which, const Cockpit& cockpit) {
    const Placement source = profile.controls[static_cast<size_t>(which)];
    const bool panel = is_grid(cockpit.types().at(source.type));
    const auto copy = [&](size_t n, const std::string& onto, Slot slot, const Pose& pose) {
        Placement c = profile.controls[n];
        c.id = unique_id(profile, c.type);
        c.panel = onto;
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
    if (panel) beside = source.pose * translation({2 * grid_of(source.params).half_x() * grid_of(source.params).scale + 0.02f, 0, 0});
    else beside.p.x += 0.07f;
    const std::string id = copy(static_cast<size_t>(which), source.panel, {}, beside);  // on a panel: into the next free cell
    if (panel)
        for (size_t n = 0; n < before; ++n)
            if (profile.controls[n].panel == source.id) copy(n, id, profile.controls[n].slot, {});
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
    const auto grip = [&](const std::string& id) { return make_control(types.at(id).behavior, sized(types.at(id).params, size_of(c.params)).params)->grip().center; };
    const Pose was = usual_place(types.at(c.type));
    Pose fresh = usual_place(types.at(type));
    fresh.p.x = c.pose.p.x;
    const bool untouched = std::fabs(c.pose.p.y - was.p.y) < 1e-4f && std::fabs(c.pose.p.z - was.p.z) < 1e-4f;
    c.pose = untouched ? fresh : c.pose * translation(grip(c.type) - grip(type));
    c.type = type;
}

void remove_control(Profile& profile, int which) {
    const std::string prefix = profile.controls[static_cast<size_t>(which)].id + ".";
    std::erase_if(profile.bindings, [&](const Binding& b) { return b.channel.rfind(prefix, 0) == 0 || b.when.rfind(prefix, 0) == 0; });
    profile.controls.erase(profile.controls.begin() + which);
}

int dependents(const Profile& profile, const std::string& id) {
    const std::string prefix = id + ".";
    return static_cast<int>(std::count_if(profile.bindings.begin(), profile.bindings.end(), [&](const Binding& b) {
        return b.when.rfind(prefix, 0) == 0 && b.channel.rfind(prefix, 0) != 0;
    }));
}

void set_target(Profile& profile, const std::string& channel, const std::string& when, const std::string& target) {
    const auto same = [&](const Binding& b) { return b.channel == channel && b.when == when; };
    const auto old = std::find_if(profile.bindings.begin(), profile.bindings.end(), same);
    const bool invert = old != profile.bindings.end() && old->invert;
    std::erase_if(profile.bindings, same);
    if (!target.empty()) profile.bindings.push_back({channel, target, invert, 0, when});
}

}  // namespace anycockpit

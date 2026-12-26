#include "core/grid.h"

#include <algorithm>
#include <stdexcept>

#include "core/board.h"

namespace anycockpit {

Grid grid_of(const nlohmann::json& params) {
    Grid g;
    g.columns = params.value("columns", g.columns);
    g.rows = params.value("rows", g.rows);
    g.scale = params.value("size", g.scale);
    const std::string layout = params.value("layout", "cells");
    if (layout != "cells" && layout != "free") throw std::runtime_error("layout must be \"cells\" or \"free\"");
    g.free = layout == "free";
    g.width = params.value("width_cm", g.width * 100) / 100;
    g.depth = params.value("depth_cm", g.depth * 100) / 100;
    const auto within = [](float metres, float most) { return metres * 100 > Grid::kLeastCm - 0.01f && metres * 100 < most + 0.01f; };
    if (!within(g.width, Grid::kMostWidthCm) || !within(g.depth, Grid::kMostDepthCm)) throw std::runtime_error("a panel is 10..150 cm wide and 10..100 cm deep");
    if (g.columns < 1 || g.columns > Grid::kMostColumns || g.rows < 1 || g.rows > Grid::kMostRows) throw std::runtime_error("a panel has 1..30 columns and 1..16 rows");
    return g;
}

bool is_grid(const ControlType& type) { return type.behavior == "grid"; }

bool overlap(Slot a, Cells a_size, Slot b, Cells b_size) {
    return a.column < b.column + b_size.columns && b.column < a.column + a_size.columns && a.row < b.row + b_size.rows && b.row < a.row + a_size.rows;
}

Cells cells_of(const Placement& control, const ControlTypes& types) {
    const auto type = types.find(control.type);
    return type != types.end() ? type->second.cells : Cells{};
}

namespace {
template <typename F> void each_free_slot(const Profile& profile, const Placement& panel, Cells size, const ControlTypes& types, const F& f) {  // until f returns true
    const Grid g = grid_of(panel.params);
    for (int row = 0; !g.free && row + size.rows <= g.rows; ++row)
        for (int column = 0; column + size.columns <= g.columns; ++column)
            if (std::none_of(profile.controls.begin(), profile.controls.end(), [&](const Placement& o) {
                    return o.panel == panel.id && o.slot.column >= 0 && overlap({column, row}, size, o.slot, cells_of(o, types));
                }) && f(Slot{column, row}))
                return;
}
}  // namespace

Slot free_slot(const Profile& profile, const Placement& panel, Cells size, const ControlTypes& types) {
    Slot found;
    each_free_slot(profile, panel, size, types, [&](Slot s) { return found = s, true; });
    return found;
}

Slot nearest_slot(const Profile& profile, const Placement& panel, const Placement& control, const ControlTypes& types) {
    const Cells size = cells_of(control, types);
    const Vec3 now = inverse(panel.pose).apply(control.pose.p);
    Slot best;
    float nearest = 1e9f;
    each_free_slot(profile, panel, size, types, [&](Slot s) {
        if (const float gap = length(grid_of(panel.params).place(s, size).p - now); gap < nearest) nearest = gap, best = s;
        return false;
    });
    return best;
}

void arrange(Profile& profile, const ControlTypes& types) {
    settle_on_boards(profile, types);
    const auto panel_of = [&](const Placement& c) {
        return std::find_if(profile.controls.begin(), profile.controls.end(), [&](const Placement& p) { return p.id == c.panel && p.panel.empty(); });
    };
    // Those with a good place keep it, whatever the order in the file.
    for (auto c = profile.controls.begin(); c != profile.controls.end(); ++c) {
        if (c->panel.empty()) continue;
        const auto panel = panel_of(*c);
        const Cells size = cells_of(*c, types);
        if (panel == profile.controls.end()) c->panel.clear();
        else if (!grid_of(panel->params).has(c->slot, size) || std::any_of(profile.controls.begin(), c, [&](const Placement& o) {
                     return o.panel == c->panel && o.slot.column >= 0 && overlap(c->slot, size, o.slot, cells_of(o, types));
                 }))
            c->slot = {};
    }
    for (Placement& c : profile.controls) {
        if (c.panel.empty()) continue;
        const Placement& panel = *panel_of(c);
        const Cells size = cells_of(c, types);
        if (c.slot.column < 0) c.slot = free_slot(profile, panel, size, types);
        if (c.slot.column < 0) c.panel.clear();
        else c.pose = panel.pose * grid_of(panel.params).place(c.slot, size);
    }
}

}  // namespace anycockpit

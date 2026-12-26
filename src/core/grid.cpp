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
    if (g.columns < 1 || g.columns > Grid::kMostColumns || g.rows < 1 || g.rows > Grid::kMostRows) throw std::runtime_error("a panel has 1..12 columns and 1..8 rows");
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

Slot free_slot(const Profile& profile, const Placement& panel, Cells size, const ControlTypes& types) {
    const Grid g = grid_of(panel.params);
    for (int row = 0; row + size.rows <= g.rows; ++row)
        for (int column = 0; column + size.columns <= g.columns; ++column)
            if (std::none_of(profile.controls.begin(), profile.controls.end(), [&](const Placement& o) {
                    return o.panel == panel.id && o.slot.column >= 0 && overlap({column, row}, size, o.slot, cells_of(o, types));
                }))
                return {column, row};
    return {};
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

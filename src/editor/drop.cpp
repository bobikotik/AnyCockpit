#include "editor/drop.h"

#include <algorithm>
#include <cmath>

namespace anycockpit {

namespace {

constexpr float kCell = kUnfoldedMetre * Grid::kCellX;

struct Flat { float x, z; };  // metres from the middle of a panel

Flat on_board(const Figure& f, float x, float y) {
    const Flat d{(x - f.mid_x) / kUnfoldedMetre, (y - f.mid_y) / kUnfoldedMetre};
    return f.turned ? Flat{d.z, -d.x} : d;  // as unfold() turns what is joined to it
}

Drop into_cell(const Sheet& sheet, const Sheet::Control& panel, const Model& model, const std::string& id, float x, float y) {
    const Grid& g = *panel.grid;
    const float unit = kUnfoldedMetre * g.scale;
    const auto first = [](float at, float cell, int all, int own) {
        return std::clamp(static_cast<int>(std::lround(at / cell + static_cast<float>(all - own) / 2)), 0, std::max(0, all - own));
    };
    Drop d;
    d.on = panel.id;
    d.slot = {first((x - panel.place.mid_x) / unit, Grid::kCellX, g.columns, model.cells.columns), first((y - panel.place.mid_y) / unit, Grid::kCellZ, g.rows, model.cells.rows)};
    const Vec3 corner = g.cell(d.slot);
    d.shown = {"", panel.place.mid_x + (corner.x - Grid::kCellX / 2) * unit, panel.place.mid_y + (corner.z - Grid::kCellZ / 2) * unit,
               static_cast<float>(model.cells.columns) * Grid::kCellX * unit, static_cast<float>(model.cells.rows) * Grid::kCellZ * unit};
    if (!g.has(d.slot, model.cells)) return d;
    const Sheet::Control* own = sheet.find(id);
    for (const Sheet::Control& c : sheet.controls) {
        if (!c.on_panel || c.on != panel.id || c.id == id || !overlap(d.slot, model.cells, c.slot, c.model.cells)) continue;
        // The same size exactly there: they change places.
        if (!own || !own->on_panel || !(c.slot == d.slot) || c.model.cells.columns != model.cells.columns || c.model.cells.rows != model.cells.rows) return d;
        d.swap = c.id;
    }
    d.to = Drop::To::Cell;
    return d;
}

Drop to_edge(const Sheet& sheet, const Sheet::Control& panel, float x, float y) {
    constexpr float kThick = 14;
    Drop d;
    d.on = panel.id;
    const Board& b = *panel.board;
    const Flat at = on_board(panel.place, x, y);
    float nearest = 1e9f;
    for (const Edge edge : {Edge::Far, Edge::Left, Edge::Right, Edge::Near}) {
        if (std::any_of(sheet.controls.begin(), sheet.controls.end(), [&](const Sheet::Control& c) { return c.on == panel.id && c.edge == edge; })) continue;
        const Vec3 m = edge_middle(b, edge);
        const float gap = std::fabs(m.x) > std::fabs(m.z) ? std::fabs(m.x - at.x) : std::fabs(m.z - at.z);
        if (gap >= nearest) continue;
        nearest = gap;
        d.to = Drop::To::Edge;
        d.mount = {edge, 0, 0, 0, kUsualAngle};
        const float half = edge_half(b, edge) * kUnfoldedMetre;
        const Flat middle = panel.place.turned ? Flat{-m.z, m.x} : Flat{m.x, m.z};
        const float mx = panel.place.mid_x + middle.x * kUnfoldedMetre, my = panel.place.mid_y + middle.z * kUnfoldedMetre;
        d.shown = std::fabs(middle.x) > std::fabs(middle.z) ? Figure{"", mx - kThick / 2, my - half, kThick, 2 * half} : Figure{"", mx - half, my - kThick / 2, 2 * half, kThick};
    }
    return d;
}

}  // namespace

Drop drop_at(const Sheet& sheet, const Model& model, const std::string& id, float x, float y) {
    const auto inside = [&](const Figure& f) { return x >= f.x && x <= f.right() && y >= f.y && y <= f.bottom(); };
    for (const Sheet::Control& panel : sheet.controls) {
        if (!panel.board || panel.id == id || !inside(panel.place)) continue;
        if (!panel.grid) return {};  // a window of the desktop: nothing stands on it
        if (model.joins) return to_edge(sheet, panel, x, y);
        if (!panel.grid->free) return model.on_panels ? into_cell(sheet, panel, model, id, x, y) : Drop{};
        const Flat at = on_board({"", 0, 0, 0, 0, true, panel.place.mid_x, panel.place.mid_y}, x, y);
        Drop d;
        d.to = Drop::To::Surface, d.on = panel.id;
        d.mount = rounded(within(*panel.board, {Edge::None, at.x, at.z}));
        d.shown = {"", panel.place.mid_x + d.mount.x * kUnfoldedMetre - kCell / 2, panel.place.mid_y + d.mount.z * kUnfoldedMetre - kCell / 2, kCell, kCell};
        return d;
    }
    Drop d;
    if (const Sheet::Control* own = sheet.find(id); own && own->on.empty()) return d;  // it stands where the player has put it
    d.to = Drop::To::Air;
    // The sheet is not to scale: what is nearest there tells the direction.
    const Figure* near_by = nullptr;
    float least = 1e9f;
    for (const Sheet::Control& c : sheet.controls) {
        if (!c.place.board && !c.on.empty()) continue;
        const Figure& f = c.place;
        const float gap = std::hypot(std::max({f.x - x, x - f.right(), 0.0f}), std::max({f.y - y, y - f.bottom(), 0.0f}));
        if (gap < least) least = gap, near_by = &f;
    }
    if (!near_by) return d.look = {0, 0.7f}, d;
    d.look = direction(near_by->from_x + x - near_by->mid_x, near_by->from_y + y - near_by->mid_y);
    d.look.side = std::clamp(d.look.side, -2.6f, 2.6f), d.look.down = std::clamp(d.look.down, -0.7f, 1.3f);
    return d;
}

bool movable(const Sheet& sheet, const Sheet::Control& control) {
    if (control.board) return false;
    return !control.on.empty() || std::any_of(sheet.controls.begin(), sheet.controls.end(), [&](const Sheet::Control& c) { return c.grid && (c.grid->free || control.model.on_panels); });
}

void put(Profile& profile, const std::string& id, const Drop& d, const ControlTypes& types) {
    const int n = index_of(profile, id);
    if (n < 0 || d.to == Drop::To::Nowhere) return;
    Placement& c = profile.controls[static_cast<size_t>(n)];
    if (d.to != Drop::To::Air && index_of(profile, d.on) < 0) return;  // it has gone in the meantime
    if (const int other = d.swap.empty() ? -1 : index_of(profile, d.swap); other >= 0) {
        Placement& o = profile.controls[static_cast<size_t>(other)];
        o.panel = c.panel, o.slot = c.slot;
    }
    c.panel.clear(), c.board.clear(), c.slot = {}, c.mount = {};
    switch (d.to) {
        case Drop::To::Cell: c.panel = d.on, c.slot = d.slot; break;
        case Drop::To::Surface:
        case Drop::To::Edge: c.board = d.on, c.mount = d.mount; break;
        default: {
            const ControlType& t = types.at(c.type);
            const float far_off = std::clamp(length(c.pose.p), 0.35f, 0.75f), down = d.look.down, side = d.look.side;
            const float height = t.place ? c.pose.p.y : -std::sin(down) * far_off;  // what stands on the floor stays there
            c.pose = translation({std::sin(side) * std::cos(down) * far_off, height, -std::cos(side) * std::cos(down) * far_off});
            if (make_control(t.behavior, all_params(t, c.params))->grip_near({}, 0).radius > 0) break;
            // What no hand holds looks at the player.
            const auto steps = [](float radians) { return std::round(radians * kDegreesPerRadian / 5) * 5; };
            c.pose = c.pose * rotation({0, 1, 0}, -steps(side)) * rotation({1, 0, 0}, std::clamp(90 - steps(down), 0.0f, 90.0f));
        }
    }
}

}  // namespace anycockpit

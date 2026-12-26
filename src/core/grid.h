// A panel that carries other controls: in cells, so that they stand in rows, or anywhere on it. For the second, and for panels that
// are joined to others, see core/board.h.
#pragma once

#include <algorithm>

#include "core/config.h"

namespace anycockpit {

struct Grid {
    static constexpr float kCellX = 0.050f, kCellZ = 0.062f, kMargin = 0.006f;  // a cell holds a small control with its label, a larger one takes several
    static constexpr float kThickness = 0.003f, kHandleOut = 0.016f;

    static constexpr int kMostColumns = 30, kMostRows = 16;
    static constexpr float kLeastCm = 10, kMostWidthCm = 150, kMostDepthCm = 100;

    int columns = 4, rows = 2;
    bool free = false;  // no cells; then it has a width and a depth
    float width = 0.6f, depth = 0.3f;
    bool joined = false;  // to another one by its near edge: the bar is at the far one
    float scale = 1;  // of the panel with everything on it; all but place() is before that

    float half_x() const { return free ? width / 2 : kCellX * static_cast<float>(columns) / 2 + kMargin; }
    float half_z() const { return free ? depth / 2 : kCellZ * static_cast<float>(rows) / 2 + kMargin; }
    Vec3 handle() const { return {0, kThickness, (half_z() + kHandleOut) * (joined ? -1.0f : 1.0f)}; }  // the bar along the near edge that the panel is moved by
    float handle_half() const { return free ? std::min(half_x() * 0.6f, 0.15f) : half_x() * 0.6f; }
    float radius() const { return std::hypot(half_x(), half_z() + kHandleOut + 0.01f) + 0.015f; }  // with what stands on it
    Vec3 cell(Slot s) const {  // its centre; column 0 is the left one, row 0 the far one
        return {(static_cast<float>(s.column) - static_cast<float>(columns - 1) / 2) * kCellX, 0,
                (static_cast<float>(s.row) - static_cast<float>(rows - 1) / 2) * kCellZ};
    }
    // Of a control whose far left cell is `s`, relative to the panel.
    Pose place(Slot s, Cells size) const {
        const Vec3 last = cell({s.column + size.columns - 1, s.row + size.rows - 1});
        return translation(((cell(s) + last) * 0.5f - size.mount) * scale);
    }
    bool has(Slot s, Cells size) const { return !free && s.column >= 0 && s.row >= 0 && s.column + size.columns <= columns && s.row + size.rows <= rows; }
};

Grid grid_of(const nlohmann::json& params);  // throws
bool is_grid(const ControlType& type);
bool overlap(Slot a, Cells a_size, Slot b, Cells b_size);

using ControlTypes = std::map<std::string, ControlType>;
Cells cells_of(const Placement& control, const ControlTypes& types);
// The first place on the panel that is free for a control of this size; column -1 if there is none.
Slot free_slot(const Profile& profile, const Placement& panel, Cells size, const ControlTypes& types);
// The one that is nearest to where the control is now.
Slot nearest_slot(const Profile& profile, const Placement& panel, const Placement& control, const ControlTypes& types);

// Puts everything where it belongs: first what is there without a cell, see core/board.h, then what is fixed to a panel into its cells.
// What has no valid place, or one that is taken, gets the first free one; without a free place, or without the panel, it stays where it is on its own.
void arrange(Profile& profile, const ControlTypes& types);

}  // namespace anycockpit

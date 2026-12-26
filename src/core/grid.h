// A panel with cells that any other control can be fixed to; then they stand in rows and move with it.
#pragma once

#include "core/config.h"

namespace anycockpit {

struct Grid {
    static constexpr float kCellX = 0.050f, kCellZ = 0.062f, kMargin = 0.006f;  // a cell holds a small control with its label, a larger one takes several
    static constexpr float kThickness = 0.003f, kHandleOut = 0.016f;

    static constexpr int kMostColumns = 12, kMostRows = 8;

    int columns = 4, rows = 2;
    float scale = 1;  // of the panel with everything on it; all but place() is before that

    float half_x() const { return kCellX * static_cast<float>(columns) / 2 + kMargin; }
    float half_z() const { return kCellZ * static_cast<float>(rows) / 2 + kMargin; }
    Vec3 handle() const { return {0, kThickness, half_z() + kHandleOut}; }  // the bar along the near edge that the panel is moved by
    float handle_half() const { return half_x() * 0.6f; }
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
    bool has(Slot s, Cells size) const { return s.column >= 0 && s.row >= 0 && s.column + size.columns <= columns && s.row + size.rows <= rows; }
};

Grid grid_of(const nlohmann::json& params);  // throws
bool is_grid(const ControlType& type);
bool overlap(Slot a, Cells a_size, Slot b, Cells b_size);

using ControlTypes = std::map<std::string, ControlType>;
Cells cells_of(const Placement& control, const ControlTypes& types);
// The first place on the panel that is free for a control of this size; column -1 if there is none.
Slot free_slot(const Profile& profile, const Placement& panel, Cells size, const ControlTypes& types);

// Puts everything where it belongs: first what stands on boards, see core/board.h, then what is fixed to a panel into its cells. What has no valid place, or one that is taken, gets the first
// free one; without a free place, or without the panel, it stays where it is on its own.
void arrange(Profile& profile, const ControlTypes& types);

}  // namespace anycockpit

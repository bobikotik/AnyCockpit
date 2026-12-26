// A table, or a plate at an angle: controls stand anywhere on it, plates are joined to its edges, and all of it moves together.
#pragma once

#include <algorithm>
#include <optional>

#include "core/config.h"

namespace anycockpit {

struct Board {
    static constexpr float kThickness = 0.008f, kBarOut = 0.016f;

    float width = 0.9f, depth = 0.4f, angle = 0;  // metres; degrees, + rises away from the hinge
    bool hinged = false;  // a plate: its origin is the middle of its near edge. That of a table is the middle of its surface

    float half_x() const { return width / 2; }
    float half_z() const { return depth / 2; }
    // Of the surface: the origin in its middle, +Y out of it.
    Pose face() const { return hinged ? rotation({1, 0, 0}, angle) * translation({0, 0, -half_z()}) : Pose{}; }
    Vec3 hinge() const { return hinged ? Vec3{} : Vec3{0, 0, half_z()}; }  // what is joined to an edge of another board
    // The bar it is moved by: at the free edge.
    Vec3 bar() const { return face().apply({0, -kThickness / 2, hinged ? -half_z() - kBarOut : half_z() + kBarOut}); }
    float bar_half() const { return std::min(half_x() * 0.5f, 0.12f); }
    float radius() const { return std::hypot(half_x(), half_z() + kBarOut) + 0.03f; }  // about the middle of the surface
};

Board board_of(const nlohmann::json& params);  // of the type, with those of the player over them; throws
bool is_board(const ControlType& type);
std::optional<Board> board_of(const Placement& control, const std::map<std::string, ControlType>& types);  // nullopt: it is none

// Where something stands on a board, relative to the board. `foot` is its point that touches the surface or, of another board, its hinge.
Pose mounted(const Board& board, const Mount& mount, Vec3 foot);
// The place on the board for something that is at `thing` now, relative to the board, and no farther than `reach` from the surface.
std::optional<Mount> place_on(const Board& board, const Pose& thing, Vec3 foot, float reach);
// The same for another board and the nearest edge.
std::optional<Mount> join_to(const Board& board, const Pose& thing, Vec3 hinge, float reach);
Mount rounded(Mount mount);  // to 1 cm and 5 degrees
Vec3 foot_of(const Placement& control, const ControlType& type);

// A free place for a new control: on a surface in the middle or beside what is there, for a board at a free edge.
Mount free_mount(const Profile& profile, const Placement& board, const std::string& type, const std::map<std::string, ControlType>& types);

// Puts everything that stands on a board into its place there. What names a board that is not there stays where it is on its own.
void settle_on_boards(Profile& profile, const std::map<std::string, ControlType>& types);

}  // namespace anycockpit

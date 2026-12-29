// Panels as surfaces: what stands anywhere on one of them, and panels joined to the edges of others at an angle. All of it
// moves together. The cells of a panel are in core/grid.h.
#pragma once

#include <optional>

#include "core/grid.h"

namespace anycockpit {

struct Board {  // in metres, with the setting "size"; the origin is in the middle, +Y out of it
    float half_x = 0, half_z = 0;
    bool free = false;  // things may be put anywhere, not only into cells
    bool carries = true;  // not a window of the desktop: that is only joined to others
    static constexpr float kFrame = 0.006f;  // round the picture of a window
};
bool joins(const ControlType& type);  // a panel, or a window of the desktop, which stands like one
// nullopt: it is neither.
std::optional<Board> board_of(const Placement& control, const ControlTypes& types);

// A panel that stands on one of its edges, Mount::own; one that lies on another one is held by its middle.
inline bool hinged(const Mount& m) { return m.edge != Edge::None || m.angle != 0; }
Vec3 edge_middle(const Board& board, Edge edge);
float edge_half(const Board& board, Edge edge);  // of its length
float own_turn(const Mount& mount);  // degrees by which a panel is turned so that its own edge comes to the hinge
// The point that is at the mount: of a panel see above, of anything else ControlType::cells.mount.
Vec3 foot_of(const Placement& control, const Mount& mount, const ControlTypes& types);
Pose hinge_of(const Board& board, const Mount& mount);  // X along the hinge, -Z into the thing that stands there
Pose mounted(const Board& board, const Mount& mount, Vec3 foot);  // relative to the board

struct Found {
    Mount mount;
    float gap = 0;  // metres from where the thing was
};
// Where something that is at `thing` now, relative to the board, would stand; nullopt if that is farther than `reach`.
std::optional<Found> place_on(const Board& board, const Pose& thing, Vec3 foot, float reach);
// The same for a panel: at an edge, with its own edge that lies along it, or on the surface if that is free. It keeps its tilt and
// is not turned round.
std::optional<Found> join_to(const Board& board, const Board& panel, const Pose& thing, float reach);
constexpr float kUsualAngle = 45;  // degrees, of a new joint
constexpr float kMostAngle = 150;  // degrees, of a joint; farther it would lie on the panel it is joined to
Mount rounded(Mount mount);  // to 1 cm and 5 degrees
Mount within(const Board& board, Mount mount);  // not beyond its edges

// A free place for a new control: on a free panel in the middle or beside what is there, for a panel at a free edge.
Mount free_mount(const Profile& profile, const Placement& board, const std::string& type, const ControlTypes& types);

// Puts everything that has a mount into its place. What names a panel that is not there stays where it is on its own.
void settle_on_boards(Profile& profile, const ControlTypes& types);

}  // namespace anycockpit

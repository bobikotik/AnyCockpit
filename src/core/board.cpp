#include "core/board.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>
#include <utility>

namespace anycockpit {

namespace {
constexpr Vec3 kUp{0, 1, 0};
constexpr Edge kEdges[] = {Edge::Far, Edge::Left, Edge::Right, Edge::Near};
constexpr float kUsualAngle = 45;
constexpr float kFlat = 10, kStands = 90;  // degrees
constexpr float kAlong = 0.7f;  // cosine between two edges that can be joined: one of the four always is

// The frame at the middle of an edge: -Z points away from the board.
Pose edge_frame(const Board& b, Edge edge) {
    switch (edge) {
        case Edge::Left: return translation({-b.half_x, 0, 0}) * rotation(kUp, 90);
        case Edge::Right: return translation({b.half_x, 0, 0}) * rotation(kUp, -90);
        case Edge::Near: return translation({0, 0, b.half_z}) * rotation(kUp, 180);
        default: return translation({0, 0, -b.half_z});
    }
}

// How far it is turned about the normal once it stands upright on the surface.
float turn_of(const Pose& thing) {
    const Vec3 up = thing.rotate(kUp), ahead = thing.rotate({0, 0, -1});
    const float k = 1 + up.y;
    const Vec3 flat = k > 0.01f ? ahead - (up + kUp) * (ahead.y / k) : ahead;  // the shortest way from `up` to the normal
    return std::atan2(-flat.x, -flat.z) * kDegreesPerRadian;
}
}  // namespace

Vec3 edge_middle(const Board& b, Edge edge) { return edge_frame(b, edge).p; }
float edge_half(const Board& b, Edge edge) { return edge == Edge::Left || edge == Edge::Right ? b.half_z : b.half_x; }
float own_turn(const Mount& m) { return !hinged(m) ? 0.0f : m.own == Edge::Left ? 90.0f : m.own == Edge::Right ? -90.0f : m.own == Edge::Far ? 180.0f : 0.0f; }

bool joins(const ControlType& type) { return is_grid(type) || type.behavior == "window"; }

std::optional<Board> board_of(const Placement& c, const ControlTypes& types) {
    const auto type = types.find(c.type);
    if (type == types.end() || !joins(type->second)) return std::nullopt;
    if (!is_grid(type->second)) {  // until it is known what it shows, see Cockpit::fit
        const float size = c.params.value("size", 1.0f), half = c.params.value("width", type->second.params.value("width", 0.5f)) / 2;
        return Board{(half + Board::kFrame) * size, (half * 9 / 16 + Board::kFrame) * size, false, false};
    }
    const Grid g = grid_of(c.params);
    return Board{g.half_x() * g.scale, g.half_z() * g.scale, g.free};
}

Vec3 foot_of(const Placement& c, const Mount& mount, const ControlTypes& types) {
    if (const auto own = board_of(c, types)) return hinged(mount) ? edge_middle(*own, mount.own) : Vec3{};
    return cells_of(c, types).mount * c.params.value("size", 1.0f);
}

Pose hinge_of(const Board& board, const Mount& m) {
    const Pose at = m.edge == Edge::None ? translation({m.x, 0, m.z}) * rotation(kUp, m.turn) : edge_frame(board, m.edge) * translation({m.x, 0, 0});
    return at * rotation({1, 0, 0}, m.angle);
}

Pose mounted(const Board& board, const Mount& m, Vec3 foot) { return hinge_of(board, m) * rotation(kUp, own_turn(m)) * translation(foot * -1.0f); }

std::optional<Found> place_on(const Board& board, const Pose& thing, Vec3 foot, float reach) {
    const Vec3 at = thing.apply(foot);
    if (std::fabs(at.y) > reach || std::fabs(at.x) > board.half_x || std::fabs(at.z) > board.half_z) return std::nullopt;
    return Found{{Edge::None, at.x, at.z, turn_of(thing)}, std::fabs(at.y)};
}

std::optional<Found> join_to(const Board& board, const Board& panel, const Pose& thing, float reach) {
    std::optional<Found> best;
    for (const Edge edge : kEdges) {
        const Pose there = inverse(edge_frame(board, edge)) * thing;
        for (const Edge own : kEdges) {
            const Pose frame = there * edge_frame(panel, own);
            const Vec3 inwards = frame.rotate({0, 0, 1});
            if (inwards.z > 0.3f) continue;  // it lies over the board
            if (frame.rotate({1, 0, 0}).x > -kAlong) continue;  // across it, or upside down: it would be turned round
            const float half = edge_half(board, edge), along = std::clamp(frame.p.x, -half, half), gap = length(frame.p - Vec3{along, 0, 0});
            if (gap > reach) continue;
            reach = gap;
            best = Found{{edge, along, 0, 0, std::clamp(std::atan2(inwards.y, -inwards.z) * kDegreesPerRadian, -kMostAngle, kMostAngle), own}, gap};
        }
    }
    if (best || !board.free) return best;
    const Vec3 up = thing.rotate(kUp), ahead = thing.rotate({0, 0, -1});
    if (up.y > std::cos(kFlat / kDegreesPerRadian)) return place_on(board, thing, {}, reach);
    best = place_on(board, thing, {0, 0, panel.half_z}, reach);
    if (!best) return best;
    // Upright it is the front, not the far edge, that shows which way it looks.
    const float angle = std::atan2(ahead.y, up.y) * kDegreesPerRadian;
    const Vec3 way = std::fabs(angle) < 45 ? ahead : up * (angle > 0 ? -1.0f : 1.0f);
    best->mount.turn = std::atan2(-way.x, -way.z) * kDegreesPerRadian;
    best->mount.angle = std::clamp(angle, -kStands, kStands);
    return best;
}

Mount rounded(Mount m) {
    const auto to = [](float v, float step) { return std::round(v / step) * step; };
    return {m.edge, to(m.x, 0.01f), to(m.z, 0.01f), to(m.turn, 5), to(m.angle, 5), m.own};
}

Mount within(const Board& board, Mount m) {
    const float half = m.edge == Edge::None ? board.half_x : edge_half(board, m.edge);
    m.x = std::clamp(m.x, -half, half);
    m.z = m.edge == Edge::None ? std::clamp(m.z, -board.half_z, board.half_z) : 0;
    m.angle = std::clamp(m.angle, -kMostAngle, kMostAngle);
    return m;
}

Mount free_mount(const Profile& profile, const Placement& on, const std::string& type, const ControlTypes& types) {
    const Board board = *board_of(on, types);
    if (joins(types.at(type))) {
        const auto open = std::find_if(std::begin(kEdges), std::end(kEdges), [&](Edge edge) {
            return std::none_of(profile.controls.begin(), profile.controls.end(), [&](const Placement& o) { return o.board == on.id && o.mount.edge == edge; });
        });
        return {open == std::end(kEdges) ? Edge::Far : *open, 0, 0, 0, kUsualAngle};
    }
    // Circles round what they take, or a stick could not be turned.
    const auto room = [&](const Placement& c) {
        if (const auto own = board_of(c, types)) return std::hypot(own->half_x, own->half_z);
        const Cells size = cells_of(c, types);
        return std::hypot(Grid::kCellX * static_cast<float>(size.columns), Grid::kCellZ * static_cast<float>(size.rows)) / 2;
    };
    Placement fresh;
    fresh.type = type;
    const float own = room(fresh), limit_x = std::max(0.0f, board.half_x - own * 0.7f), limit_z = std::max(0.0f, board.half_z - own * 0.7f);
    Mount best;
    float most = -10;
    constexpr float kStep = 0.05f;
    for (int row = 0; static_cast<float>(row) * kStep <= limit_z; ++row)
        for (int column = 0; static_cast<float>(column) * kStep <= limit_x; ++column)
            for (const float sx : {-1.0f, 1.0f})
                for (const float sz : {1.0f, -1.0f}) {
                    const Mount at{Edge::None, sx * static_cast<float>(column) * kStep, sz * static_cast<float>(row) * kStep};
                    float free = 0;  // or how much it overlaps
                    for (const Placement& o : profile.controls)
                        if (o.board == on.id && o.mount.edge == Edge::None) free = std::min(free, std::hypot(o.mount.x - at.x, o.mount.z - at.z) - own - room(o));
                    if (free > most + 1e-4f) most = free, best = at;
                }
    return best;
}

void settle_on_boards(Profile& profile, const ControlTypes& types) {
    if (types.empty()) return;  // then nobody knows what a panel is
    const auto index = [&](const std::string& id) {
        return static_cast<size_t>(std::find_if(profile.controls.begin(), profile.controls.end(), [&](const Placement& p) { return p.id == id; }) - profile.controls.begin());
    };
    std::vector<int> done(profile.controls.size());  // 1: on the way, so whoever comes here again stands on itself
    const std::function<bool(size_t)> settle = [&](size_t n) {
        Placement& c = profile.controls[n];
        if (done[n]) return done[n] == 2;
        done[n] = 1;
        const bool panel = board_of(c, types).has_value();
        if (!c.panel.empty()) {
            c.board.clear();
            const size_t on = index(c.panel);
            const auto board = on < profile.controls.size() ? board_of(profile.controls[on], types) : std::nullopt;
            // A free panel has no cells, and panels do not go into them.
            if (board && board->carries && (panel || board->free)) {
                const auto now = panel || !settle(on) ? std::nullopt : place_on(*board, inverse(profile.controls[on].pose) * c.pose, foot_of(c, {}, types), 0.02f);
                c.mount = now ? now->mount : free_mount(profile, profile.controls[on], c.type, types);
                c.board = std::exchange(c.panel, "");
                c.slot = {};
            }
        }
        if (!c.board.empty()) {
            const size_t on = index(c.board);
            const auto board = on < profile.controls.size() ? board_of(profile.controls[on], types) : std::nullopt;
            if (board && board->carries && !board->free && !hinged(c.mount) && settle(on)) {  // it has cells now
                if (panel) {
                    c.mount = free_mount(profile, profile.controls[on], c.type, types);
                } else {
                    c.pose = profile.controls[on].pose * mounted(*board, c.mount, foot_of(c, c.mount, types));
                    c.slot = nearest_slot(profile, profile.controls[on], c, types);
                    c.panel = std::exchange(c.board, "");
                    done[n] = 2;
                    return true;
                }
            }
            if (!board || !board->carries || !types.count(c.type) || (hinged(c.mount) && !panel) || !settle(on)) {
                c.board.clear();
            } else {
                c.mount = within(*board, c.mount);
                c.pose = profile.controls[on].pose * mounted(*board, c.mount, foot_of(c, c.mount, types));
            }
        }
        done[n] = 2;
        return true;
    };
    for (size_t n = 0; n < profile.controls.size(); ++n) settle(n);
}

}  // namespace anycockpit

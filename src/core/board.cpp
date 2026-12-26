#include "core/board.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <stdexcept>

#include "core/grid.h"

namespace anycockpit {

namespace {
constexpr Vec3 kUp{0, 1, 0};
constexpr Edge kEdges[] = {Edge::Far, Edge::Left, Edge::Right, Edge::Near};

// The frame at the middle of an edge in that of the surface: -Z points away from the board.
Pose edge_frame(const Board& b, Edge edge) {
    switch (edge) {
        case Edge::Left: return translation({-b.half_x(), 0, 0}) * rotation(kUp, 90);
        case Edge::Right: return translation({b.half_x(), 0, 0}) * rotation(kUp, -90);
        case Edge::Near: return translation({0, 0, b.half_z()}) * rotation(kUp, 180);
        default: return translation({0, 0, -b.half_z()});
    }
}
float edge_half(const Board& b, Edge edge) { return edge == Edge::Left || edge == Edge::Right ? b.half_z() : b.half_x(); }

// How far it is turned about the normal once it stands upright on the surface.
float turn_of(const Pose& on_face) {
    const Vec3 up = on_face.rotate(kUp), ahead = on_face.rotate({0, 0, -1});
    const float k = 1 + up.y;
    const Vec3 flat = k > 0.01f ? ahead - (up + kUp) * (ahead.y / k) : ahead;  // the shortest way from `up` to the normal
    return std::atan2(-flat.x, -flat.z) * kDegreesPerRadian;
}
}  // namespace

Board board_of(const nlohmann::json& params) {
    Board b;
    const std::string form = params.value("form", "table");
    if (form != "table" && form != "plate") throw std::runtime_error("form must be \"table\" or \"plate\"");
    b.hinged = form == "plate";
    b.width = params.value("width_cm", b.width * 100) / 100;
    b.depth = params.value("depth_cm", b.depth * 100) / 100;
    b.angle = b.hinged ? params.value("angle_deg", 45.0f) : 0;
    if (!(b.width >= 0.05f && b.width <= 1.5f) || !(b.depth >= 0.05f && b.depth <= 1.0f)) throw std::runtime_error("a table is 5..150 cm wide and 5..100 cm deep");
    if (!(std::fabs(b.angle) <= 90)) throw std::runtime_error("angle_deg must be -90..90");
    if (params.value("size", 1.0f) != 1) throw std::runtime_error("a table has width_cm and depth_cm instead of size");
    return b;
}

bool is_board(const ControlType& type) { return type.behavior == "board"; }

std::optional<Board> board_of(const Placement& c, const std::map<std::string, ControlType>& types) {
    const auto type = types.find(c.type);
    if (type == types.end() || !is_board(type->second)) return std::nullopt;
    nlohmann::json params = type->second.params;
    params.merge_patch(c.params);
    return board_of(params);
}

Pose mounted(const Board& board, const Mount& m, Vec3 foot) {
    const Pose at = m.edge == Edge::None ? translation({m.x, 0, m.z}) * rotation(kUp, m.turn) : edge_frame(board, m.edge) * translation({m.x, 0, 0});
    return board.face() * at * translation(foot * -1.0f);
}

std::optional<Mount> place_on(const Board& board, const Pose& thing, Vec3 foot, float reach) {
    const Pose on_face = inverse(board.face()) * thing;
    const Vec3 at = on_face.apply(foot);
    if (std::fabs(at.y) > reach || std::fabs(at.x) > board.half_x() || std::fabs(at.z) > board.half_z()) return std::nullopt;
    return Mount{Edge::None, at.x, at.z, turn_of(on_face)};
}

std::optional<Mount> join_to(const Board& board, const Pose& thing, Vec3 hinge, float reach) {
    std::optional<Mount> best;
    for (const Edge edge : kEdges) {
        const Vec3 at = inverse(board.face() * edge_frame(board, edge)).apply(thing.apply(hinge));
        const float half = edge_half(board, edge), along = std::clamp(at.x, -half, half), gap = length(at - Vec3{along, 0, 0});
        if (gap > reach) continue;
        reach = gap;
        best = Mount{edge, along};
    }
    return best;
}

Mount rounded(Mount m) {
    const auto to = [](float v, float step) { return std::round(v / step) * step; };
    return {m.edge, to(m.x, 0.01f), to(m.z, 0.01f), to(m.turn, 5)};
}

Vec3 foot_of(const Placement& c, const ControlType& type) {
    if (is_board(type)) {
        nlohmann::json params = type.params;
        params.merge_patch(c.params);
        return board_of(params).hinge();
    }
    return type.cells.mount * c.params.value("size", 1.0f);
}

Mount free_mount(const Profile& profile, const Placement& on, const std::string& type, const std::map<std::string, ControlType>& types) {
    const Board board = *board_of(on, types);
    const ControlType& t = types.at(type);
    if (is_board(t)) {
        for (const Edge edge : kEdges)
            if (std::none_of(profile.controls.begin(), profile.controls.end(), [&](const Placement& o) { return o.board == on.id && o.mount.edge == edge; })) return {edge};
        return {Edge::Far};
    }
    // Circles round what they take, or a stick could not be turned.
    const auto room = [&](const Placement& c) {
        const Cells size = types.at(c.type).cells;
        if (is_grid(types.at(c.type))) return std::hypot(grid_of(c.params).half_x(), grid_of(c.params).half_z());
        return std::hypot(Grid::kCellX * static_cast<float>(size.columns), Grid::kCellZ * static_cast<float>(size.rows)) / 2;
    };
    Placement fresh;
    fresh.type = type;
    const float own = room(fresh), limit_x = std::max(0.0f, board.half_x() - own * 0.7f), limit_z = std::max(0.0f, board.half_z() - own * 0.7f);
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

void settle_on_boards(Profile& profile, const std::map<std::string, ControlType>& types) {
    if (types.empty()) return;  // then nobody knows what a board is
    const auto index = [&](const std::string& id) {
        return static_cast<size_t>(std::find_if(profile.controls.begin(), profile.controls.end(), [&](const Placement& p) { return p.id == id; }) - profile.controls.begin());
    };
    std::vector<int> done(profile.controls.size());  // 1: on the way, so whoever comes here again stands on itself
    const std::function<bool(size_t)> settle = [&](size_t n) {
        Placement& c = profile.controls[n];
        if (done[n]) return done[n] == 2;
        done[n] = 1;
        if (const auto own = types.find(c.type); own != types.end() && is_board(own->second)) c.panel.clear();
        if (!c.panel.empty()) c.board.clear();
        if (!c.board.empty()) {
            const size_t on = index(c.board);
            const auto type = types.find(c.type);
            const auto board = on < profile.controls.size() ? board_of(profile.controls[on], types) : std::nullopt;
            const bool flat = type != types.end() && is_board(type->second) && !board_of(c, types)->hinged;  // a table lies on nothing, it is only joined
            if (!board || type == types.end() || (c.mount.edge != Edge::None && !is_board(type->second)) || (c.mount.edge == Edge::None && flat) || !settle(on)) {
                c.board.clear();
            } else {
                Mount& m = c.mount;
                const float half = m.edge == Edge::None ? board->half_x() : edge_half(*board, m.edge);
                m.x = std::clamp(m.x, -half, half);
                m.z = m.edge == Edge::None ? std::clamp(m.z, -board->half_z(), board->half_z()) : 0;
                c.pose = profile.controls[on].pose * mounted(*board, m, foot_of(c, type->second));
            }
        }
        done[n] = 2;
        return true;
    };
    for (size_t n = 0; n < profile.controls.size(); ++n) settle(n);
}

}  // namespace anycockpit

#include "editor/unfold.h"

#include <algorithm>
#include <cmath>

namespace anycockpit {

namespace {

constexpr float kFar = 0.36f;  // metres: directions from the head become places on a sheet at this distance. Nearer than an arm: less is empty
constexpr float kGap = 18, kStrip = 50, kInside = 12;

struct Block {  // what moves as one: a panel with all that is on it, or a single control
    std::vector<Figure> figures;
    Figure whole;
    void move(float x, float y) {
        whole.x += x, whole.y += y;
        for (Figure& f : figures) f.x += x, f.y += y, f.mid_x += x, f.mid_y += y;
    }
};

Figure around(float x, float y, Size2 size, const std::string& id) { return {id, x - size.w / 2, y - size.h / 2, size.w, size.h, false, x, y, x, y}; }

// Pushes them apart along the shorter way until none covers another.
template <typename Of, typename Move>
void part(size_t count, float gap, const Of& of, const Move& move) {
    bool again = true;
    for (int turn = 0; again && turn < 2000; ++turn) {
        again = false;
        const float share = turn < 1000 ? 0.5f : 1.0f;  // two that push each other to and fro: from now on only the later one gives way
        for (size_t a = 0; a < count; ++a)
            for (size_t b = a + 1; b < count; ++b) {
                const Figure &p = of(a), &q = of(b);
                const float dx = q.x + q.w / 2 - p.x - p.w / 2, dy = q.y + q.h / 2 - p.y - p.h / 2;
                const float over_x = (p.w + q.w) / 2 + gap - std::fabs(dx), over_y = (p.h + q.h) / 2 + gap - std::fabs(dy);
                if (over_x <= 0.01f || over_y <= 0.01f) continue;
                again = true;
                const bool sideways = turn < 1000 && over_x < over_y;
                const float x = sideways ? std::copysign(over_x + 0.02f, dx) : 0, y = sideways ? 0 : turn < 1000 ? std::copysign(over_y + 0.02f, dy) : over_y + 0.02f;
                if (share < 1) move(a, -x * share, -y * share);
                move(b, x * share, y * share);
            }
    }
}

// Strips where nothing is become narrow, along x or y.
void close_up(std::vector<Block>& blocks, float Figure::*at, float Figure::*size) {
    std::vector<Block*> order;
    for (Block& b : blocks) order.push_back(&b);
    std::stable_sort(order.begin(), order.end(), [&](const Block* a, const Block* b) { return a->whole.*at < b->whole.*at; });
    float end = 0, shift = 0;
    for (size_t n = 0; n < order.size(); ++n) {
        const Figure f = order[n]->whole;  // where it was, as `end`
        if (n > 0) shift += std::max(0.0f, f.*at - end - kStrip);
        end = n > 0 ? std::max(end, f.*at + f.*size) : f.*at + f.*size;
        order[n]->move(at == &Figure::x ? -shift : 0, at == &Figure::y ? -shift : 0);
    }
}

}  // namespace

Direction direction(float x, float y) { return {x / kFar / kUnfoldedMetre, y / kFar / kUnfoldedMetre}; }

Unfolded unfold(const Profile& profile, const ControlTypes& types, const std::map<std::string, Size2>& least) {
    const auto needs = [&](const std::string& id) {
        const auto known = least.find(id);
        return known == least.end() ? Size2{} : known->second;
    };
    std::vector<Block> blocks;
    std::map<std::string, Vec3> middles;  // of the panels, as they would lie: x and z
    // With everything on it, and after it the panels at its edges.
    const auto add = [&](const auto& self, const Placement& p, Vec3 at, bool turned, int deep) -> void {
        const auto board = board_of(p, types);
        Block block;
        if (!board) {
            block.whole = around(at.x, at.z, needs(p.id), p.id);
            block.figures = {block.whole};
            blocks.push_back(std::move(block));
            return;
        }
        Size2 size{board->half_x * 2 * kUnfoldedMetre, board->half_z * 2 * kUnfoldedMetre};
        if (turned) std::swap(size.w, size.h);
        block.whole = around(at.x, at.z, size, p.id);
        block.whole.board = true, block.whole.turned = turned;
        std::vector<Figure> loose;
        std::vector<const Placement*> joined;
        for (const Placement& c : profile.controls) {
            if (c.panel == p.id) {
                const Grid grid = grid_of(p.params);
                const Cells cells = cells_of(c, types);
                const Vec3 first = grid.cell(c.slot);
                const float unit = kUnfoldedMetre * grid.scale;
                block.figures.push_back({c.id, at.x + (first.x - Grid::kCellX / 2) * unit, at.z + (first.z - Grid::kCellZ / 2) * unit,
                                         static_cast<float>(cells.columns) * Grid::kCellX * unit, static_cast<float>(cells.rows) * Grid::kCellZ * unit});
            } else if (c.board == p.id && deep < 20) {
                if (board_of(c, types)) {
                    joined.push_back(&c);
                    continue;
                }
                const Vec3 stands = mounted(*board, c.mount, foot_of(c, c.mount, types)).p;
                loose.push_back(around(at.x + stands.x * kUnfoldedMetre, at.z + stands.z * kUnfoldedMetre, needs(c.id), c.id));
            }
        }
        part(loose.size(), kInside, [&](size_t n) -> const Figure& { return loose[n]; }, [&](size_t n, float x, float y) { loose[n].x += x, loose[n].y += y, loose[n].mid_x += x, loose[n].mid_y += y; });
        block.figures.insert(block.figures.end(), loose.begin(), loose.end());
        Figure& w = block.whole;
        for (const Figure& f : block.figures) {
            const float right = std::max(w.right(), f.right() + kInside), bottom = std::max(w.bottom(), f.bottom() + kInside);
            w.x = std::min(w.x, f.x - kInside), w.y = std::min(w.y, f.y - kInside);
            w.w = right - w.x, w.h = bottom - w.y;
        }
        const Size2 title = needs(p.id);
        w.w = std::max(w.w, title.w), w.h += kBoardTitle, w.y -= kBoardTitle;
        if (w.h < title.h) w.h = title.h;
        block.figures.insert(block.figures.begin(), w);
        blocks.push_back(std::move(block));
        for (const Placement* c : joined) {
            Mount flat = c->mount;
            const bool side = std::fabs(std::remainder(own_turn(flat) + flat.turn, 180.0f)) > 45;
            flat.angle = 0;
            const Vec3 off = mounted(*board, flat, foot_of(*c, flat, types)).p * kUnfoldedMetre;
            self(self, *c, turned ? Vec3{at.x - off.z, 0, at.z + off.x} : at + off, turned != side, deep + 1);
        }
    };
    const auto fixed = [&](const Placement& p) { return find_control(profile, !p.panel.empty() ? p.panel : p.board) != nullptr; };
    for (const Placement& p : profile.controls) {
        if (fixed(p)) continue;
        const Vec3 v = p.pose.p;
        const float level = std::hypot(v.x, v.z);
        const float side = level < 0.02f ? 0 : std::atan2(v.x, -v.z), down = std::atan2(-v.y, std::max(level, 0.02f));
        add(add, p, {side * kFar * kUnfoldedMetre, 0, down * kFar * kUnfoldedMetre}, false, 0);
    }
    part(blocks.size(), kGap, [&](size_t n) -> const Figure& { return blocks[n].whole; }, [&](size_t n, float x, float y) { blocks[n].move(x, y); });

    close_up(blocks, &Figure::x, &Figure::w);
    close_up(blocks, &Figure::y, &Figure::h);

    Unfolded all;
    if (blocks.empty()) return all;
    float left = blocks.front().whole.x, top = blocks.front().whole.y;
    for (const Block& b : blocks) left = std::min(left, b.whole.x), top = std::min(top, b.whole.y);
    for (Block& b : blocks) {
        b.move(-left, -top);
        all.width = std::max(all.width, b.whole.right()), all.height = std::max(all.height, b.whole.bottom());
        all.figures.insert(all.figures.end(), b.figures.begin(), b.figures.end());
    }
    return all;
}

}  // namespace anycockpit

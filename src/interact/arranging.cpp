// The cockpit while it is arranged: taking controls and panels, putting them into cells and onto each other, stretching.
#include "interact/cockpit.h"

#include <algorithm>
#include <cmath>

#include "controls/size.h"
#include "core/grid.h"

namespace anycockpit {

namespace {
constexpr float kSpot = 0.024f, kCellReach = 0.065f;  // the second is more than the way to a neighbouring cell
constexpr float kOnBoard = 0.05f, kAtEdge = 0.07f;  // metres to the surface and to the edge of a board
constexpr float kSurface = 0.06f;  // between the places where a free panel can be taken
constexpr float kAtHinge = 0.05f;  // a hand so near to the joint turns the panel by the wrist
constexpr float kEdgeIn = 0.02f, kEdgeOut = 0.06f, kEdgeOver = 0.08f;  // from the edge of a panel to a hand that stretches it
}  // namespace

bool Cockpit::occupied(int panel, Slot slot, Cells size, int except) const {
    for (size_t n = 0; n < instances_.size(); ++n) {
        const Instance& i = instances_[n];
        if (static_cast<int>(n) != except && i.panel == panel && overlap(slot, size, i.slot, i.type.cells)) return true;
    }
    return false;
}

std::vector<Cockpit::Spot> Cockpit::spots(int n) const {
    const Instance& i = instances_[n];
    if (const GripPoint bar = i.control->carry_bar(); bar.radius > 0) {
        // A window also at its corners and sides, so that it can be stretched.
        std::vector<Spot> all{{bar.center, bar.radius}};
        if (const auto half = stretchable(n))
            for (const float x : {-1.0f, 1.0f})
                for (const float z : {-1.0f, 0.0f, 1.0f}) all.push_back({Vec3{x * half->x, 0, z * half->z} * (1 / i.whole), kSpot, 0.03f});
        return all;
    }
    if (!is_grid(i.type)) return {{i.type.center, i.type.radius * 0.6f}};
    Grid g = grid_of(i.params);
    g.joined = i.on >= 0 && hinged(i.mount);
    std::vector<Spot> all;
    for (const float x : {-1.0f, 0.0f, 1.0f}) all.push_back({g.handle() + Vec3{x * g.handle_half(), 0, 0}, kSpot});
    for (int row = 0; !g.free && row < g.rows; ++row)
        for (int column = 0; column < g.columns; ++column)
            if (!occupied(n, {column, row}, {})) all.push_back({g.cell({column, row}), kSpot});
    if (g.free) {  // all of the surface, but what stands there goes first
        const int columns = std::max(1, static_cast<int>(g.width / kSurface)), rows = std::max(1, static_cast<int>(g.depth / kSurface));
        for (int row = 0; row < rows; ++row)
            for (int column = 0; column < columns; ++column)
                all.push_back({{g.width * ((static_cast<float>(column) + 0.5f) / static_cast<float>(columns) - 0.5f), 0, g.depth * ((static_cast<float>(row) + 0.5f) / static_cast<float>(rows) - 0.5f)}, kSpot, 0.03f});
    }
    return all;
}

std::vector<int> Cockpit::take_moved() {
    if (!moved_.empty())
        for (const Hand& h : hands_)
            if (h.moving >= 0) moved_.push_back(h.moving);
    return std::exchange(moved_, {});
}

int Cockpit::carrier(int n) const { return instances_[n].panel >= 0 ? instances_[n].panel : instances_[n].on; }

int Cockpit::whole(int n) const {
    for (int left = static_cast<int>(instances_.size()); carrier(n) >= 0 && left > 0; --left) n = carrier(n);
    return n;
}

// What this hand would take there. If the other hand has the whole of it, a single part, else the whole.
int Cockpit::within_reach(Vec3 palm, int hand) const {
    const int held = hands_[1 - hand].moving;
    int best = -1;
    float smallest = 0.06f;
    for (int n = 0; n < static_cast<int>(instances_.size()); ++n) {
        const int takes = held >= 0 && stands_on(n, held) ? n : whole(n);
        if (takes == held) continue;
        for (const Spot& s : spots(n)) {
            const float gap = length(world(instances_[n]).apply(s.at) - palm) - s.radius + s.behind;
            if (gap >= smallest) continue;
            best = takes;
            smallest = gap;
        }
    }
    return best;
}

std::optional<Vec3> Cockpit::stretchable(int n) const {
    const Instance& i = instances_[n];
    if (i.board) return Vec3{i.board->half_x, 0, i.board->half_z};
    constexpr size_t kMany = 6;  // keys all over it, as on a keyboard
    const auto& pads = i.control->pads();
    if (pads.size() < kMany || i.type.params.contains("head")) return std::nullopt;
    Vec3 half;
    for (const Pad& p : pads) half = {std::max(half.x, std::fabs(p.center.x) + p.half_x), 0, std::max(half.z, std::fabs(p.center.z) + p.half_z)};
    return half * i.whole;
}

bool Cockpit::at_edge(int n, Vec3 palm) const {
    const auto half = stretchable(n);
    if (!half) return false;
    const Vec3 at = inverse(rigid(world(instances_[n]))).apply(palm);
    const float out = std::max(std::fabs(at.x) - half->x, std::fabs(at.z) - half->z);
    return std::fabs(at.y) < kEdgeOver && out > -kEdgeIn && out < kEdgeOut;
}

void Cockpit::start_stretch(int n) {
    Instance& i = instances_[n];
    i.panel = i.on = -1;  // it may have settled somewhere on the way
    i.mount = {};
    if (i.board) i.foot = {}, i.control->join(std::nullopt);
    const Pose to_seat = inverse(seat_);
    const Vec3 a = to_seat.apply(hands_[0].palm->p), b = to_seat.apply(hands_[1].palm->p);
    stretch_ = {n, std::max(length(b - a), 0.05f), i.size, inverse(rigid(i.pose)).rotate((a + b) * 0.5f - i.pose.p)};
    selected_ = n;
}

// It keeps its tilt, so that it can be put exactly over something: only the size changes and the place between the hands.
void Cockpit::stretch(int hand) {
    Instance& i = instances_[stretch_.instance];
    const Pose to_seat = inverse(seat_);
    const Vec3 a = to_seat.apply(hands_[0].palm->p), b = to_seat.apply(hands_[1].palm->p);
    const SizeRange range = size_range(i.params, i.type.params);
    const float step = snap_ ? 0.05f : 0.01f, wanted = std::clamp(stretch_.size * length(b - a) / stretch_.apart, range.low, range.high);
    const float size = std::round(std::clamp(std::round(wanted / step) * step, range.low, range.high) * 100) / 100;
    if (size != i.size) {
        set_size(stretch_.instance, size);
        for (Hand& h : hands_) h.haptic = strongest(h.haptic, haptic::step(0.3f));
    }
    i.pose.p = (a + b) * 0.5f - i.pose.rotate(stretch_.middle * (size / stretch_.size));
    carry(stretch_.instance);
    hands_[hand].near_control = hands_[1 - hand].near_control = i.reachable = true;
}

void Cockpit::end_stretch() {
    if (stretch_.instance < 0) return;
    moved_.push_back(stretch_.instance);
    stretch_ = {};
    for (Hand& h : hands_) h.moving = -1, h.haptic = strongest(h.haptic, haptic::kLetGo);  // the other one is not to shift it any more
}

void Cockpit::set_size(int n, float size) {
    const auto put = [size](Instance& i) {
        const float by = size / i.size;
        i.size = i.whole = size, i.base = {size, size, size};
        i.type.radius *= by;
        if (i.board) i.board->half_x *= by, i.board->half_z *= by;
    };
    put(instances_[n]);
    if (!is_grid(instances_[n].type)) return;
    instances_[n].params["size"] = size;  // this is where the cells get it from
    for (Instance& o : instances_)
        if (o.panel == n && !o.type.params.contains("head")) put(o);  // a handle is made anew once it is let go
}

int Cockpit::aimed_at(const Pose& aim) const {
    const Vec3 direction = aim.rotate({0, 0, -1});
    int best = -1;
    float nearest = 3;
    for (int n = 0; n < static_cast<int>(instances_.size()); ++n)
        for (const Spot& s : spots(n)) {
            const Vec3 to = world(instances_[n]).apply(s.at) - aim.p;
            const float along = dot(to, direction);
            if (along <= 0 || along + s.behind >= nearest || length(to - direction * along) > s.radius) continue;
            best = n;
            nearest = along + s.behind;
        }
    return best;
}

// A control held over free cells jumps into them.
void Cockpit::drop_into_cell(int n, const Pose& wanted) {
    Instance& i = instances_[n];
    i.panel = -1;
    if (is_grid(i.type) || !behavior(i.type.behavior).on_panels) return;
    const Cells size = i.type.cells;
    float nearest = kCellReach;
    for (int k = 0; k < static_cast<int>(instances_.size()); ++k) {
        if (!is_grid(instances_[k].type)) continue;
        const Grid g = grid_of(instances_[k].params);
        for (int row = 0; !g.free && row + size.rows <= g.rows; ++row)
            for (int column = 0; column + size.columns <= g.columns; ++column) {
                const Pose place = instances_[k].pose * g.place({column, row}, size);
                const float gap = length(place.p - wanted.p);
                if (gap >= nearest || occupied(k, {column, row}, size, n)) continue;
                nearest = gap;
                i.panel = k;
                i.slot = {column, row};
                i.pose = place;
            }
    }
}

bool Cockpit::stands_on(int n, int other) const {
    for (int on = carrier(n), left = static_cast<int>(instances_.size()); on >= 0 && left > 0; on = carrier(on), --left)
        if (on == other) return true;
    return false;
}

int Cockpit::depth(int n) const {
    int depth = 0;
    for (int on = instances_[n].on; on >= 0 && depth < static_cast<int>(instances_.size()); on = instances_[on].on) ++depth;
    return depth;
}

// A window has the shape of what it shows.
void Cockpit::measure(Instance& i) {
    const auto screen = i.control->screen();
    if (!screen || !i.board) return;
    i.board->half_x = (screen->half_x + Board::kFrame) * i.whole, i.board->half_z = (screen->half_z + Board::kFrame) * i.whole;
    if (i.foot.z != 0) i.foot.z = i.board->half_z;
}

void Cockpit::carry(int n) {
    const Instance& i = instances_[n];
    for (size_t k = 0; k < instances_.size(); ++k) {
        Instance& o = instances_[k];
        if (o.panel == n) o.pose = i.pose * grid_of(i.params).place(o.slot, o.type.cells);
        else if (i.board && o.on == n && static_cast<int>(k) != n) o.pose = i.pose * mounted(*i.board, o.mount, o.foot), carry(static_cast<int>(k));
    }
}

// What is held close over a free panel stands on it, and the edge of a panel jumps to that of another one.
bool Cockpit::drop_on_board(int n, const Pose& wanted, bool may_join) {
    Instance& i = instances_[n];
    i.on = -1;
    if (i.panel >= 0) return false;
    int later = -1;  // what the other hand took after this
    for (int hand = 0; hand < 2; ++hand)
        if (hands_[hand].moving == n && hands_[hand].first) later = hands_[1 - hand].moving;
    float nearest = kAtEdge;
    bool close = false;
    for (int k = 0; k < static_cast<int>(instances_.size()); ++k) {
        const Instance& o = instances_[k];
        if (k == n || !o.board || !o.board->carries || stands_on(k, n) || (later >= 0 && whole(k) == later)) continue;
        const Pose there = inverse(o.pose) * wanted;
        const auto found = i.board ? join_to(*o.board, *i.board, there, kAtEdge) : o.board->free ? place_on(*o.board, there, i.foot, kOnBoard) : std::nullopt;
        if (!found || found->gap >= nearest) continue;
        nearest = found->gap;
        close = true;
        if (!may_join) continue;
        i.on = k;
        i.mount = snap_ ? rounded(found->mount) : found->mount;
    }
    if (i.board) {
        const bool joined = i.on >= 0 && hinged(i.mount);
        i.foot = joined ? Vec3{0, 0, i.board->half_z} : Vec3{};
        i.control->join(joined ? std::optional(i.mount.angle) : std::nullopt);
        i.type.radius = i.control->radius() * i.whole;
    }
    if (i.on >= 0) i.pose = instances_[i.on].pose * mounted(*instances_[i.on].board, i.mount, i.foot);
    return close;
}

// The panel follows the hand like a door: about its joint, and along the edge.
void Cockpit::turn_joint(int hand, const Pose& palm) {
    Hand& h = hands_[hand];
    Instance& i = instances_[h.moving];
    const Instance& on = instances_[i.on];
    Mount flat = h.hinge_was;
    flat.angle = 0;
    const Pose at = inverse(on.pose * mounted(*on.board, flat, {})) * palm, turned = at * inverse(h.hinge_from);
    const auto angle = [](Vec3 v) { return std::atan2(v.y, -v.z) * kDegreesPerRadian; };
    const Vec3 was = h.hinge_from.p;
    const bool wrist = std::hypot(was.y, was.z) < kAtHinge;
    Mount m = h.hinge_was;
    m.angle += wrist ? std::atan2(turned.m[2][1], turned.m[1][1]) * kDegreesPerRadian : std::remainder(angle(at.p) - angle(was), 360.0f);
    if (m.edge != Edge::None) m.x += at.p.x - was.x;
    m = within(*on.board, snap_ ? rounded(m) : m);
    if (m == i.mount) return;
    if (snap_) h.haptic = strongest(h.haptic, haptic::step(0.3f));
    i.mount = m;
    i.control->join(m.angle);
    i.type.radius = i.control->radius() * i.whole;
    i.pose = on.pose * mounted(*on.board, m, i.foot);
}

bool Cockpit::read_trigger(int hand, const HandFrame& f) {
    Hand& h = hands_[hand];
    const bool was = std::exchange(h.trigger, f.state.trigger > (h.trigger ? 0.4f : 0.6f));
    return h.trigger && !was;
}

void Cockpit::edit(int hand, const HandFrame& f, bool squeezed) {
    Hand& h = hands_[hand];
    const Pose palm = inverse(seat_) * f.state.palm;
    if (stretch_.instance >= 0) {
        if (!h.latch.held()) end_stretch();
        else if (hand == 1) stretch(hand);  // now both are known
        return;
    }
    if (h.moving >= 0) {
        Instance& i = instances_[h.moving];
        const bool clicked = read_trigger(hand, f);
        if (!h.latch.held()) {
            moved_.push_back(std::exchange(h.moving, -1));
            h.haptic = haptic::kLetGo;
            return;
        }
        if (clicked && i.board && i.on >= 0) {
            h.turning = false, h.loose = true;
            h.grabbed = inverse(palm) * i.pose;
            h.haptic = strongest(h.haptic, haptic::kRelease);
        }
        if (h.turning) {
            turn_joint(hand, palm);
            carry(h.moving);
            return;
        }
        const Vec3 before = i.pose.p;
        const Pose wanted = palm * h.grabbed;
        const int panel = i.panel;
        const Slot slot = i.slot;
        const int on = i.on;
        const Edge edge = i.mount.edge;
        i.pose = snap_ && !i.follows() ? snapped(wanted) : wanted;
        drop_into_cell(h.moving, wanted);
        h.loose = drop_on_board(h.moving, wanted, !h.loose) && h.loose;
        if (i.on >= 0 && (i.on != on || i.mount.edge != edge)) h.haptic = strongest(h.haptic, haptic::kPress);
        if (i.panel >= 0 && (i.panel != panel || i.slot.column != slot.column || i.slot.row != slot.row)) h.haptic = strongest(h.haptic, haptic::kPress);
        else if (snap_ && length(i.pose.p - before) > 0.001f) h.haptic = strongest(h.haptic, haptic::step(0.2f));
        carry(h.moving);
        return;
    }
    const int target = within_reach(f.state.palm.p, hand), held = hands_[1 - hand].moving;
    // What is in a cell there can be taken from inside the panel, but what just stands at the edge could not be taken otherwise.
    if (held >= 0 && hands_[1 - hand].palm && !hands_[1 - hand].turning && (target < 0 || carrier(target) < 0 || instances_[target].panel >= 0) && at_edge(held, f.state.palm.p)) {
        instances_[held].reachable = h.near_control = true;
        if (squeezed) {
            unpress(hand);
            start_stretch(held);
            h.haptic = hands_[1 - hand].haptic = haptic::kGrab;
        }
        return;
    }
    if (target >= 0)  // all that would move lights up
        for (int n = 0; n < static_cast<int>(instances_.size()); ++n)
            if (n == target || stands_on(n, target)) instances_[n].reachable = true;
    if (squeezed && target >= 0) {
        unpress(hand);
        h.moving = selected_ = target;
        Instance& i = instances_[target];
        if (i.seat) i.pose = inverse(seat_) * *i.seat * i.pose, i.seat.reset();  // the editor gives it a new one
        h.grabbed = inverse(palm) * i.pose;
        h.loose = false;
        h.first = hands_[1 - hand].moving < 0;
        h.trigger = f.state.trigger > 0.4f;
        h.turning = i.board && i.on >= 0 && hinged(i.mount);
        if (h.turning) {
            Mount flat = h.hinge_was = i.mount;
            flat.angle = 0;
            h.hinge_from = inverse(instances_[i.on].pose * mounted(*instances_[i.on].board, flat, {})) * palm;
        }
        h.haptic = haptic::kGrab;
        return;
    }
    point(hand, f);
    if (h.clicked && h.pointer.instance < 0) {
        if (const int aimed = aimed_at(f.aim); aimed >= 0) {
            selected_ = aimed;
            h.haptic = strongest(h.haptic, haptic::kPress);
        }
    }
}

}  // namespace anycockpit

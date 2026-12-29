#include "interact/cockpit.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "controls/size.h"
#include "core/grid.h"

namespace anycockpit {

namespace {
// Short dropouts (tracking glitches, SteamVR switching input priority) must not drop the stick.
constexpr float kLostTolerance = 0.25f, kBareLostTolerance = 0.8f;  // cameras lose a hand more often than a controller
constexpr float kBarReach = 0.06f;   // metres from the palm to the bar of the menu
constexpr float kHideAfter = 0.3f;  // buttons still down when a control is let go must not reach the game
constexpr float kPedalFree = 0.05f;
constexpr float kFullSink = 1;  // metres, i.e. to the end of any travel
constexpr float kRests = 0.07f, kLeaves = 0.10f;  // metres from the palm to the handle of a real joystick
constexpr float kMovedRoom = 0.5f, kTurnedRoom = 0.87f;  // metres; the cosine of 30 degrees
constexpr float kRayLength = 1.5f;
constexpr float kFingerNear = 0.05f;     // the finger takes over from the ray
constexpr float kFingerRelease = 0.003f;  // above the surface
constexpr float kFingerSlip = 0.006f;     // sideways while pressed
constexpr float kFingerGap = 0.0015f;     // a finger that comes down between two keys presses the nearer one

bool inside(const Pad& p, Vec3 v, float margin) {
    return std::fabs(v.x - p.center.x) <= p.half_x + margin && std::fabs(v.z - p.center.z) <= p.half_z + margin;
}
}

Cockpit::Cockpit(const Profile& profile, std::map<std::string, ControlType> types) : types_(std::move(types)) { apply(profile); }

void Cockpit::apply(const Profile& profile) {
    std::vector<Instance> fresh;
    std::vector<int> kept;  // index of the present instance whose control is taken over, or -1
    for (const Placement& p : profile.controls) {
        const auto type = types_.find(p.type);
        if (type == types_.end()) throw std::runtime_error("'" + p.id + "': unknown control type '" + p.type + "'");
        Instance i;
        i.id = p.id;
        i.type = type->second;
        i.params = p.params;
        i.pose = p.pose;
        Sized now;
        try {
            i.size = size_of(p, profile.controls);
            now = sized(all_params(i.type, p.params), i.size);
        } catch (const std::exception& e) {
            throw std::runtime_error("'" + p.id + "': " + e.what());
        }
        i.whole = now.whole, i.base = now.base, i.shift = now.shift;
        const auto same = std::find_if(instances_.begin(), instances_.end(), [&](const Instance& o) {
            return o.id == p.id && o.type.type == p.type && o.params == p.params && o.size == i.size;
        });
        kept.push_back(same == instances_.end() ? -1 : static_cast<int>(same - instances_.begin()));
        if (kept.back() < 0) {
            try {
                i.follow = follow_from(p.params);
                if (i.follows()) now.params["centre_lock_deg"] = now.params["middle_zone"] = 0;  // it stands just where the real one does
                i.control = make_control(i.type.behavior, now.params);
                const auto can = i.control->followers();
                std::erase_if(i.follow.sources, [&](const auto& s) { return std::find(can.begin(), can.end(), s.first) == can.end(); });
            } catch (const std::exception& e) {
                throw std::runtime_error("'" + p.id + "': " + e.what());
            }
        }
        fresh.push_back(std::move(i));
    }
    for (int hand = 0; hand < 2; ++hand) {
        release(hand);
        // What a hand is moving stays in it, if nothing else has changed about its place.
        if (int& moving = hands_[hand].moving; moving >= 0) {
            const Instance& was = instances_[moving];
            const auto now = std::find_if(fresh.begin(), fresh.end(), [&](const Instance& o) { return o.id == was.id && o.type.type == was.type.type; });
            moving = now == fresh.end() ? -1 : static_cast<int>(now - fresh.begin());
            if (int& part = hands_[hand].part; part >= 0) {
                const auto there = std::find_if(fresh.begin(), fresh.end(), [&](const Instance& o) { return o.id == instances_[part].id; });
                part = there == fresh.end() || there->on < 0 ? -1 : static_cast<int>(there - fresh.begin());
            }
            hands_[hand].dock.reset();
            if (moving >= 0 && hands_[hand].turning && (now->on < 0 || !hinged(now->mount) || fresh[now->on].id != instances_[was.on].id)) moving = -1;
        }
        if (hands_[hand].pointer.instance != kMenu) unpress(hand);
    }
    const std::string selected = selected_ >= 0 ? instances_[selected_].id : "";
    for (size_t n = 0; n < fresh.size(); ++n)
        if (kept[n] >= 0) fresh[n].control = std::move(instances_[kept[n]].control), fresh[n].follow = instances_[kept[n]].follow;
    const auto panel_called = [&](const std::string& id) {
        const auto found = std::find_if(fresh.begin(), fresh.end(), [&](const Instance& o) { return o.id == id && is_grid(o.type); });
        return found == fresh.end() ? -1 : static_cast<int>(found - fresh.begin());
    };
    for (size_t n = 0; n < fresh.size(); ++n) {
        fresh[n].control->join(!profile.controls[n].board.empty() && hinged(profile.controls[n].mount) ? std::optional(profile.controls[n].mount.angle) : std::nullopt, profile.controls[n].mount.own);
        if (const float r = fresh[n].control->radius(); r > 0) fresh[n].type.radius = r;
        fresh[n].type.radius = fresh[n].type.radius * std::max(fresh[n].whole, fresh[n].whole == 1 ? fresh[n].base.x : 0.0f) + length(fresh[n].shift);
        const Placement& p = profile.controls[n];
        fresh[n].board = board_of(p, types_);
        fresh[n].foot = foot_of(p, p.mount, types_);
        if (!p.board.empty()) {
            if (const int on = panel_called(p.board); on >= 0) fresh[n].on = on, fresh[n].mount = p.mount;
        }
        measure(fresh[n]);
        if (fresh[n].on >= 0 && !fresh[n].board.value_or(Board{}).carries) fresh[n].pose = profile.controls[fresh[n].on].pose * mounted(*board_of(profile.controls[fresh[n].on], types_), fresh[n].mount, fresh[n].foot);
        if (p.panel.empty()) continue;
        const int panel = panel_called(p.panel);
        if (panel < 0) continue;
        fresh[n].panel = panel;
        fresh[n].slot = p.slot;
    }
    instances_ = std::move(fresh);
    stretch_ = {};
    for (Instance& i : instances_) settle(i);
    hide_both_ = profile.hide_both_controllers;
    selected_ = used_ = -1;
    moved_.clear();
    for (size_t n = 0; n < instances_.size(); ++n)
        if (instances_[n].id == selected) selected_ = static_cast<int>(n);
}

void Cockpit::fit(int n, float aspect) {
    Instance& i = instances_[static_cast<size_t>(n)];
    i.control->fit(aspect);
    if (const float r = i.control->radius(); r > 0) i.type.radius = r * i.whole;
    if (!i.board) return;
    const Board was = *i.board;
    measure(i);
    if (i.on >= 0 && (i.board->half_z != was.half_z || i.board->half_x != was.half_x)) i.pose = instances_[i.on].pose * mounted(*instances_[i.on].board, i.mount, i.foot);
}

void Cockpit::set_editing(bool on) {
    if (on != editing_)
        for (int hand = 0; hand < 2; ++hand) {
            release(hand);
            hands_[hand].moving = -1;
            stretch_ = {};
            if (hands_[hand].pointer.instance != kMenu) unpress(hand);
        }
    editing_ = on;
}

void Cockpit::set_menu(IControl* menu, const Pose& world, int carrier, bool open) {
    if (menu != menu_)
        for (int hand = 0; hand < 2; ++hand)
            if (hands_[hand].pointer.instance == kMenu) unpress(hand);
    menu_ = menu;
    menu_pose_ = world;
    menu_carrier_ = carrier;
    menu_open_ = open;
    if (!menu_open()) carrying_ = -1;
}

bool Cockpit::carry_menu(int hand, const HandFrame& f, bool squeezed) {
    Hand& h = hands_[hand];
    if (carrying_ == hand) {
        h.near_control = true;
        if (h.latch.held()) {
            carried_to_ = f.state.palm.p + bar_from_palm_;
            return true;
        }
        carrying_ = -1;
        h.haptic = strongest(h.haptic, haptic::kLetGo);
        return false;
    }
    if (!menu_open() || carrying_ >= 0 || h.holding >= 0 || h.moving >= 0 || h.pinching >= 0 || h.pointer.pressed) return false;
    const Vec3 palm = inverse(menu_pose_).apply(f.state.palm.p), along = bar_to_ - bar_from_;
    const float whole = dot(along, along);
    if (whole <= 0) return false;
    const float gap = length(palm - (bar_from_ + along * std::clamp(dot(palm - bar_from_, along) / whole, 0.0f, 1.0f)));
    if (gap > kBarReach) return false;
    if (const int other = editing_ ? -1 : nearest(f.state.palm.p, hand); other >= 0) {  // a control that is closer goes first
        const Vec3 at = inverse(world(instances_[other])).apply(f.state.palm.p);
        if (length(instances_[other].control->grip_near(at, hand).center - at) * instances_[other].whole < gap) return false;
    }
    bar_near_ = h.near_control = true;
    if (!squeezed) return false;
    unpress(hand);
    h.had_tip = false;
    carrying_ = hand;
    carried_to_ = menu_pose_.apply((bar_from_ + bar_to_) * 0.5f);
    bar_from_palm_ = carried_to_ - f.state.palm.p;
    h.haptic = strongest(h.haptic, haptic::kGrab);
    return true;
}

void Cockpit::seat(const Pose& head) {
    seat_ = rotation({0, 1, 0}, -attitude(head).heading);
    seat_.p = head.p;
    for (Instance& i : instances_) settle(i);
}

// A real joystick stays where it is when the cockpit is put in front of the player. But after a jump of the whole room its place
// says nothing any more, then it goes with the others until it is put into the hand again.
void Cockpit::settle(Instance& i) const {
    i.seat.reset();
    if (!i.follows() || !i.follow.seat || i.panel >= 0 || i.on >= 0) return;
    const Pose& own = *i.follow.seat;
    if (length(own.p - seat_.p) < kMovedRoom && dot(own.rotate({0, 0, -1}), seat_.rotate({0, 0, -1})) > kTurnedRoom) i.seat = own;
}

bool Cockpit::on_real(int hand, Vec3 palm) const {
    const float reach = hands_[hand].resting ? kLeaves : kRests;
    return std::any_of(instances_.begin(), instances_.end(), [&](const Instance& i) {
        return i.follows() && length(world(i).apply(i.control->hand_anchor(hand).p) - palm) < reach;
    });
}

int Cockpit::pressing_menu() const {
    for (int n = 0; n < 2; ++n)
        if (hands_[n].pointer.pressed && hands_[n].pointer.instance == kMenu) return n;
    return -1;
}

std::optional<Pose> Cockpit::into_hand(int n, int hand) const {
    if (hand < 0 || !hands_[hand].palm) return std::nullopt;
    const Instance& i = instances_[static_cast<size_t>(n)];
    Pose at = rigid(world(i));
    at.p = at.p + hands_[hand].palm->p - world(i).apply(i.control->hand_anchor(hand).p);
    return inverse(seat_) * at;
}

HandState Cockpit::local(const Instance& i, int hand, const HandState& s) const {
    HandState r = s;
    r.hand = hand;
    r.palm = rigid(inverse(world(i)) * s.palm);
    return r;
}

int Cockpit::nearest(Vec3 palm, int hand) const {
    int best = -1;
    float best_distance = 0;
    for (size_t n = 0; n < instances_.size(); ++n) {
        const Instance& i = instances_[n];
        if (i.follows()) continue;
        const Vec3 at = inverse(world(i)).apply(palm);
        const GripPoint g = i.control->grip_near(at, hand);
        if ((i.holder >= 0 && !i.control->two_handed()) || g.radius <= 0) continue;
        const float distance = length(g.center - at) * i.whole;  // the hand does not get smaller with the control
        if (distance <= g.radius * std::max(i.whole, 1.0f) && (best < 0 || distance < best_distance)) {
            best = static_cast<int>(n);
            best_distance = distance;
        }
    }
    return best;
}

void Cockpit::release(int hand) {
    Hand& h = hands_[hand];
    if (h.holding < 0) return;
    Instance& i = instances_[h.holding];
    i.control->release(hand);
    i.holder = hands_[1 - hand].holding == h.holding ? 1 - hand : -1;
    h.holding = -1;
    h.haptic = strongest(h.haptic, haptic::kLetGo);
}

bool Cockpit::driving() const {
    return std::any_of(hands_.begin(), hands_.end(), [&](const Hand& h) { return h.holding >= 0 && instances_[h.holding].control->drives(); });
}

void Cockpit::pass_pedals(const std::array<HandFrame, 2>& frames) {
    const bool on = driving();
    for (int n = 0; n < 2; ++n) {
        Hand& h = hands_[n];
        const HandFrame& f = frames[n];
        if (!f.valid && h.holding >= 0) continue;  // a short dropout
        const float pull = f.valid ? std::clamp(f.state.trigger, 0.0f, 1.0f) : 0.0f;
        const bool other = h.holding >= 0 && !instances_[h.holding].control->drives();  // its trigger belongs to that control
        if (!on || other || h.resting) h.pedal = false;
        else if (pull < kPedalFree) h.pedal = true;
        h.pull = h.pedal ? pull : 0;
    }
    for (Instance& i : instances_)
        if (i.control->drives()) i.control->pedals(hands_[0].pull, hands_[1].pull);
}

void Cockpit::unpress(int hand) {
    if (const int n = std::exchange(hands_[hand].pinching, -1); n >= 0) {
        instances_[n].control->unpinch();
        hands_[hand].haptic = strongest(hands_[hand].haptic, haptic::kRelease);
    }
    Pointer& p = hands_[hand].pointer;
    if (p.pressed) {
        target(p.instance).unpress(p.pad);
        hands_[hand].haptic = strongest(hands_[hand].haptic, haptic::kRelease);
    }
    p = {};
}

bool Cockpit::pinch(int hand, const HandFrame& f) {
    Hand& h = hands_[hand];
    if (h.pinching >= 0) {
        if (!h.trigger) {
            unpress(hand);
            return false;
        }
        Instance& i = instances_[h.pinching];
        i.control->pinched(inverse(world(i)).apply(f.state.palm.apply(h.pinch_tip)) - h.pinch_from);
        h.haptic = strongest(h.haptic, i.control->take_haptic(hand));
        i.reachable = h.near_control = true;
        return true;
    }
    if (editing_ || driving() || h.pointer.instance == kMenu || (h.pointer.pressed && h.pointer.ray)) return false;
    int best = -1;
    float nearest = 0;
    for (int n = 0; n < static_cast<int>(instances_.size()); ++n) {
        const Pose to_world = world(instances_[n]);
        const GripPoint g = instances_[n].control->pinch_near(inverse(to_world).apply(f.fingertip));
        if (g.radius <= 0 || hands_[1 - hand].pinching == n) continue;
        const float distance = length(to_world.apply(g.center) - f.fingertip);
        if (distance > g.radius || (best >= 0 && distance >= nearest)) continue;
        best = n;
        nearest = distance;
    }
    if (best < 0) return false;
    instances_[best].reachable = h.near_control = true;
    if (!h.clicked) return false;
    unpress(hand);  // the finger may have touched it on the way
    h.pinching = used_ = best;
    h.pinch_tip = inverse(f.state.palm).apply(f.fingertip);
    h.pinch_from = inverse(world(instances_[best])).apply(f.fingertip);
    instances_[best].control->pinch_from(h.pinch_from);
    instances_[best].control->pinched({});
    h.haptic = strongest(h.haptic, haptic::kGrab);
    return true;
}

void Cockpit::drag(int hand, const HandFrame& f) {
    Pointer& p = hands_[hand].pointer;
    const Pose to_world = target_pose(p.instance), to_local = inverse(to_world);
    Vec3 at = to_local.apply(f.fingertip);
    if (p.ray) {
        const Vec3 from = to_local.apply(f.aim.p), direction = to_local.rotate(f.aim.rotate({0, 0, -1}));
        if (direction.y >= -0.05f) return;  // along it or away
        at = from + direction * ((p.area.center.y - from.y) / direction.y);
    }
    at = {std::clamp(at.x, p.area.center.x - p.area.half_x, p.area.center.x + p.area.half_x), p.area.center.y,
          std::clamp(at.z, p.area.center.z - p.area.half_z, p.area.center.z + p.area.half_z)};
    p.at = to_world.apply(at);
    target(p.instance).drag(p.pad, at);
}

void Cockpit::point(int hand, const HandFrame& f) {
    Hand& h = hands_[hand];
    h.clicked = read_trigger(hand, f);
    const Vec3 last_tip = h.had_tip ? h.last_tip : f.fingertip;
    h.last_tip = f.fingertip;
    h.had_tip = true;
    if (pinch(hand, f)) return;

    if (h.pointer.pressed) {
        const Pad& pad = h.pointer.area;
        const Vec3 tip = inverse(target_pose(h.pointer.instance)).apply(f.fingertip);
        const bool keep = h.pointer.ray ? h.trigger : tip.y < pad.center.y + kFingerRelease && inside(pad, tip, kFingerSlip);
        if (keep) {
            drag(hand, f);
            target(h.pointer.instance).sink(h.pointer.pad, h.pointer.ray ? kFullSink : pad.center.y - tip.y);
            h.haptic = strongest(h.haptic, target(h.pointer.instance).take_haptic(hand));
            return;
        }
        unpress(hand);
    }

    Pointer best;
    float best_distance = 0;
    bool crossed = false;
    // Another hand may be pressing the pad; then this one cannot.
    const auto taken = [&](int instance, int pad) {
        const Pointer& other = hands_[1 - hand].pointer;
        return other.pressed && other.instance == instance && other.pad == pad;
    };
    const auto consider = [&](int n) {
        const auto& pads = target(n).pads();
        if (pads.empty()) return;
        const Pose to_world = target_pose(n), to_local = inverse(to_world);
        const Vec3 tip = to_local.apply(f.fingertip), before = to_local.apply(last_tip);
        const Vec3 from = to_local.apply(f.aim.p), direction = to_local.rotate(f.aim.rotate({0, 0, -1}));
        for (size_t k = 0; k < pads.size(); ++k) {
            const Pad& pad = pads[k];
            const float height = tip.y - pad.center.y;
            const bool through = height < 0 && before.y >= pad.center.y;  // only from above, never from below or the side
            // A quick finger is well below the surface, and aside, by the time it is seen there.
            const Vec3 at = through ? before + (tip - before) * ((before.y - pad.center.y) / std::max(before.y - tip.y, 1e-6f)) : tip;
            if (best_distance >= 0 && inside(pad, at, through ? kFingerGap : 0) && !taken(n, static_cast<int>(k)) && (through || (height >= 0 && height < kFingerNear))) {
                best = {n, static_cast<int>(k), to_world.apply({at.x, pad.center.y, at.z}), false, false, pad};
                crossed = through;
                best_distance = -1;  // a finger beats any ray
            }
            // A squeezed hand is not pointing, and the trigger of a driver is a pedal.
            if (pad.finger_only || best_distance < 0 || h.latch.held() || driving() || direction.y >= 0 || from.y <= pad.center.y) continue;
            const float distance = (pad.center.y - from.y) / direction.y;
            const Vec3 hit = from + direction * distance;
            if (distance > kRayLength || !inside(pad, hit, 0) || taken(n, static_cast<int>(k))) continue;
            if (best.instance >= 0 && distance >= best_distance) continue;
            best = {n, static_cast<int>(k), to_world.apply(hit), true, false, pad};
            best_distance = distance;
        }
    };
    if (menu_ && hand != menu_carrier_) consider(kMenu);
    if (!editing_)
        for (size_t n = 0; n < instances_.size(); ++n) consider(static_cast<int>(n));
    if (best.instance >= 0 && !best.area.inert && (best.instance != h.pointer.instance || best.pad != h.pointer.pad))
        h.haptic = strongest(h.haptic, haptic::kHover);
    h.pointer = best;
    if (best.instance >= 0 && !best.area.inert && (best.ray ? h.clicked : crossed)) {
        h.pointer.pressed = true;
        target(best.instance).press(best.pad);
        if (best.instance != kMenu) used_ = best.instance;
        drag(hand, f);
        target(best.instance).sink(best.pad, best.ray ? kFullSink : 0);
        h.haptic = strongest(h.haptic, haptic::kPress);
    }
}

std::vector<Binding> Cockpit::bindings(const Profile& profile) const {
    std::vector<Binding> all = profile.bindings;
    for (const Instance& i : instances_)
        for (Binding& d : i.control->default_bindings(i.id)) {
            const bool bound = std::any_of(profile.bindings.begin(), profile.bindings.end(),
                                           [&](const Binding& b) { return b.channel == d.channel; });
            if (!bound) all.push_back(std::move(d));
        }
    return all;
}

void Cockpit::set_devices(std::vector<RealDevice> devices) {
    devices_ = std::move(devices);
    for (Instance& i : instances_) {
        std::map<std::string, float> moves;
        for (const auto& [name, source] : i.follow.sources)
            if (const auto at = read(devices_, source)) moves[name] = name == "value" ? *at * i.follow.travel : *at;
        if (i.follows()) i.control->imitate(moves);
    }
}

bool Cockpit::follows_any() const {
    return std::any_of(instances_.begin(), instances_.end(), [](const Instance& i) { return i.follows(); });
}

bool Cockpit::misses_device() const {
    for (const Instance& i : instances_)
        for (const auto& [name, source] : i.follow.sources)
            if (!find_device(devices_, source)) return true;
    return false;
}

void Cockpit::release_all() {
    for (int hand = 0; hand < 2; ++hand) {
        release(hand);
        unpress(hand);
    }
    pass_pedals({});
}

void Cockpit::update(const std::array<HandFrame, 2>& frames, float dt) {
    bar_near_ = false;
    for (Instance& i : instances_) {
        i.reachable = false;
        i.control->tick(dt);
    }
    for (int n = 0; n < 2; ++n) {
        Hand& h = hands_[n];
        const HandFrame& f = frames[n];
        h.near_control = false;
        h.dock.reset();
        h.palm = f.valid ? std::optional(f.state.palm) : std::nullopt;
        if (!f.valid && h.holding >= 0 && (h.lost_for += dt) < (f.bare ? kBareLostTolerance : kLostTolerance)) continue;  // keep the last position
        h.lost_for = 0;

        const bool was = h.latch.held(), held = h.latch.update(f.valid, f.grip);
        if (!held) release(n);
        h.resting = f.valid && !editing_ && h.holding < 0 && h.pinching < 0 && !h.pointer.pressed && carrying_ != n && on_real(n, f.state.palm.p);
        if (!f.valid) {
            unpress(n);
            h.had_tip = false;
            if (carrying_ == n) carrying_ = -1;
            end_stretch();
            if (h.moving >= 0) moved_.push_back(std::exchange(h.moving, -1));
            continue;
        }
        if (h.resting) {
            unpress(n);
            h.had_tip = false;
            h.trigger = h.near_control = true;  // the fingers mean nothing to the game either, nor the bent index finger on leaving
            continue;
        }
        if (carry_menu(n, f, held && !was)) continue;
        if (editing_) {
            edit(n, f, held && !was);
            continue;
        }
        if (h.holding < 0) {
            const int target = nearest(f.state.palm.p, n);
            if (target >= 0) instances_[target].reachable = h.near_control = true;
            if (target < 0 || !held || was || h.pinching >= 0) {  // only closing the hand at the control grabs it
                point(n, f);
                continue;
            }
            unpress(n);
            h.trigger = true;  // after letting go, a trigger still pulled for the control must not click anything
            h.had_tip = false;
            Instance& i = instances_[target];
            i.holder = i.last_holder = n;
            h.holding = used_ = target;
            const HandState s = local(i, n, f.state);
            i.control->grab(s);
            h.palm_on_anchor = inverse(i.control->hand_anchor(n)) * s.palm;
            h.palm_on_anchor.p = {};
            if (i.control->seats_hand()) h.palm_on_anchor = {};
            h.haptic = haptic::kGrab;
        }
        Instance& i = instances_[h.holding];
        i.control->hold(local(i, n, f.state));
        h.haptic = strongest(h.haptic, i.control->take_haptic(n));
    }
    if (menu_open())
        for (int n = 0; n < 2; ++n) {
            if (!frames[n].valid || hands_[n].holding >= 0 || hands_[n].moving >= 0 || hands_[n].resting) continue;
            menu_->scroll(n, frames[n].state.stick_y, dt);
            hands_[n].haptic = strongest(hands_[n].haptic, menu_->take_haptic(n));
        }
    shake();
    pass_pedals(frames);
    const bool in_use = hands_[0].holding >= 0 || hands_[1].holding >= 0;
    for (Hand& h : hands_) {
        const bool hide = h.holding >= 0 || h.pointer.instance >= 0 || h.near_control || (in_use && hide_both_) || editing_ || menu_open();
        h.hide_for = hide ? kHideAfter : h.hide_for - dt;
    }
}

// In a turn everything is thrown outwards, and to the pilot when the nose goes up.
void Cockpit::shake() {
    Vec3 all;
    for (const Instance& i : instances_) all = all + i.control->steering();
    const Vec3 push = seat_.rotate({-std::clamp(all.x, -1.0f, 1.0f), 0, std::clamp(all.y, -1.0f, 1.0f)});
    for (Instance& i : instances_) i.control->sway(rigid(inverse(world(i))).rotate(push));
}

Pose Cockpit::shown_palm(int hand) const {
    const Hand& h = hands_[hand];
    if (h.holding < 0) return {};
    const Instance& i = instances_[h.holding];
    return rigid(world(i) * i.control->hand_anchor(hand) * h.palm_on_anchor);
}

Channels Cockpit::channels() const {
    Channels c;
    for (const Instance& i : instances_)
        if (!i.follows()) i.control->publish(i.id, c);
    return c;
}

}  // namespace anycockpit

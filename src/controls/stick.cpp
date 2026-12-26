// Joystick: turning the wrist deflects it, or moving the hand if it is long ("lean": "hand"); twisting is always the
// wrist's. The hand pose at the grab is the centre. It centres itself when released; with "returns": false it keeps its lean, as the
// cyclic of a helicopter does, and the next grab goes on from there.
// Near the centre every axis locks at zero: the handle stands still there and the hand feels a click.
#include "controls/behaviors.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "core/feel.h"

namespace anycockpit {

namespace {


class Stick final : public IControl {
public:
    explicit Stick(const nlohmann::json& p)
        : node_(p.value("moving_node", "handle")),
          pivot_(vec3(p.at("pivot"))),
          grip_{vec3(p.at("grip").at("center")), p.at("grip").at("radius").get<float>()},
          range_(p.value("range_deg", 25.0f)),
          twist_range_(p.value("twist_range_deg", 30.0f)),
          lock_deg_(p.value("centre_lock_deg", 0.0f)),
          x_(response_from(p, "x", usual(p))),
          y_(response_from(p, "y", usual(p))),
          z_(response_from(p, "twist", usual(p))),
          returns_(p.value("returns", true)),
          buttons_(p) {
        const std::string lean = p.value("lean", "wrist");
        if (lean != "wrist" && lean != "hand") throw std::runtime_error("stick: lean must be \"wrist\" or \"hand\"");
        by_hand_ = lean == "hand";
        if (by_hand_ && !(grip_.center.y - pivot_.y > 0.05f)) throw std::runtime_error("stick: the pivot must lie deeper under the grip");
        if (!(range_ > 0) || !(twist_range_ > 0)) throw std::runtime_error("stick: range_deg and twist_range_deg must be positive");
        if (!(lock_deg_ >= 0) || lock_deg_ >= std::min(range_, twist_range_)) throw std::runtime_error("stick: centre_lock_deg must be from 0 to less than the range");
    }

    GripPoint grip() const override { return {tilt().apply(grip_.center), grip_.radius}; }
    void grab(const HandState& hand) override {
        at_grab_ = hand.palm;
        kept_roll_ = roll_ * range_;
        kept_pitch_ = pitch_ * range_;
        steps_.reset(handle());
        const float axes[] = {roll_, pitch_, 0}, widths[] = {lock(), lock(), twist_lock()};
        for (int i = 0; i < 3; ++i) {
            stops_[i].reset(axes[i]);
            locks_[i].reset(std::fabs(axes[i]) <= widths[i]);
        }
        away_ = roll_ != 0 || pitch_ != 0;
        hold(hand);
    }
    void hold(const HandState& hand) override {
        Attitude a = handle_since_grab(at_grab_, hand.palm);
        if (by_hand_) follow(hand.palm.p - at_grab_.p, a);
        roll_ = std::clamp((kept_roll_ + a.bank) / range_, -1.0f, 1.0f);
        pitch_ = std::clamp((kept_pitch_ + a.elevation) / range_, -1.0f, 1.0f);
        twist_ = std::clamp(a.heading / twist_range_, -1.0f, 1.0f);
        haptic_ = strongest(haptic_, strongest(buttons_.update(hand), movement()));
    }
    void release(int) override {
        twist_ = 0;
        if (returns_) roll_ = pitch_ = 0;
        buttons_.clear();
    }
    void publish(const std::string& id, Channels& channels) const override {
        const auto put = [&](const char* name, float v) { channels[id + name] = {ChannelKind::Axis, v}; };
        const std::vector<Tunable> all = axes();
        put(".x", all[0].output(roll_));    // + right
        put(".y", all[1].output(pitch_));   // + pulled back
        put(".twist", all[2].output(twist_));  // + clockwise
        buttons_.publish(id, channels);
    }
    Pose part(const std::string& node) const override {
        if (const auto button = buttons_.part(node)) return tilt() * *button;
        return without_side(node) == node_ ? tilt() : Pose{};
    }
    Pose hand_anchor(int hand) const override { return tilt() * buttons_.palm(hand).value_or(translation(grip_.center)); }
    bool seats_hand() const override { return buttons_.palm(0).has_value(); }
    std::vector<Tunable> tunables() const override {
        std::vector<Tunable> all = axes();
        buttons_.add_tunable(all);
        return all;
    }
    bool lit(const std::string& node) const override { return buttons_.lit(node); }
    std::vector<std::string> followers() const override {
        std::vector<std::string> all{"x", "y", "twist"};
        HeldButtons::add_followers(all);
        return all;
    }
    void imitate(const std::map<std::string, float>& moves) override {
        const auto at = [&](const char* name) { const auto m = moves.find(name); return m == moves.end() ? 0.0f : std::clamp(m->second, -1.0f, 1.0f); };
        roll_ = at("x"), pitch_ = at("y"), twist_ = at("twist");
        buttons_.imitate(moves);
    }
    void tick(float dt) override { buttons_.tick(dt); }
    Haptic take_haptic(int) override { return std::exchange(haptic_, {}); }

private:
    // The same for all axes, unless "response" says otherwise.
    static Response usual(const nlohmann::json& p) { return {p.value("deadzone", 0.06f), p.value("curve", 1.5f)}; }

    // Tilts the handle so that the grip stays under a hand that has moved by `way`.
    void follow(Vec3 way, Attitude& a) const {
        const Vec3 rest = (rotation({1, 0, 0}, kept_pitch_) * rotation({0, 0, 1}, -kept_roll_)).rotate(grip_.center - pivot_), now = rest + way;
        a.elevation = (std::atan2(now.z, now.y) - std::atan2(rest.z, rest.y)) * kDegreesPerRadian;
        a.bank = (std::atan2(now.x, std::hypot(now.y, now.z)) - std::atan2(rest.x, std::hypot(rest.y, rest.z))) * kDegreesPerRadian;
    }

    float lock() const { return lock_deg_ / range_; }
    float twist_lock() const { return lock_deg_ / twist_range_; }
    std::vector<Tunable> axes() const {
        return {{"x", x_, roll_, lock()}, {"y", y_, pitch_, lock()}, {"twist", z_, twist_, twist_lock()}};
    }
    // Where the handle stands: still inside the lock, from there on smoothly up to the stop.
    Vec3 handle() const { return {shape(roll_, lock(), 1), shape(pitch_, lock(), 1), shape(twist_, twist_lock(), 1)}; }

    // There is no spring to push against; instead the clicks get stronger the further the stick is from the centre.
    Haptic movement() {
        const Vec3 at = handle();
        const float deflection = std::min(length(at), 1.0f);
        Haptic felt;
        if (steps_.update(at)) felt = haptic::step(0.12f + 0.28f * deflection);
        if (deflection > 0.3f) away_ = true;
        if (lock_deg_ > 0) {
            felt = strongest(felt, centre());
        } else if (away_ && deflection < std::max(x_.deadzone, 0.03f)) {
            away_ = false;
            felt = haptic::kCentre;
        }
        const float axes[] = {roll_, pitch_, twist_};
        for (int i = 0; i < 3; ++i)
            if (stops_[i].update(axes[i])) felt = haptic::kStop;
        return felt;
    }

    Haptic centre() {
        const auto all = [this] { return locks_[0].caught() && locks_[1].caught() && locks_[2].caught(); };
        const bool was = all();
        const float axes[] = {roll_, pitch_, twist_}, widths[] = {lock(), lock(), twist_lock()};
        bool one = false;
        for (int i = 0; i < 3; ++i) {
            const bool before = locks_[i].caught();
            one |= locks_[i].update(axes[i], widths[i]) && !before;
        }
        if (all() != was) return was ? haptic::kUnlock : haptic::kLock;
        return one ? haptic::kAxisLock : Haptic{};
    }

    Pose tilt() const {
        const Vec3 at = handle();
        return translation(pivot_) * rotation({1, 0, 0}, at.y * range_) * rotation({0, 0, 1}, -at.x * range_) *
               rotation({0, 1, 0}, -at.z * twist_range_) * translation(pivot_ * -1.0f);
    }

    std::string node_;
    Vec3 pivot_;
    GripPoint grip_;
    float range_, twist_range_, lock_deg_;
    bool by_hand_ = false, returns_;
    Response x_, y_, z_;
    Pose at_grab_;
    float roll_ = 0, pitch_ = 0, twist_ = 0;
    float kept_roll_ = 0, kept_pitch_ = 0;  // degrees, at the grab
    HeldButtons buttons_;
    Ratchet steps_{0.15f};
    EndStop stops_[3];
    CentreLock locks_[3];
    bool away_ = false;
    Haptic haptic_;
};

}  // namespace

Behavior stick_behavior() {
    return {.name = "stick", .make = make<Stick>, .shelf = Behavior::Shelf::Held, .place = translation({0, -0.45f, -0.45f}),
            .settings = {{"lean", "Lean with", 0, 0, 0, {{"wrist", "wrist"}, {"whole hand", "hand"}}},
                         {"range_deg", "Full lean, °", 10, 45, 5},
                         {"twist_range_deg", "Full twist, °", 10, 60, 5},
                         {"centre_lock_deg", "Centre lock, °", 0, 8, 1},
                         {"returns", "Returns to centre", 0, 0, 0, {{"yes", true}, {"no", false}}},
                         ministick_setting()},
            .more = {"deadzone", "curve"}};
}

}  // namespace anycockpit

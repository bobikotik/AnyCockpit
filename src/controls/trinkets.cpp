// Things that do nothing for the game: they have no channels and are there for the mood.
//   swinging   stands on a spring or hangs on a thread and sways when the player steers, or when a finger flicks it
//   loose      a mug, a can: it goes with the hand that takes it, and flies back to its holder when it is let go
#include "controls/held.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>

namespace anycockpit {

namespace {

const Vec3 kUp{0, 1, 0};

class Swinging final : public IControl {
public:
    explicit Swinging(const nlohmann::json& p)
        : node_(p.at("moving_node").get<std::string>()), pivot_(vec3(p.at("pivot"))), hangs_(p.value("hangs", false)), most_(p.value("swing_deg", 20.0f)), lights_(p.value("lights", "twinkle")) {
        if (!(most_ >= 0 && most_ <= 45)) throw std::runtime_error("swinging: swing_deg must be 0..45");
        if (lights_ != "twinkle" && lights_ != "on" && lights_ != "off") throw std::runtime_error("swinging: lights must be \"twinkle\", \"on\" or \"off\"");
        Pad touch = pad_from_json(p.at("touch"));
        touch.finger_only = true;
        pads_.push_back(touch);
    }

    void sway(Vec3 push) override { push_ = {push.x, 0, push.z}; }
    const std::vector<Pad>& pads() const override { return pads_; }
    void press(int) override { speed_ = speed_ + Vec3{most_ * 4, 0, -most_ * 6}; }
    void tick(float dt) override {
        time_ += dt;
        const Vec3 to = push_ * most_;
        if (length(to - lean_) < 0.03f && length(speed_) < 0.3f) {  // still: the picture need not be drawn again
            lean_ = to, speed_ = {};
            return;
        }
        for (float left = std::min(dt, 0.1f); left > 0; left -= kStep) {
            const float step = std::min(left, kStep);
            speed_ = speed_ + ((to - lean_) * (kRate * kRate) - speed_ * (2 * kDamping * kRate)) * step;
            lean_ = lean_ + speed_ * step;
        }
        if (const float l = length(lean_); l > kStop) lean_ = lean_ * (kStop / l);
    }
    void publish(const std::string&, Channels&) const override {}
    Pose part(const std::string& node) const override {
        // In small steps, or the picture would be drawn again for every trembling of the hand.
        const Vec3 lean{std::round(lean_.x / kSeen) * kSeen, 0, std::round(lean_.z / kSeen) * kSeen};
        if (node.starts_with("base") || lean == Vec3{}) return {};
        const Vec3 axis = unit(cross(kUp, lean));
        return about(pivot_, rotation(hangs_ ? axis * -1.0f : axis, length(lean)));  // what is below the pivot goes the other way
    }
    std::optional<Vec3> tint(const std::string& node) const override {
        const int n = node == node_ + "_lights_1" ? 0 : node == node_ + "_lights_2" ? 1 : -1;
        if (n < 0) return std::nullopt;
        const bool on = lights_ == "on" || (lights_ == "twinkle" && static_cast<int>(time_ / kTwinkle) % 2 == n);
        return kLights[n] * (on ? 1.0f : 0.12f);
    }

private:
    static constexpr float kRate = 2 * kPi * 1.3f, kDamping = 0.14f, kStep = 0.01f, kStop = 50, kSeen = 0.2f, kTwinkle = 0.9f;
    static constexpr Vec3 kLights[2] = {{1.0f, 0.75f, 0.15f}, {0.25f, 0.7f, 1.0f}};

    std::string node_;
    Vec3 pivot_;
    bool hangs_;
    float most_;  // degrees, for a full deflection
    std::string lights_;
    std::vector<Pad> pads_;
    Vec3 push_, lean_, speed_;  // lean: where to and how far, degrees
    float time_ = 0;
};

class Loose final : public IControl {
public:
    explicit Loose(const nlohmann::json& p) : node_(p.at("moving_node").get<std::string>()), grip_(grip_from_json(p)), color_(vec3(p.at("color"))) {
        const auto& rod = p.at("clasped");
        rod_.at = vec3(rod.at("at")), rod_.radius = rod.at("radius").get<float>();
        any_side_ = rod.value("any_side", false);
        if (p.contains("liquid")) liquid_ = vec3(p["liquid"]);
        if (p.contains("inscription")) {
            const auto& room = p["inscription"];
            written_ = {p.value("label", ""), translation(vec3(room.at("at"))), room.at("radius").get<float>(), room.at("arc_deg").get<float>(), room.at("height").get<float>(), dot(color_, {0.21f, 0.72f, 0.07f}) > 0.25f};
        }
    }

    // Beside the thing, on the side of the hand: it has its handle there.
    GripPoint grip() const override { return grip_at(1); }
    GripPoint grip_near(Vec3, int hand) const override { return grip_at(hand); }
    void grab(const HandState& hand) override {
        held_ = true;
        in_hand_ = inverse(hand.palm) * at_;
        taken_by_ = hand.hand;
        if (!any_side_) return;
        const Vec3 back = inverse(in_hand_).rotate({1, 0, 0});  // of the hand
        if (std::hypot(back.x, back.z) > 0.3f) side_ = std::atan2(-back.z, back.x) * kDegreesPerRadian;
    }
    void hold(const HandState& hand) override { at_ = hand.palm * in_hand_; }
    void release(int) override {
        held_ = false;
        from_ = at_;
        back_ = 0;
        takes_ = kLeast + length(at_.p) / kSpeed;
    }
    void tick(float dt) override {
        if (held_ || back_ >= 1) return;
        back_ = std::min(back_ + dt / takes_, 1.0f);
        const float left = 1 - back_ * back_ * (3 - 2 * back_);
        at_ = part_of_turn(from_, left);
        at_.p = from_.p * left + kUp * (kArc * std::sin(kPi * back_));  // into the holder from above
        if (back_ == 1) at_ = {};
    }
    std::optional<Rod> clasped() const override {
        const Vec3 at{taken_by_ ? rod_.at.x : -rod_.at.x, rod_.at.y, rod_.at.z};
        return Rod{at_.apply(at), at_.rotate(kUp), rod_.radius, at_.rotate(rotation(kUp, side_).rotate({taken_by_ ? 1.0f : -1.0f, 0, 0}))};
    }
    std::optional<GripPoint> away() const override {
        if (!held_ && back_ >= 1) return std::nullopt;
        return GripPoint{at_.apply({0, grip_.center.y, 0}), kRoom};
    }
    void publish(const std::string&, Channels&) const override {}
    Pose part(const std::string& node) const override {
        if (node.starts_with("base")) return {};
        if (node != "liquid") return at_;
        // It stays level for as long as the walls let it.
        const Vec3 up = inverse(at_).rotate(kUp), axis = cross(kUp, up);
        const float l = length(axis);
        return l < 1e-4f ? at_ : at_ * about(liquid_, rotation(unit(axis), std::min(std::atan2(l, up.y) * kDegreesPerRadian, kSpills)));
    }
    void decorate(Decoration& d) const override {
        if (written_.text.empty()) return;
        d.inscriptions.push_back(written_);
        d.inscriptions.back().at = at_ * written_.at;
    }
    std::optional<Vec3> tint(const std::string& node) const override { return node.starts_with(node_) ? std::optional(color_) : std::nullopt; }
    Pose hand_anchor(int hand) const override { return at_ * rotation(kUp, side_) * translation(beside(hand)); }

private:
    static constexpr float kLeast = 0.25f, kSpeed = 1.2f, kArc = 0.05f;  // seconds, metres a second, metres
    static constexpr float kRoom = 0.2f;    // for the thing and the hand around it
    static constexpr float kSpills = 9;     // degrees

    Vec3 beside(int hand) const { return {hand ? grip_.center.x : -grip_.center.x, grip_.center.y, grip_.center.z}; }
    GripPoint grip_at(int hand) const { return {at_.apply(beside(hand)), grip_.radius}; }

    std::string node_;
    GripPoint grip_;  // for the right hand
    Vec3 color_, liquid_;
    Inscription written_;
    Rod rod_;                    // what the fingers go round, for the right hand
    bool any_side_ = false;      // it can be taken from all around, otherwise by its handle
    int taken_by_ = 1;
    float side_ = 0;             // from where it was taken: degrees about its axis
    Pose at_, from_, in_hand_;  // at: from its place in the holder
    bool held_ = false;
    float back_ = 1, takes_ = 1;  // share of the way back, and its seconds
};

}  // namespace

Behavior swinging_behavior() {
    return {.name = "swinging", .make = make<Swinging>, .section = Section::Trinkets, .place = translation({-0.28f, -0.32f, -0.6f}),
            .settings = {{"swing_deg", "Swing, °", 0, 45, 5}, {"lights", "Lights", 0, 0, 0, {{"twinkling", "twinkle"}, {"on", "on"}, {"off", "off"}}, "garland", "true"}},
            .reference = "\nIt has no channels: it sways when a joystick, a yoke, a wheel or a handlebar is moved, and when a finger flicks it.\n"};
}

Behavior loose_behavior() {
    return {.name = "loose", .make = make<Loose>, .section = Section::Trinkets, .place = translation({0.5f, -0.5f, -0.35f}) * rotation(kUp, -55), .label = "", .inscribed = true,
            .settings = {color_setting()},
            .reference = "\nIt has no channels: take it with the grip, let go and it returns to its holder.\n"};
}

}  // namespace anycockpit

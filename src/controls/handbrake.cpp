// Handbrake of a car, pulled up about an axis behind the hand. With a lock it stays on its teeth when let go, and goes down only
// while the button under the thumb (A/X) is pressed. Without one it falls as soon as it is let go: for drifting.
#include "controls/behaviors.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "core/feel.h"

namespace anycockpit {

namespace {

constexpr int kTeeth = 14;
constexpr float kFallSeconds = 0.12f;           // from the top to the bottom
constexpr float kOn = 0.2f, kOff = 0.1f;        // shares of the travel, for games that only know on and off
constexpr float kRefused = 0.12f;               // pushed so far down against the teeth: a thud

class Handbrake final : public IControl {
public:
    explicit Handbrake(const nlohmann::json& p)
        : node_(p.value("moving_node", "handle")),
          swing_(p.at("swing_deg").get<float>()),
          pivot_(vec3(p.at("pivot"))),
          grip_{vec3(p.at("grip").at("center")), p.at("grip").at("radius").get<float>()},
          lock_(p.value("lock", true)),
          buttons_(p) {
        if (!(swing_ >= 10 && swing_ <= 90)) throw std::runtime_error("handbrake: swing_deg must be 10..90");
    }

    bool drives() const override { return true; }
    GripPoint grip() const override { return {moved().apply(grip_.center), grip_.radius}; }

    void grab(const HandState& hand) override {
        held_ = true;
        from_ = hand.palm.p;
        base_ = value_;
        refused_ = false;
        stop_.reset(value_);
        hold(hand);
    }
    void hold(const HandState& hand) override {
        float wanted = base_ + (angle(hand.palm.p) - angle(from_)) / swing_;
        // Pulling past the end must not have to be undone before the lever moves back.
        if (const float in = std::clamp(wanted, 0.0f, 1.0f); in != wanted) base_ += in - wanted, wanted = in;
        // The teeth do not move the hand along: when the button is pressed, the lever goes to where the hand is.
        const bool blocked = lock_ && !hand.lower && wanted < value_;
        if (!blocked || value_ - wanted < kRefused / 2) refused_ = false;
        if (blocked && value_ - wanted > kRefused && !std::exchange(refused_, true)) feel(haptic::kStop);
        if (!blocked) {
            const int before = tooth();
            value_ = wanted;
            if (tooth() != before) feel(lock_ && !hand.lower ? haptic::kNotch : haptic::step(0.22f));
        }
        if (stop_.update(value_)) feel(haptic::kStop);
        settle();

        HandState rest = hand;
        rest.trigger = 0;  // a pedal, not a button
        feel(buttons_.update(rest));
    }
    void release(int) override {
        held_ = false;
        buttons_.clear();
        if (lock_) value_ = static_cast<float>(tooth()) / kTeeth;
        settle();
    }
    void tick(float dt) override {
        buttons_.tick(dt);
        if (held_ || lock_) return;
        value_ = std::max(0.0f, value_ - dt / kFallSeconds);
        settle();
    }

    void publish(const std::string& id, Channels& channels) const override {
        channels[id + ".value"] = {ChannelKind::Slider, value_};
        channels[id + ".on"] = {ChannelKind::Button, on_ ? 1.0f : 0.0f};
        buttons_.publish(id, channels);
        channels.erase(id + ".trigger");
        if (lock_) channels[id + ".lower"].value = 0;  // it works the lock
    }
    std::vector<Tunable> tunables() const override {
        std::vector<Tunable> all;
        buttons_.add_tunable(all);
        return all;
    }
    Pose part(const std::string& node) const override {
        if (const auto button = buttons_.part(node)) return moved() * *button;
        return without_side(node) == node_ ? moved() : Pose{};
    }
    bool lit(const std::string& node) const override { return buttons_.lit(node); }
    Pose hand_anchor(int hand) const override { return moved() * buttons_.palm(hand).value_or(translation(grip_.center)); }
    bool seats_hand() const override { return buttons_.palm(0).has_value(); }
    Haptic take_haptic(int) override { return std::exchange(haptic_, {}); }

private:
    int tooth() const { return static_cast<int>(value_ * kTeeth + 0.001f); }
    float angle(Vec3 at) const { return std::atan2(at.y - pivot_.y, pivot_.z - at.z) * kDegreesPerRadian; }
    Pose moved() const { return translation(pivot_) * rotation({1, 0, 0}, swing_ * value_) * translation(pivot_ * -1.0f); }
    void settle() { on_ = value_ >= (on_ ? kOff : kOn); }
    void feel(Haptic h) { haptic_ = strongest(haptic_, h); }

    std::string node_;
    float swing_;  // degrees
    Vec3 pivot_;
    GripPoint grip_;
    bool lock_;
    HeldButtons buttons_;
    bool held_ = false, on_ = false, refused_ = false;
    float value_ = 0, base_ = 0;  // 1: pulled all the way; base_: at from_
    Vec3 from_;
    EndStop stop_;
    Haptic haptic_;
};

}  // namespace

Behavior handbrake_behavior() {
    return {.name = "handbrake", .make = make<Handbrake>, .shelf = Behavior::Shelf::Held, .place = translation({0.3f, -0.6f, -0.14f}),
            .settings = {{"lock", "Lock", 0, 0, 0, {{"yes", true}, {"no", false}}}, {"swing_deg", "Travel, °", 20, 50, 5}, ministick_setting()},
            .unused = [](const std::string& channel, const nlohmann::json& params) { return params.value("lock", true) && channel.ends_with(".lower"); },
            .reference = "- `lock` — `true`: it stays where it is let go, and goes down only while A/X is pressed; `false`: it falls when let go, and A/X is a button like the others\n",
            .all_channels = {{"lock", false}}};
}

}  // namespace anycockpit

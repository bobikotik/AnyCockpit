// Handbrake of a car, pulled up about an axis behind the hand. With a lock it stays on its teeth when let go, and goes down only
// while the button under the thumb (A/X) is pressed. Without one it falls as soon as it is let go: for drifting.
#include "controls/held.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace anycockpit {

namespace {

constexpr int kTeeth = 14;
constexpr float kFallSeconds = 0.12f;           // from the top to the bottom
constexpr float kOn = 0.2f, kOff = 0.1f;        // shares of the travel, for games that only know on and off
constexpr float kRefused = 0.12f;               // pushed so far down against the teeth: a thud

class Handbrake final : public HeldByOne {
public:
    explicit Handbrake(const nlohmann::json& p)
        : HeldByOne(p),
          swing_(p.at("swing_deg").get<float>()),
          pivot_(vec3(p.at("pivot"))),
          lock_(p.value("lock", true)) {
        if (!(swing_ >= 10 && swing_ <= 90)) throw std::runtime_error("handbrake: swing_deg must be 10..90");
    }

    bool drives() const override { return true; }

    void grab(const HandState& hand) override {
        held_ = true;
        from_ = hand.palm.p;
        base_ = value_;
        refused_ = false;
        stop_.reset(value_);
        hold(hand);
    }
    void hold(const HandState& hand) override {
        const float wanted = within_way(base_ + (swing_angle(hand.palm.p, pivot_) - swing_angle(from_, pivot_)) / swing_, 0, 1, base_);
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
        channels[id + ".on"] = as_button(on_);
        buttons_.publish(id, channels);
        channels.erase(id + ".trigger");
        if (lock_) channels[id + ".lower"].value = 0;  // it works the lock
    }

private:
    int tooth() const { return static_cast<int>(value_ * kTeeth + 0.001f); }
    Pose moved() const override { return about(pivot_, rotation({1, 0, 0}, swing_ * value_)); }
    void settle() { on_ = value_ >= (on_ ? kOff : kOn); }

    float swing_;  // degrees
    Vec3 pivot_;
    bool lock_;
    bool held_ = false, on_ = false, refused_ = false;
    float value_ = 0, base_ = 0;  // 1: pulled all the way; base_: at from_
    Vec3 from_;
    EndStop stop_;
    Haptic haptic_;
};

}  // namespace

Behavior handbrake_behavior() {
    return {.name = "handbrake", .make = make<Handbrake>, .section = Section::Vehicles, .place = translation({0.3f, -0.6f, -0.14f}),
            .channels = {{"value", "Lever", "SL0"}, {"on", "Pulled"}},
            .settings = {yes_no("lock", "Lock", true), {"swing_deg", "Travel, °", 20, 50, 5}, ministick_setting()},
            .unused = [](const std::string& channel, const nlohmann::json& params) { return params.value("lock", true) && channel.ends_with(".lower"); },
            .reference = "- `lock` — `true`: it stays where it is let go, and goes down only while A/X is pressed; `false`: it falls when let go, and A/X is a button like the others\n",
            .all_channels = {{"lock", false}}};
}

}  // namespace anycockpit

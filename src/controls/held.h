// What controls have in common, so that a new one only has to say what is its own.
//   HeldByOne   a handle for one hand with the buttons of the controller: a stick, a lever, a brake
//   HeldByTwo   for one hand or both, each with its own buttons: a wheel, a handlebar, a yoke
// Below them: small rules that everything that is moved by hand follows in the same way.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "controls/behaviors.h"
#include "core/feel.h"

namespace anycockpit {

constexpr float kShortPress = 0.12f;  // seconds; long enough for a game running at a low frame rate

// ---- small rules

// The end of a way must not have to be undone: pushed on beyond it, the lever answers at once on the way back.
// `base` is what the way of the hand is added to.
inline float within_way(float wanted, float low, float high, float& base) {
    const float in = std::clamp(wanted, low, high);
    base += in - wanted;
    return in;
}

// What is shown follows its place in about `settle` seconds, and is there once it is nearer than `near`.
inline float followed(float shown, float to, float near, float settle, float dt) {
    return std::fabs(to - shown) < near ? to : shown + (to - shown) * (1 - std::exp(-dt / settle));
}

// Back to the centre when let go: `rate` 1/s, but at least `least` a second.
inline float sprung(float value, float rate, float least, float dt) {
    const float step = std::max(std::fabs(value) * rate, least) * dt;
    return std::fabs(value) <= step ? 0 : value - std::copysign(step, value);
}

// The angle of a point about an axis along X behind the hand, degrees; + up.
inline float swing_angle(Vec3 at, Vec3 pivot) { return std::atan2(at.y - pivot.y, pivot.z - at.z) * kDegreesPerRadian; }

inline Channel as_button(bool on) { return {ChannelKind::Button, on ? 1.0f : 0.0f}; }

inline float axis_in(const std::map<std::string, float>& moves, const char* name) {  // for IControl::imitate
    const auto m = moves.find(name);
    return m == moves.end() ? 0.0f : std::clamp(m->second, -1.0f, 1.0f);
}

inline GripPoint grip_from_json(const nlohmann::json& params) {
    const auto& g = params.at("grip");
    return {vec3(g.at("center")), g.at("radius").get<float>()};
}

inline Label label_from_json(const nlohmann::json& params, float fit = kLabelFit) { return {params.value("label", ""), vec3(params.at("label_at")), 0.011f, fit}; }

Setting color_setting();                 // of a button or a handle
Vec3 glowing(Vec3 color);                // the same colour while it is on
Setting yes_no(const std::string& key, const std::string& name, bool usual);  // the usual one is the first choice
Setting ministick_setting();             // for everything with HeldButtons

// ---- bases

class HeldByOne : public IControl {
public:
    GripPoint grip() const override { return {moved().apply(grip_.center), grip_.radius}; }
    Pose part(const std::string& node) const override {
        if (const auto button = buttons_.part(node)) return moved() * *button;
        return without_side(node) == node_ ? moved() * buttons_.handle(node.ends_with("_left") ? 0 : 1) : Pose{};
    }
    Pose hand_anchor(int hand) const override { return moved() * buttons_.palm(hand).value_or(translation(grip_.center)); }
    bool seats_hand() const override { return buttons_.palm(0).has_value(); }
    const HeldButtons* held_buttons(int) const override { return &buttons_; }
    bool lit(const std::string& node) const override { return buttons_.lit(node); }
    std::vector<Tunable> tunables() const override {
        std::vector<Tunable> all = axes();
        buttons_.add_tunable(all);
        return all;
    }
    Haptic take_haptic(int) override { return std::exchange(haptic_, {}); }

protected:
    explicit HeldByOne(const nlohmann::json& params) : node_(params.value("moving_node", "handle")), grip_(grip_from_json(params)), buttons_(params) {}
    virtual Pose moved() const = 0;  // the handle, from where it stands in the model
    virtual std::vector<Tunable> axes() const { return {}; }  // its own ones
    void feel(Haptic h) { haptic_ = strongest(haptic_, h); }

    std::string node_;  // the handle in the model
    GripPoint grip_;
    HeldButtons buttons_;

private:
    Haptic haptic_;
};

// The nodes and channels of the left hand end in "_left" and ".left", those of the right one in "_right" and ".right".
class HeldByTwo : public IControl {
public:
    bool two_handed() const override { return true; }
    bool seats_hand() const override { return buttons_[0].palm(0).has_value(); }
    const HeldButtons* held_buttons(int hand) const override { return &buttons_[hand]; }
    bool lit(const std::string& node) const override { return buttons_[node.ends_with("_left") ? 0 : 1].lit(node); }
    std::vector<Tunable> tunables() const override {
        std::vector<Tunable> all = axes();
        const size_t own = all.size();
        for (const HeldButtons& b : buttons_) b.add_tunable(all);
        if (all.size() > own + 1) {  // one setting for both thumbs: the one that moves is shown
            all[own].deflection = std::max(all[own].deflection, all[own + 1].deflection);
            all.pop_back();
        }
        return all;
    }
    Haptic take_haptic(int hand) override { return std::exchange(haptic_[hand], {}); }

protected:
    explicit HeldByTwo(const nlohmann::json& params) : buttons_{HeldButtons{params}, HeldButtons{params}} {}
    virtual std::vector<Tunable> axes() const = 0;

    bool on(int hand) const { return on_[hand]; }
    bool held() const { return on_[0] || on_[1]; }
    void take(int hand) { on_[hand] = true, haptic_[hand] = {}; }
    void let_go(int hand) { on_[hand] = false, buttons_[hand].clear(); }
    void feel(int hand, Haptic h) { haptic_[hand] = strongest(haptic_[hand], h); }
    void feel(Haptic h) {  // through the control: every hand that is on it
        for (int hand = 0; hand < 2; ++hand)
            if (on_[hand]) feel(hand, h);
    }
    void tick_buttons(float dt) {
        for (HeldButtons& b : buttons_) b.tick(dt);
    }
    void publish_buttons(const std::string& id, Channels& channels, bool triggers) const {  // or else they are pedals
        for (int hand = 0; hand < 2; ++hand) {
            const std::string side = id + (hand ? ".right" : ".left");
            buttons_[hand].publish(side, channels);
            if (!triggers) channels.erase(side + ".trigger");
        }
    }

    // From the space of the model to that of the wheel or the bar; the head of the controller is in that already.
    static Pose from_model(const std::string& node, const Pose& frame) { return without_side(node) == kHead ? Pose{} : inverse(frame); }

    std::array<HeldButtons, 2> buttons_;

private:
    std::array<bool, 2> on_{};
    std::array<Haptic, 2> haptic_;
};

}  // namespace anycockpit

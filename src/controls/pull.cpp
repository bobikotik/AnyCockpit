// A handle that is pulled out of the panel: ejection, jettison, a fire handle. Channel "on": it is pulled out. It only counts near
// the end of its way, so that touching it does nothing. Let go, it goes back; or, with "stays", it stays out until pushed in.
#include "controls/behaviors.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "core/feel.h"

namespace anycockpit {

namespace {

constexpr float kOn = 0.85f, kOff = 0.5f;     // shares of the way
constexpr float kBackSeconds = 0.15f;         // from the end into the panel
constexpr float kPulse = 0.12f, kGap = 0.12f;  // seconds; long enough for a game running at a low frame rate

class Pull final : public IControl {
public:
    explicit Pull(const nlohmann::json& p)
        : node_(p.value("moving_node", "handle")), way_(p.at("way").get<float>()),
          grip_{vec3(p.at("grip").at("center")), p.at("grip").at("radius").get<float>()}, color_(vec3(p.at("color"))),
          stays_(p.value("stays", false)), label_{p.value("label", ""), vec3(p.at("label_at")), 0.011f, 2 * kLabelFit} {
        if (!(way_ >= 0.02f && way_ <= 0.2f)) throw std::runtime_error("pull: way must be 0.02..0.2");
        const std::string signal = p.value("signal", "held");
        if (signal != "held" && signal != "once" && signal != "three") throw std::runtime_error("pull: signal must be \"held\", \"once\" or \"three\"");
        presses_ = signal == "once" ? 1 : signal == "three" ? 3 : 0;
    }

    GripPoint grip() const override { return {moved().apply(grip_.center), grip_.radius}; }
    void grab(const HandState& hand) override {
        held_ = true;
        from_ = hand.palm.p.y;
        base_ = out_;
        steps_.reset({0, out_ * way_, 0});
        stop_.reset(out_);
    }
    void hold(const HandState& hand) override {
        const float wanted = base_ + (hand.palm.p.y - from_) / way_;
        out_ = std::clamp(wanted, 0.0f, 1.0f);
        base_ += out_ - wanted;  // beyond the end: on the way back it answers at once
        if (steps_.update({0, out_ * way_, 0})) feel(haptic::step(0.3f + 0.5f * out_));  // harder and harder
        settle();
        if (stop_.update(out_)) feel(haptic::kStop);
    }
    void release(int) override { held_ = false; }
    void tick(float dt) override {
        sent_for_ += dt;
        if (held_) return;
        const float to = stays_ && on_ ? 1.0f : 0.0f, step = dt / kBackSeconds;
        out_ += std::clamp(to - out_, -step, step);
        settle();
    }
    void publish(const std::string& id, Channels& channels) const override {
        const bool pulse = sent_for_ < static_cast<float>(presses_) * (kPulse + kGap) && std::fmod(sent_for_, kPulse + kGap) < kPulse;
        channels[id + ".on"] = {ChannelKind::Button, (presses_ ? pulse : on_) ? 1.0f : 0.0f};
    }
    Pose part(const std::string& node) const override { return node.rfind(node_, 0) == 0 ? moved() : Pose{}; }
    std::optional<Vec3> tint(const std::string& node) const override { return node == node_ ? std::optional(on_ ? color_ * 1.6f + Vec3{0.12f, 0.12f, 0.12f} : color_) : std::nullopt; }
    Pose hand_anchor(int) const override { return translation(grip().center); }
    void decorate(Decoration& d) const override {
        d.labels.push_back(label_);
        const float top = grip_.center.y + out_ * way_, half = (top - kPlate) / 2;  // the rods; nothing is seen under a panel
        for (const float side : {-1.0f, 1.0f}) d.blocks.push_back({{side * 0.031f, kPlate + half, grip_.center.z}, {0.003f, half, 0.004f}, {0.33f, 0.35f, 0.38f}});
    }
    Haptic take_haptic(int) override { return std::exchange(haptic_, {}); }

private:
    static constexpr float kPlate = 0.0075f;  // its height
    Pose moved() const { return translation({0, out_ * way_, 0}); }
    void feel(Haptic h) { haptic_ = strongest(haptic_, h); }
    void settle() {
        const bool on = out_ >= (on_ ? kOff : kOn);
        if (on == std::exchange(on_, on)) return;
        feel(on ? haptic::kLock : haptic::kUnlock);
        if (on) sent_for_ = 0;
    }

    std::string node_;
    float way_;  // metres
    GripPoint grip_;
    Vec3 color_;
    bool stays_;
    int presses_ = 0;  // 0: on for as long as it is out
    Label label_;
    bool held_ = false, on_ = false;
    float out_ = 0, base_ = 0, from_ = 0;  // shares of the way; metres
    float sent_for_ = 1e6f;                // seconds since it was pulled
    Ratchet steps_{0.007f};
    EndStop stop_;
    Haptic haptic_;
};

}  // namespace

Behavior pull_behavior() {
    using nlohmann::json;
    return {.name = "pull", .make = make<Pull>, .shelf = Behavior::Shelf::ForPanels, .label = "PULL",
            .settings = {{"stays", "Let go", 0, 0, 0, {{"goes back", false}, {"stays out", true}}},
                         {"signal", "Signal", 0, 0, 0, {{"while out", "held"}, {"once", "once"}, {"three times", "three"}}},
                         {"color", "Colour", 0, 0, 0, {{"red", json::array({0.6, 0.04, 0.02})}, {"yellow", json::array({0.75, 0.35, 0.02})},
                                                       {"green", json::array({0.03, 0.55, 0.1})}, {"blue", json::array({0.03, 0.2, 0.7})}}}},
            .stands = [](const std::string&, const json& params) { return params.value("signal", "held") == "held"; },
            .reference = "\nIt counts from 85 % of its way of 7 cm. `\"signal\": \"three\"` presses three times in a row, for games that eject only then.\n"};
}

}  // namespace anycockpit

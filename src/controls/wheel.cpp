// Steering wheel, held by one hand or both. "held": "rim": anywhere on it, the hands may slide and it turns as often as its
// range allows; the heads with the buttons go along the rim with the hands. "sides": each hand on its own grip, as in a racing car.
#include "controls/behaviors.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <string_view>
#include <utility>

#include "core/feel.h"

namespace anycockpit {

namespace {

constexpr float kDeadHub = 0.25f;  // share of the rim's radius: closer to the hub the angle of a hand means nothing
constexpr float kReturnRate = 3, kReturnLeast = 60;  // 1/s, degrees/s
constexpr float kParkRate = 8;       // 1/s, of a head whose hand has let go
constexpr float kPaddleSwing = 7;    // degrees
constexpr float kGapFrom = 7, kGapTo = 36.5f, kPiece = 5;  // degrees above a hand where its head is in the rim, and a piece of the rim: make_models.py

constexpr std::string_view kRim = "rim_";

float wrapped(float degrees) { return std::remainder(degrees, 360.0f); }

class Wheel final : public IControl {
public:
    explicit Wheel(const nlohmann::json& p)
        : node_(p.value("moving_node", "wheel")),
          frame_(translation(vec3(p.at("center"))) * rotation({1, 0, 0}, -p.value("rake_deg", 0.0f))),
          rim_(p.at("rim").get<float>()),
          reach_(p.at("grip_radius").get<float>()),
          stop_at_(p.value("range_deg", 540.0f) / 2),
          response_(response_from(p, "steer", {0, p.value("curve", 1.0f)})),
          returns_(p.value("returns", true)),
          sides_(p.value("held", "rim") == "sides"),
          paddle_(p.contains("paddle_pivot") ? vec3(p.at("paddle_pivot")) : Vec3{}),
          hands_{Hand{p}, Hand{p}} {
        if (!(rim_ > 0.02f) || !(stop_at_ > 0)) throw std::runtime_error("wheel: rim and range_deg must be positive");
        if (!sides_ && p.value("held", "rim") != "rim") throw std::runtime_error("wheel: held must be \"rim\" or \"sides\"");
    }

    bool two_handed() const override { return true; }
    bool drives() const override { return true; }
    void pedals(float left, float right) override { brake_ = left, gas_ = right; }

    GripPoint grip() const override { return sides_ ? grip_near({}, 1) : GripPoint{frame_.apply({0, -rim_, 0}), reach_}; }
    GripPoint grip_near(Vec3 palm, int hand) const override {
        if (sides_) return {turned(-angle_ + side(hand)).apply({rim_, 0, 0}), reach_};
        Vec3 v = inverse(frame_).apply(palm);
        v.z = 0;
        const float r = length(v);
        return r < 0.01f ? grip() : GripPoint{frame_.apply(v * (rim_ / r)), reach_};
    }

    void grab(const HandState& s) override {
        Hand& h = hands_[s.hand];
        if (!held()) {
            steps_.reset({angle_, 0, 0});
            stop_.reset(angle_ / stop_at_);
            away_ = false;
        }
        h.on = true;
        h.at = angle_of(s.palm.p).value_or(-90);
        h.haptic = {};
        settle();
        hold(s);
    }
    // Each hand turns the wheel by its own way round the hub, two hands by the mean of theirs. The hands themselves are
    // free to slide along the rim, so pushing on past the end stop does not have to be undone. On side grips they are fast.
    void hold(const HandState& s) override {
        Hand& h = hands_[s.hand];
        if (const auto at = angle_of(s.palm.p)) {
            const float moved = wrapped(*at - h.at);
            h.at = *at;
            h.wants -= moved;
            const Hand& other = hands_[1 - s.hand];
            const float wanted = !sides_ ? angle_ - (other.on ? moved / 2 : moved) : other.on ? (h.wants + other.wants) / 2 : h.wants;
            angle_ = std::clamp(wanted, -stop_at_, stop_at_);
        }
        h.haptic = strongest(h.haptic, h.buttons.update(s, true));  // the trigger is a pedal, not a button
        const Haptic felt = movement();
        for (Hand& each : hands_)
            if (each.on) each.haptic = strongest(each.haptic, felt);
    }
    void release(int hand) override {
        Hand& h = hands_[hand];
        h.on = false;
        h.buttons.clear();
        h.slid = wrapped(h.at - side(hand) + angle_);
        settle();
    }
    void tick(float dt) override {
        for (Hand& h : hands_) {
            h.buttons.tick(dt);
            h.slid = std::fabs(h.slid) < 0.1f ? 0 : h.slid * std::exp(-kParkRate * dt);
        }
        if (!returns_ || held()) return;
        const float step = std::max(std::fabs(angle_) * kReturnRate, kReturnLeast) * dt;
        angle_ = std::fabs(angle_) <= step ? 0 : angle_ - std::copysign(step, angle_);
    }

    void publish(const std::string& id, Channels& channels) const override {
        channels[id + ".steer"] = {ChannelKind::Axis, response_.apply(angle_ / stop_at_)};  // + right
        channels[id + ".gas"] = {ChannelKind::Slider, gas_};
        channels[id + ".brake"] = {ChannelKind::Slider, brake_};
        for (int n = 0; n < 2; ++n) {
            const std::string side = id + (n ? ".right" : ".left");
            hands_[n].buttons.publish(side, channels);
            channels.erase(side + ".trigger");
        }
    }
    std::vector<Tunable> tunables() const override {
        std::vector<Tunable> all{{"steer", response_, angle_ / stop_at_}};
        const size_t own = all.size();
        for (const Hand& h : hands_) h.buttons.add_tunable(all);
        if (all.size() > own + 1) {  // one setting for both thumbs: the one that moves is shown
            all[own].deflection = std::max(all[own].deflection, all[own + 1].deflection);
            all.pop_back();
        }
        return all;
    }
    Pose part(const std::string& node) const override {
        if (node == node_ || node.starts_with(kRim)) return turned(-angle_) * inverse(frame_);
        const int hand = node.ends_with("_left") ? 0 : node.ends_with("_right") ? 1 : -1;
        if (hand < 0) return {};
        if (without_side(node) == "paddle") {
            const Vec3 pivot{hand ? paddle_.x : -paddle_.x, paddle_.y, paddle_.z};
            const float pull = hand ? gas_ : brake_;
            return turned(-angle_) * translation(pivot) * rotation({0, 1, 0}, (hand ? -kPaddleSwing : kPaddleSwing) * pull) * translation(pivot * -1.0f) * inverse(frame_);
        }
        return turned(head_at(hand)) * hands_[hand].buttons.part(node).value_or(Pose{}) * inverse(frame_);
    }
    bool hidden(const std::string& node) const override {
        if (!node.starts_with(kRim)) return false;
        const float at = kPiece * static_cast<float>(std::atoi(node.c_str() + kRim.size())) - angle_;
        for (int hand = 0; hand < 2; ++hand) {
            const float above = wrapped(at - side(hand) - head_at(hand)) * (hand ? 1.0f : -1.0f);
            if (above > kGapFrom && above < kGapTo) return true;
        }
        return false;
    }
    bool lit(const std::string& node) const override { return node != node_ && hands_[node.ends_with("_left") ? 0 : 1].buttons.lit(node); }
    bool seats_hand() const override { return hands_[0].buttons.palm(0).has_value(); }
    Pose hand_anchor(int hand) const override {
        if (const auto palm = hands_[hand].buttons.palm(hand)) return turned(head_at(hand)) * *palm;
        return turned(sides_ ? side(hand) - angle_ : hands_[hand].at) * translation({rim_, 0, 0});
    }
    Haptic take_haptic(int hand) override { return std::exchange(hands_[hand].haptic, {}); }

private:
    struct Hand {
        explicit Hand(const nlohmann::json& params) : buttons(params) {}
        bool on = false;
        float at = 0;  // where it is on the rim: degrees, counterclockwise from the right
        float wants = 0;  // the angle of the wheel by this hand alone, also past the stops
        float slid = 0;   // how far its head still is from its place on the wheel, after letting go
        Haptic haptic;
        HeldButtons buttons;
    };

    bool held() const { return hands_[0].on || hands_[1].on; }
    static float side(int hand) { return hand ? 0.0f : 180.0f; }
    Pose turned(float degrees) const { return frame_ * rotation({0, 0, 1}, degrees); }
    // By how much the head of a hand is turned from where it is in the model.
    float head_at(int hand) const {
        const Hand& h = hands_[hand];
        return h.on && !sides_ ? h.at - side(hand) : (sides_ ? 0 : h.slid) - angle_;
    }
    void settle() {  // a hand that comes or goes does not turn it
        for (Hand& h : hands_) h.wants = angle_;
    }
    std::optional<float> angle_of(Vec3 palm) const {
        const Vec3 v = inverse(frame_).apply(palm);
        if (std::hypot(v.x, v.y) < rim_ * kDeadHub) return std::nullopt;
        return std::atan2(v.y, v.x) * kDegreesPerRadian;
    }
    Haptic movement() {
        Haptic felt;
        if (steps_.update({angle_, 0, 0})) felt = haptic::step(0.15f + 0.15f * std::fabs(angle_) / stop_at_);
        // Straight ahead can be felt, also when the wheel is swung through it.
        if (std::fabs(angle_) > 15) {
            if (away_ && (angle_ > 0) != right_) felt = haptic::kCentre;
            away_ = true;
            right_ = angle_ > 0;
        } else if (away_ && (std::fabs(angle_) < 2 || (angle_ > 0) != right_)) {
            away_ = false;
            felt = haptic::kCentre;
        }
        return stop_.update(angle_ / stop_at_) ? haptic::kStop : felt;
    }

    std::string node_;
    Pose frame_;  // of the rim: it lies in the XY plane and +Z looks at the driver
    float rim_, reach_, stop_at_;
    Response response_;
    bool returns_, sides_;
    Vec3 paddle_;  // the axis of the right paddle, in the frame of the rim
    std::array<Hand, 2> hands_;
    float angle_ = 0;  // degrees, + right
    float gas_ = 0, brake_ = 0;
    Ratchet steps_{10};
    EndStop stop_;
    bool away_ = false, right_ = false;
};

}  // namespace

Behavior wheel_behavior() {
    return {.name = "wheel", .make = make<Wheel>, .shelf = Behavior::Shelf::Held, .place = translation({0, -0.35f, -0.45f}),
            .settings = {{"range_deg", "Lock to lock, °", 180, 1080, 90},
                         {"returns", "Returns to centre", 0, 0, 0, {{"yes", true}, {"no", false}}},
                         ministick_setting()},
            .more = {"curve", "held", "paddle_pivot"},
            .reference = "- `held`: `\"rim\"`, the hands may take it anywhere and slide; `\"sides\"`, each hand has its own grip and stays on it. It belongs to the model.\n"};
}

}  // namespace anycockpit

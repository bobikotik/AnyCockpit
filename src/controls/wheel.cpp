// Steering wheel, held by one hand or both. "held": "rim": anywhere on it, the hands may slide and it turns as often as its
// range allows; the heads with the buttons go along the rim with the hands. "sides": each hand on its own grip, as in a racing car.
#include "controls/held.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <string_view>
#include <utility>

namespace anycockpit {

namespace {

constexpr float kDeadHub = 0.25f;  // share of the rim's radius: closer to the hub the angle of a hand means nothing
constexpr float kReturnRate = 3, kReturnLeast = 60;  // 1/s, degrees/s
constexpr float kParkRate = 8;       // 1/s, of a head whose hand has let go
constexpr float kPaddleSwing = 7;    // degrees
constexpr float kGapFrom = 7, kGapTo = 36.5f, kPiece = 5;  // degrees above a hand where its head is in the rim, and a piece of the rim: make_models.py

constexpr std::string_view kRim = "rim_";

float wrapped(float degrees) { return std::remainder(degrees, 360.0f); }

class Wheel final : public HeldByTwo {
public:
    explicit Wheel(const nlohmann::json& p)
        : HeldByTwo(p),
          node_(p.value("moving_node", "wheel")),
          frame_(translation(vec3(p.at("center"))) * rotation({1, 0, 0}, -p.value("rake_deg", 0.0f))),
          rim_(p.at("rim").get<float>()),
          reach_(p.at("grip_radius").get<float>()),
          stop_at_(p.value("range_deg", 540.0f) / 2),
          response_(response_from(p, "steer", {0, p.value("curve", 1.0f)})),
          returns_(p.value("returns", true)),
          sides_(p.value("held", "rim") == "sides"),
          paddle_(p.contains("paddle_pivot") ? vec3(p.at("paddle_pivot")) : Vec3{}) {
        if (!(rim_ > 0.02f) || !(stop_at_ > 0)) throw std::runtime_error("wheel: rim and range_deg must be positive");
        if (!sides_ && p.value("held", "rim") != "rim") throw std::runtime_error("wheel: held must be \"rim\" or \"sides\"");
    }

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
        take(s.hand);
        h.at = angle_of(s.palm.p).value_or(-90);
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
            const bool both = on(1 - s.hand);
            const float wanted = !sides_ ? angle_ - (both ? moved / 2 : moved) : both ? (h.wants + hands_[1 - s.hand].wants) / 2 : h.wants;
            angle_ = std::clamp(wanted, -stop_at_, stop_at_);
        }
        feel(s.hand, buttons_[s.hand].update(s, true));  // the trigger is a pedal, not a button
        feel(movement());
    }
    void release(int hand) override {
        Hand& h = hands_[hand];
        let_go(hand);
        h.slid = wrapped(h.at - side(hand) + angle_);
        settle();
    }
    void tick(float dt) override {
        tick_buttons(dt);
        for (Hand& h : hands_) h.slid = std::fabs(h.slid) < 0.1f ? 0 : h.slid * std::exp(-kParkRate * dt);
        if (returns_ && !held()) angle_ = sprung(angle_, kReturnRate, kReturnLeast, dt);
    }

    void publish(const std::string& id, Channels& channels) const override {
        channels[id + ".steer"] = {ChannelKind::Axis, response_.apply(angle_ / stop_at_)};  // + right
        channels[id + ".gas"] = {ChannelKind::Slider, gas_};
        channels[id + ".brake"] = {ChannelKind::Slider, brake_};
        publish_buttons(id, channels, false);
    }
    Vec3 steering() const override { return {angle_ / stop_at_, 0, 0}; }
    Pose part(const std::string& node) const override {
        if (node == node_ || node.starts_with(kRim)) return turned(-angle_) * inverse(frame_);
        const int hand = node.ends_with("_left") ? 0 : node.ends_with("_right") ? 1 : -1;
        if (hand < 0) return {};
        if (without_side(node) == "paddle") {
            const Vec3 pivot{hand ? paddle_.x : -paddle_.x, paddle_.y, paddle_.z};
            const float pull = hand ? gas_ : brake_;
            return turned(-angle_) * about(pivot, rotation({0, 1, 0}, (hand ? -kPaddleSwing : kPaddleSwing) * pull)) * inverse(frame_);
        }
        return turned(head_at(hand)) * buttons_[hand].part(node).value_or(Pose{}) * from_model(node, frame_);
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
    Pose hand_anchor(int hand) const override {
        if (const auto palm = buttons_[hand].palm(hand)) return turned(head_at(hand)) * *palm;
        return turned(sides_ ? side(hand) - angle_ : hands_[hand].at) * translation({rim_, 0, 0});
    }

private:
    std::vector<Tunable> axes() const override { return {{"steer", response_, angle_ / stop_at_}}; }

    struct Hand {
        float at = 0;  // where it is on the rim: degrees, counterclockwise from the right
        float wants = 0;  // the angle of the wheel by this hand alone, also past the stops
        float slid = 0;   // how far its head still is from its place on the wheel, after letting go
    };

    static float side(int hand) { return hand ? 0.0f : 180.0f; }
    Pose turned(float degrees) const { return frame_ * rotation({0, 0, 1}, degrees); }
    // By how much the head of a hand is turned from where it is in the model.
    float head_at(int hand) const {
        const Hand& h = hands_[hand];
        return on(hand) && !sides_ ? h.at - side(hand) : (sides_ ? 0 : h.slid) - angle_;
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
    return {.name = "wheel", .make = make<Wheel>, .section = Section::Vehicles, .place = translation({0, -0.35f, -0.45f}),
            .channels = {{"steer", "Steering", "X"}, {"gas", "Gas", "Y"}, {"brake", "Brake", "Z"}},
            .settings = {explained({"range_deg", "Lock to lock, °", 180, 1080, 90}, "The whole turn from one stop to the other, as in the game"),
                         explained(yes_no("returns", "Returns to centre", true), "Let go: back to the centre, or it stays as it was"),
                         ministick_setting()},
            .more = {"curve", "held", "paddle_pivot"},
            .reference = "- `held`: `\"rim\"`, the hands may take it anywhere and slide; `\"sides\"`, each hand has its own grip and stays on it. It belongs to the model.\n"};
}

}  // namespace anycockpit

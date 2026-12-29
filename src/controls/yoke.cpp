// Yoke of an airliner or a light aircraft: turning it is the roll, pulling and pushing it along its shaft the pitch. Held by one hand
// or both, each on its own grip. The triggers are buttons or, for those without pedals, the rudder.
#include "controls/held.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace anycockpit {

namespace {

constexpr float kDeadHub = 0.03f;  // metres: closer to the shaft the angle of a hand means nothing
constexpr float kReturnRate = 5, kReturnLeast = 0.4f;  // 1/s, shares of the way per second

class Yoke final : public HeldByTwo {
public:
    explicit Yoke(const nlohmann::json& p)
        : HeldByTwo(p),
          frame_(translation(vec3(p.at("center"))) * rotation({1, 0, 0}, -p.value("rake_deg", 0.0f))),
          rim_(p.at("rim").get<float>()),
          reach_(p.at("grip_radius").get<float>()),
          turn_(p.value("range_deg", 180.0f) / 2),
          way_(p.value("travel_cm", 14.0f) / 200),
          x_(response_from(p, "x", usual(p))),
          y_(response_from(p, "y", usual(p))),
          returns_(p.value("returns", true)) {
        const std::string triggers = p.value("triggers", "buttons");
        if (triggers != "buttons" && triggers != "rudder") throw std::runtime_error("yoke: triggers must be \"buttons\" or \"rudder\"");
        rudder_ = triggers == "rudder";
        if (!(rim_ > kDeadHub) || !(turn_ > 0 && turn_ < 180) || !(way_ > 0)) throw std::runtime_error("yoke: rim, range_deg and travel_cm must be positive, range_deg less than 360");
    }

    GripPoint grip() const override { return grip_near({}, 1); }
    GripPoint grip_near(Vec3, int hand) const override { return {moved().apply({hand ? rim_ : -rim_, 0, 0}), reach_}; }

    void grab(const HandState& s) override {
        if (!held()) {
            steps_.reset({roll_, pitch_, 0});
            for (int i = 0; i < 2; ++i) stops_[i].reset(i ? pitch_ : roll_);
            away_ = std::hypot(roll_, pitch_) > 0.05f;
        }
        Hand& h = hands_[s.hand];
        take(s.hand);
        const Vec3 at = inverse(frame_).apply(s.palm.p);
        h.at = angle_of(at).value_or(s.hand ? 0.0f : 180.0f);
        h.z = at.z;
        settle();
        hold(s);
    }
    // The hands are fast to the grips: the way past a stop has to be undone, so that the same pose is always the same deflection.
    // Two hands move it by the mean of theirs.
    void hold(const HandState& s) override {
        Hand& h = hands_[s.hand];
        const Vec3 at = inverse(frame_).apply(s.palm.p);
        if (const auto now = angle_of(at)) h.turned -= std::remainder(*now - std::exchange(h.at, *now), 360.0f);
        h.pulled += at.z - std::exchange(h.z, at.z);
        float turned = 0, pulled = 0, count = 0;
        for (int n = 0; n < 2; ++n)
            if (on(n)) turned += hands_[n].turned, pulled += hands_[n].pulled, ++count;
        roll_ = std::clamp(turned / count / turn_, -1.0f, 1.0f);
        pitch_ = std::clamp(pulled / count / way_, -1.0f, 1.0f);
        feel(movement());
        h.pull = std::clamp(s.trigger, 0.0f, 1.0f);
        feel(s.hand, buttons_[s.hand].update(s, rudder_));
    }
    void release(int hand) override {
        let_go(hand);
        hands_[hand].pull = 0;
        settle();
    }
    void tick(float dt) override {
        tick_buttons(dt);
        if (!returns_ || follows_ || held()) return;
        for (float* each : {&roll_, &pitch_}) *each = sprung(*each, kReturnRate, kReturnLeast, dt);
    }

    void publish(const std::string& id, Channels& channels) const override {
        channels[id + ".x"] = {ChannelKind::Axis, x_.apply(roll_)};   // + right
        channels[id + ".y"] = {ChannelKind::Axis, y_.apply(pitch_)};  // + pulled back
        channels[id + ".rudder"] = {ChannelKind::Axis, rudder_ ? hands_[1].pull - hands_[0].pull : 0};  // + right
        publish_buttons(id, channels, true);
    }
    Vec3 steering() const override { return {roll_, pitch_, 0}; }
    std::vector<std::string> followers() const override { return {"x", "y"}; }
    void imitate(const std::map<std::string, float>& moves) override {
        roll_ = axis_in(moves, "x"), pitch_ = axis_in(moves, "y");
        follows_ = true;
    }
    Pose part(const std::string& node) const override {
        Pose own;
        if (node.ends_with("_left")) own = buttons_[0].part(node).value_or(Pose{});
        else if (node.ends_with("_right")) own = buttons_[1].part(node).value_or(Pose{});
        else if (node != "yoke") return {};
        return moved() * own * from_model(node, frame_);
    }
    Pose hand_anchor(int hand) const override { return moved() * buttons_[hand].palm(hand).value_or(translation({hand ? rim_ : -rim_, 0, 0})); }

private:
    std::vector<Tunable> axes() const override { return {{"x", x_, roll_}, {"y", y_, pitch_}}; }

    struct Hand {
        float at = 0, z = 0;  // where it is: degrees round the shaft, counterclockwise from the right, and metres along it
        float turned = 0, pulled = 0;  // where the yoke would be by this hand alone, also past the stops: degrees and metres
        float pull = 0;  // of the trigger
    };

    static Response usual(const nlohmann::json& p) { return {p.value("deadzone", 0.04f), p.value("curve", 1.2f)}; }
    Pose moved() const { return frame_ * translation({0, 0, pitch_ * way_}) * rotation({0, 0, 1}, -roll_ * turn_); }
    void settle() {  // a hand that comes or goes does not move it
        for (Hand& h : hands_) h.turned = roll_ * turn_, h.pulled = pitch_ * way_;
    }
    static std::optional<float> angle_of(Vec3 at) {
        if (std::hypot(at.x, at.y) < kDeadHub) return std::nullopt;
        return std::atan2(at.y, at.x) * kDegreesPerRadian;
    }
    Haptic movement() {
        Haptic felt;
        const float away = std::min(std::hypot(roll_, pitch_), 1.0f);
        if (steps_.update({roll_, pitch_, 0})) felt = haptic::step(0.12f + 0.2f * away);
        if (away > 0.2f) away_ = true;
        else if (away_ && away < 0.05f) {
            away_ = false;
            felt = haptic::kCentre;
        }
        for (int i = 0; i < 2; ++i)
            if (stops_[i].update(i ? pitch_ : roll_)) felt = haptic::kStop;
        return felt;
    }

    Pose frame_;  // of the yoke in the middle: it lies in the XY plane, the shaft along Z, and +Z looks at the pilot
    float rim_, reach_, turn_, way_;  // to a stop: degrees, metres
    Response x_, y_;
    bool returns_, rudder_ = false, follows_ = false;
    std::array<Hand, 2> hands_;
    float roll_ = 0, pitch_ = 0;  // -1..1
    Ratchet steps_{0.12f};
    EndStop stops_[2];
    bool away_ = false;
};

}  // namespace

Behavior yoke_behavior() {
    return {.name = "yoke", .make = make<Yoke>, .section = Section::Sticks, .place = translation({0, -0.36f, -0.42f}),
            .channels = {{"x", "Roll", "X"}, {"y", "Pitch", "Y"}, {"rudder", "Rudder", "RZ"}},
            .settings = {{"range_deg", "Stop to stop, °", 90, 270, 30},
                         {"travel_cm", "Push and pull, cm", 8, 16, 2},
                         explained(yes_no("returns", "Returns to centre", true), "Let go: back to the centre, or it stays as it was"),
                         explained({"triggers", "Triggers", 0, 0, 0, {{"buttons", "buttons"}, {"rudder", "rudder"}}}, "Both triggers are buttons, or together the rudder"),
                         ministick_setting()},
            .more = {"deadzone", "curve"},
            .unused = [](const std::string& channel, const nlohmann::json& params) {
                return params.value("triggers", "buttons") == "rudder" ? channel.ends_with(".trigger") : channel.ends_with(".rudder");
            }};
}

}  // namespace anycockpit

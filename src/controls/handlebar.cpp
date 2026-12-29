// Handlebar of a motorcycle: turns about a raked axis, each hand on its own grip. The right grip is the throttle, the
// triggers are the levers in front of the grips. If it leans, the slope of the line between the hands is the lean of the
// motorcycle: a rider who leans into a turn takes the hands along, one lower and one higher.
#include "controls/held.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace anycockpit {

namespace {

constexpr float kDeadHub = 0.08f;  // metres: closer to the axis the angle of a hand means nothing
constexpr float kReturnRate = 6, kReturnLeast = 40;  // 1/s, degrees/s
constexpr float kLeverSwing = 14;  // degrees
constexpr Vec3 kUp{0, 1, 0};

// How far `to` is turned from `from` about `axis`, whatever else the hand does meanwhile. Degrees.
float turned_about(Vec3 axis, const Pose& from, const Pose& to) {
    const Pose r = to * inverse(from);
    const Vec3 v{r.m[2][1] - r.m[1][2], r.m[0][2] - r.m[2][0], r.m[1][0] - r.m[0][1]};
    return 2 * std::atan2(dot(v, axis), 1 + r.m[0][0] + r.m[1][1] + r.m[2][2]) * kDegreesPerRadian;
}

class Handlebar final : public HeldByTwo {
public:
    explicit Handlebar(const nlohmann::json& p)
        : HeldByTwo(p),
          frame_(translation(vec3(p.at("center"))) * rotation({1, 0, 0}, p.value("rake_deg", 0.0f))),
          grip_(vec3(p.at("grip").at("center"))),
          lever_(vec3(p.at("lever_pivot"))),
          reach_(p.at("grip").at("radius").get<float>()),
          stop_at_(p.value("range_deg", 70.0f) / 2),
          throttle_deg_(p.value("throttle_deg", 50.0f)),
          along_((rotation(kUp, -p.value("sweep_deg", 0.0f)) * rotation({0, 0, 1}, -p.value("drop_deg", 0.0f))).rotate({1, 0, 0})),
          steer_(response_from(p, "steer", {p.value("deadzone", 0.04f), p.value("curve", 1.0f)})),
          gas_response_(response_from(p, "gas", {0.05f, 1})),
          lean_response_(response_from(p, "lean", {0.1f, 1.2f})),
          lean_stop_(p.value("lean_deg", 25.0f)) {
        const std::string throttle = p.value("throttle", "twist");
        if (throttle != "twist" && throttle != "trigger") throw std::runtime_error("handlebar: throttle must be \"twist\" or \"trigger\"");
        twist_ = throttle == "twist";
        const std::string lean = p.value("lean", "off");
        if (lean != "off" && lean != "steer" && lean != "both" && lean != "axis") throw std::runtime_error("handlebar: lean must be \"off\", \"steer\", \"both\" or \"axis\"");
        leans_ = lean != "off", lean_steers_ = lean == "steer" || lean == "both", bar_steers_ = lean != "steer";
        if (!(lean_stop_ > 0 && lean_stop_ < 80)) throw std::runtime_error("handlebar: lean_deg must be 0..80");
        if (!(grip_.x > kDeadHub)) throw std::runtime_error("handlebar: the grip must be to the right of the axis");
        if (!(stop_at_ > 0 && stop_at_ < 80) || !(throttle_deg_ > 0)) throw std::runtime_error("handlebar: range_deg must be 0..160 and throttle_deg positive");
    }

    bool drives() const override { return true; }
    void pedals(float left, float right) override { pull_ = {left, right}; }

    GripPoint grip() const override { return grip_near({}, 1); }
    GripPoint grip_near(Vec3, int hand) const override { return {bar().apply(mirrored(grip_, hand)), reach_}; }

    void grab(const HandState& s) override {
        if (!held()) {
            steps_.reset({turn() * stop_at_, 0, 0});
            stop_.reset(turn());
            away_ = false;
        }
        Hand& h = hands_[s.hand];
        take(s.hand);
        h.palm = s.palm.p;
        h.at = angle_of(s).value_or(0);
        settle();
        if (s.hand == 1) {
            at_grab_ = inverse(bar()) * s.palm;
            slipped_ = rolled_ = 0;
            clicks_.reset({});
            throttle_stop_.reset(0);
        }
        hold(s);
    }
    // The hands are fast to the grips, so unlike with a wheel the way past a stop has to be undone: straight hands are
    // always a straight bar. Two hands turn it by the mean of theirs, pushing both forward does nothing.
    void hold(const HandState& s) override {
        Hand& h = hands_[s.hand];
        h.palm = s.palm.p;
        if (const auto at = angle_of(s)) h.at = *at;
        if (leans_) {
            if (const auto now = slope()) {
                angle_ = std::clamp(now->bar + zero_.bar, -stop_at_, stop_at_);
                lean_ = std::clamp(now->lean + zero_.lean, -lean_stop_, lean_stop_);
            }
        } else {
            float sum = 0, count = 0;
            for (int n = 0; n < 2; ++n)
                if (on(n)) sum += hands_[n].at + hands_[n].zero, ++count;
            angle_ = std::clamp(sum / count, -stop_at_, stop_at_);
        }
        feel(movement());
        if (s.hand == 1 && twist_) feel(1, roll(s));
        feel(s.hand, buttons_[s.hand].update(s, true));  // the trigger is a lever, not a button
    }
    void release(int hand) override {
        let_go(hand);
        if (hand == 1) rolled_ = 0;  // it springs shut
        settle();
    }
    void tick(float dt) override {
        tick_buttons(dt);
        if (held()) return;
        for (float* each : {&angle_, &lean_}) *each = sprung(*each, kReturnRate, kReturnLeast, dt);
    }

    void publish(const std::string& id, Channels& channels) const override {
        channels[id + ".steer"] = {ChannelKind::Axis, turn_sent()};  // + right
        channels[id + ".lean"] = {ChannelKind::Axis, leans_ && !lean_steers_ ? lean_response_.apply(lean_ / lean_stop_) : 0};  // + right
        channels[id + ".gas"] = {ChannelKind::Slider, twist_ ? gas_response_.apply(rolled_) : pull_[1]};
        channels[id + ".brake"] = {ChannelKind::Slider, twist_ ? pull_[1] : pull_[0]};
        channels[id + ".clutch"] = {ChannelKind::Slider, twist_ ? pull_[0] : 0};
        publish_buttons(id, channels, false);
    }
    Vec3 steering() const override { return {angle_ / stop_at_, 0, 0}; }
    Pose part(const std::string& node) const override {
        Pose own;
        if (node == "throttle") own = sleeve();
        else if (node == "brake_lever") own = swing(1);
        else if (node == "clutch_lever") own = swing(0);
        else if (node.ends_with("_left")) own = buttons_[0].part(node).value_or(Pose{});
        else if (node.ends_with("_right")) own = sleeve() * buttons_[1].part(node).value_or(Pose{});  // under the thumb, whatever the wrist does
        else if (node != "bar") return {};
        return bar() * own * from_model(node, frame_);
    }
    Pose hand_anchor(int hand) const override {
        if (const auto palm = buttons_[hand].palm(hand)) return bar() * (hand == 1 ? sleeve() : Pose{}) * *palm;
        const Pose at = bar() * translation(mirrored(grip_, hand));
        return hand == 1 ? at * roll_pose() : at;
    }

private:
    std::vector<Tunable> axes() const override {
        std::vector<Tunable> all;
        if (bar_steers_) all.push_back({"steer", steer_, angle_ / stop_at_});
        if (leans_) all.push_back({"lean", lean_response_, lean_ / lean_stop_});
        if (twist_) all.push_back({"gas", gas_response_, rolled_});
        return all;
    }

    struct Slope {
        float bar = 0, lean = 0;  // degrees, + right
    };
    struct Hand {
        Vec3 palm;
        float at = 0, zero = 0;  // degrees round the axis, + clockwise from above; at + zero is the bar's angle
    };

    static Vec3 mirrored(Vec3 v, int hand) { return {hand ? v.x : -v.x, v.y, v.z}; }
    // The whole bar leans about the middle, so that the grips stay in the hands.
    Pose bar() const { return about(frame_.p, rotation({0, 0, 1}, -lean_)) * frame_ * rotation(kUp, -angle_); }
    // Where the line from the left hand to the right one points, or from the middle to the only hand. With two hands it does
    // not matter that they also move aside with the body.
    std::optional<Slope> slope() const {
        Vec3 line = hands_[1].palm - hands_[0].palm;
        if (!on(0)) line = hands_[1].palm - frame_.p;
        if (!on(1)) line = frame_.p - hands_[0].palm;
        const float level = std::hypot(line.x, line.z);
        if (level < kDeadHub) return std::nullopt;
        return Slope{std::atan2(line.z, line.x) * kDegreesPerRadian, std::atan2(-line.y, level) * kDegreesPerRadian};
    }
    float turn() const {  // -1..1, before the response
        return std::clamp((bar_steers_ ? angle_ / stop_at_ : 0) + (lean_steers_ ? lean_ / lean_stop_ : 0), -1.0f, 1.0f);
    }
    float turn_sent() const {
        return std::clamp((bar_steers_ ? steer_.apply(angle_ / stop_at_) : 0) + (lean_steers_ ? lean_response_.apply(lean_ / lean_stop_) : 0), -1.0f, 1.0f);
    }
    Pose roll_pose() const { return rotation(along_, rolled_ * throttle_deg_); }
    Pose sleeve() const { return about(grip_, roll_pose()); }
    Pose swing(int hand) const {
        return about(mirrored(lever_, hand), rotation(kUp, (hand ? -kLeverSwing : kLeverSwing) * pull_[hand]));
    }
    std::optional<float> angle_of(const HandState& s) const {
        const Vec3 v = inverse(frame_).apply(s.palm.p);
        if (std::hypot(v.x, v.z) < kDeadHub) return std::nullopt;
        const float side = s.hand ? 1.0f : -1.0f;
        return std::atan2(v.z * side, v.x * side) * kDegreesPerRadian;
    }
    void settle() {  // a hand that comes or goes does not move the bar
        for (Hand& h : hands_) h.zero = angle_ - h.at;
        if (!held() || !leans_) return;
        if (const auto now = slope()) zero_ = {angle_ - now->bar, lean_ - now->lean};
    }
    // Rolling the top of the grip towards the rider opens the throttle. Past either stop the hand slips on the grip, so
    // that the way back counts at once.
    Haptic roll(const HandState& s) {
        const float now = turned_about(along_, at_grab_, inverse(bar()) * s.palm) - slipped_;
        const float in = std::clamp(now, 0.0f, throttle_deg_);
        slipped_ += now - in;
        rolled_ = in / throttle_deg_;
        Haptic felt;
        if (clicks_.update({in, 0, 0})) felt = haptic::step(0.12f + 0.2f * rolled_);
        return throttle_stop_.update(rolled_) ? haptic::kStop : felt;
    }
    Haptic movement() {
        Haptic felt;
        const float away = std::fabs(turn());
        if (steps_.update({turn() * stop_at_, 0, 0})) felt = haptic::step(0.12f + 0.2f * away);
        if (away > 0.25f) away_ = true;
        else if (away_ && away < 0.05f) {
            away_ = false;
            felt = haptic::kCentre;
        }
        return stop_.update(turn()) ? haptic::kStop : felt;
    }

    Pose frame_;  // of the straight bar: it turns about Y
    Vec3 grip_, lever_;  // on the right, in that frame
    float reach_, stop_at_, throttle_deg_;
    Vec3 along_;  // the right grip, outwards
    Response steer_, gas_response_;
    Response lean_response_;
    float lean_stop_;
    bool leans_ = false, lean_steers_ = false, bar_steers_ = true;
    bool twist_ = true;
    std::array<Hand, 2> hands_;
    std::array<float, 2> pull_{};
    float angle_ = 0;   // degrees, + right
    float lean_ = 0;    // the same; 0 unless leans_
    Slope zero_;        // added to slope()
    float rolled_ = 0;  // the throttle, 0..1
    float slipped_ = 0;  // degrees
    Pose at_grab_;      // of the right palm on the bar
    Ratchet steps_{4}, clicks_{5};
    EndStop stop_, throttle_stop_;
    bool away_ = false;
};

}  // namespace

Behavior handlebar_behavior() {
    return {.name = "handlebar", .make = make<Handlebar>, .section = Section::Vehicles, .place = translation({0, -0.42f, -0.48f}),
            .channels = {{"steer", "Steering", "X"}, {"gas", "Gas", "Y"}, {"brake", "Brake", "Z"}, {"clutch", "Clutch", "RZ"}, {"lean", "Lean", "RX"}},
            .settings = {{"range_deg", "Lock to lock, °", 30, 110, 10},
                         {"throttle", "Gas", 0, 0, 0, {{"twist grip", "twist"}, {"trigger", "trigger"}}},
                         {"throttle_deg", "Grip travel, °", 30, 90, 10},
                         explained({"lean", "Lean in turns", 0, 0, 0, {{"off", "off"}, {"steers", "steer"}, {"steers with the bar", "both"}, {"own axis", "axis"}}}, "Leaning the whole bar aside: what it does in the game"),
                         {"lean_deg", "Lean to a side, °", 10, 45, 5},
                         ministick_setting()},
            .more = {"deadzone", "curve"},
            .unused = [](const std::string& channel, const nlohmann::json& params) {
                return (channel.ends_with(".clutch") && params.value("throttle", "twist") == "trigger") ||
                       (channel.ends_with(".lean") && params.value("lean", "off") != "axis");
            }};
}

}  // namespace anycockpit

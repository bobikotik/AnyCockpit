// A small slider for a panel: an axis that stays where it is left, for trim, flaps, volume, zoom.
//   level   0 at the near end, 1 at the far one
// A finger or the ray puts the cap where it touches and moves it on from there; taken with the trigger, the cap follows the hand
// from where it stands. With "steps" it only stops at that many equal steps, with "middle" it holds in the middle, with
// "spring" it returns there when let go.
#include "controls/held.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace anycockpit {

namespace {

constexpr float kHold = 0.04f;    // share of the travel to each side in which it holds in the middle
constexpr float kPinch = 0.045f;  // metres: how close the finger must be to the cap
constexpr int kMostSteps = 10;

class Slider final : public IControl {
public:
    explicit Slider(const nlohmann::json& p)
        : node_(p.value("moving_node", "cap")), start_(vec3(p.at("start"))), travel_(vec3(p.at("travel"))),
          spring_(p.value("spring", false)), middle_(spring_ || p.value("middle", false)), steps_(p.value("steps", 0)),
          hand_(std::clamp(p.value("initial", middle_ ? 0.5f : 0.0f), 0.0f, 1.0f)),
          label_(label_from_json(p)) {
        const float way = length(travel_), wide = p.value("half_width", 0.015f);
        if (way < 0.01f) throw std::runtime_error("slider: travel is too short");
        if (steps_ < 0 || steps_ > kMostSteps) throw std::runtime_error("slider: steps must be 0..10");
        const Vec3 centre = start_ + travel_ * 0.5f;
        pads_.push_back({centre, std::fabs(travel_.x) / 2 + wide, std::fabs(travel_.z) / 2 + 0.008f});
        reset_feel();
    }

    const std::vector<Pad>& pads() const override { return pads_; }
    void press(int) override { touched_ = true; }
    void drag(int, Vec3 at) override { move(dot(at - start_, travel_) / dot(travel_, travel_)); }
    void unpress(int) override {
        touched_ = false;
        let_go();
    }

    GripPoint pinch() const override { return {start_ + travel_ * level(), kPinch}; }
    void pinched(Vec3 by) override {
        if (!std::exchange(pinched_, true)) from_ = level();
        const float wanted = from_ + dot(by, travel_) / dot(travel_, travel_);
        move(within_way(wanted, 0, 1, from_));
    }
    void unpinch() override {
        pinched_ = false;
        let_go();
    }
    Haptic take_haptic(int) override { return std::exchange(haptic_, {}); }

    void publish(const std::string& id, Channels& channels) const override { channels[id + ".level"] = {ChannelKind::Slider, level()}; }
    Pose part(const std::string& node) const override { return node == node_ ? translation(travel_ * level()) : Pose{}; }
    void decorate(Decoration& d) const override {
        d.labels.push_back(label_);
        // The light beside the slot runs from where the slider is at rest to where it stands.
        const auto bar = [&](float low, float high, float x, float half, Vec3 color, bool active) {
            Vec3 at = start_ + travel_ * ((low + high) / 2);
            d.blocks.push_back({{at.x + x, kTop, at.z}, {half, 0.0005f, std::fabs(travel_.z) * (high - low) / 2}, color, -1, active});
        };
        const float rest = middle_ ? 0.5f : 0.0f, now = level();
        if (std::fabs(now - rest) > 0.005f) bar(std::min(rest, now), std::max(rest, now), -0.0155f, 0.0012f, {0.6f, 0.6f, 0.6f}, true);
        const int marks = steps_ > 0 ? steps_ : 4;
        for (int i = 0; i <= marks; ++i) {
            const bool main = i == 0 || i == marks || (middle_ && i * 2 == marks);
            const Vec3 at = start_ + travel_ * (static_cast<float>(i) / static_cast<float>(marks));
            d.blocks.push_back({{at.x + 0.0155f, kTop, at.z}, {main ? 0.0030f : 0.0018f, 0.0005f, 0.0006f}, {0.5f, 0.5f, 0.5f}});
        }
    }

private:
    static constexpr float kTop = 0.0066f;  // just above the plate

    float level() const {
        if (middle_ && std::fabs(hand_ - 0.5f) <= kHold) return 0.5f;
        return steps_ > 0 ? std::round(hand_ * static_cast<float>(steps_)) / static_cast<float>(steps_) : hand_;
    }
    void move(float to) {
        const float before = level();
        hand_ = std::clamp(to, 0.0f, 1.0f);
        const float now = level();
        if (now == before) return;
        Haptic felt;
        if (steps_ > 0 || (middle_ && now == 0.5f)) felt = haptic::kNotch;
        else if (ratchet_.update(travel_ * now)) felt = haptic::step(0.2f);
        if (stop_.update(now * 2 - 1)) felt = haptic::kStop;
        haptic_ = strongest(haptic_, felt);
    }
    void let_go() {
        if (touched_ || pinched_) return;  // the other hand still has it
        hand_ = spring_ ? 0.5f : level();
        reset_feel();
    }
    void reset_feel() {
        ratchet_.reset(travel_ * level());
        stop_.reset(level() * 2 - 1);
    }

    std::string node_;
    Vec3 start_, travel_;  // of the top of the cap
    bool spring_, middle_;
    int steps_;   // 0: smooth
    float hand_;  // where the hand has pushed it, 0..1
    float from_ = 0;
    bool touched_ = false, pinched_ = false;
    Ratchet ratchet_{0.008f};
    EndStop stop_;
    Haptic haptic_;
    Label label_;
    std::vector<Pad> pads_;
};

}  // namespace

Behavior slider_behavior() {
    return {.name = "slider", .make = make<Slider>, .section = Section::Dials, .label = "SL",
            .channels = {{"level", "Level", "SL1"}},
            .settings = {explained(yes_no("middle", "Holds in the middle", false), "It clicks into the middle, as for trim"),
                         explained(yes_no("spring", "Returns to middle", false), "Let go, it goes back to the middle by itself"),
                         explained({"steps", "Steps", 0, kMostSteps, 1}, "Stops on the way, as for flaps; 0: moves freely")},
            .more = {"initial"},
            .reference = "- `steps` — 0 is smooth; 3 stops at 0, 1/3, 2/3 and 1, for flaps\n"
                         "- `initial` — where it stands at first: 0..1; normally in the middle with `middle` or `spring`, otherwise `0`\n"};
}

}  // namespace anycockpit

// Rotary switch: held and turned with the wrist from click to click, and pressed.
//   next, previous     a short press for every click
//   press              pressed: with the trigger of the holding hand, with a finger or with the ray
// With "turn": "marks" it has 2..10 positions and stops at the ends:
//   pos_1..pos_10      pressed while it stands there
//   press_1..press_10  pressed while it stands there: turn to what is wanted, then push
// With "turn": "endless" it goes round without an end, and only the first three work.
#include "controls/held.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace anycockpit {

namespace {

constexpr int kMost = 10;
constexpr int kRoomy = 8;            // more marks than this stand closer, with narrower names
constexpr float kPulse = 0.08f, kPause = 0.05f;  // seconds; long enough for a game running at a low frame rate
constexpr int kQueue = 4;            // clicks waiting to be sent
constexpr float kOver = 0.6f;        // share of a click after which it jumps to the next one: no flutter between two
constexpr float kGive = 0.35f;       // how much of the way to the next click the knob shows
constexpr float kSettle = 0.03f;     // seconds
constexpr float kReach = 0.02f;      // metres; a finger that went deeper was on its way to take hold of the knob
constexpr float kTap = 0.12f;        // seconds
constexpr float kSink = 0.002f;

// Rotation about +Y between two poses of the hand, degrees.
float turned(const Pose& from, const Pose& to) {
    const Pose r = to * inverse(from);
    const float whole = 1 + r.m[0][0] + r.m[1][1] + r.m[2][2];
    return whole < 0.01f ? 0 : 2 * std::atan((r.m[0][2] - r.m[2][0]) / whole) * kDegreesPerRadian;
}

class Rotary final : public IControl {
public:
    explicit Rotary(const nlohmann::json& p)
        : node_(p.value("moving_node", "knob")),
          grip_(grip_from_json(p)),
          count_(p.value("positions", 4)),
          step_(p.value("step_deg", 25.0f)),
          dial_(p.value("dial_radius", 0.0f)),
          names_(p.value("marks", std::vector<std::string>{})),
          label_(label_from_json(p, p.value("dial_radius", 0.0f) > 0 ? 2 * kLabelFit : kLabelFit)) {
        const std::string turn = p.value("turn", "endless");
        if (turn != "endless" && turn != "marks") throw std::runtime_error("rotary: turn must be \"endless\" or \"marks\"");
        endless_ = turn == "endless";
        if (count_ < 2 || count_ > kMost) throw std::runtime_error("rotary: positions must be 2..10");
        if (!(step_ >= 10 && step_ <= 90)) throw std::runtime_error("rotary: step_deg must be 10..90");
        const int first = p.value("initial", 1);
        if (!endless_ && (first < 1 || first > count_)) throw std::runtime_error("rotary: initial must be one of the positions");
        at_ = endless_ ? 0 : first - 1;
        pads_.push_back(pad_from_json(p.at("pad")));
        shown_ = angle();
    }

    GripPoint grip() const override { return grip_; }
    void grab(const HandState& hand) override {
        held_ = true;
        tap_left_ = 0;
        offset_ = hand_turn_ = 0;
        last_ = hand.palm;
        armed_ = pulled_ = stopped_ = false;
    }
    void hold(const HandState& hand) override {
        const float by = -turned(last_, hand.palm);  // + clockwise
        last_ = hand.palm;
        const bool pull = hand.trigger > (pulled_ ? 0.4f : 0.6f);
        if (!pull) armed_ = true;  // a trigger that was down at the grab was not for this control
        const bool now = pull && armed_;
        if (now != pulled_) feel(now ? haptic::kPress : haptic::kRelease);
        pulled_ = now;
        if (pulled_) return;  // pulling the trigger must not turn the knob
        hand_turn_ += by;
        offset_ += by;
        while (std::fabs(offset_) > step_ * kOver) {
            const int way = offset_ > 0 ? 1 : -1;
            if (!endless_ && (at_ + way < 0 || at_ + way >= count_)) {
                offset_ = static_cast<float>(way) * step_ * kOver;
                if (!std::exchange(stopped_, true)) feel(haptic::kStop);
                break;
            }
            at_ += way;
            offset_ -= static_cast<float>(way) * step_;
            click(way);
        }
        if (std::fabs(offset_) < step_ * 0.3f) stopped_ = false;
    }
    void release(int) override {
        held_ = pulled_ = false;
        offset_ = 0;
    }

    const std::vector<Pad>& pads() const override { return pads_; }
    void press(int) override {
        touched_ = true;
        ray_ = false;
        depth_ = 0;
    }
    void sink(int, float metres) override {
        depth_ = std::max(depth_, metres);
        ray_ = ray_ || metres >= 0.5f;  // the ray has no depth
    }
    void unpress(int) override {
        // A finger counts when it is lifted: only then it is clear that the hand did not come to turn the knob.
        if (touched_ && !ray_ && !held_ && depth_ < kReach) tap_left_ = kTap;
        touched_ = ray_ = false;
    }

    void tick(float dt) override {
        tap_left_ = std::max(0.0f, tap_left_ - dt);
        if (pulse_left_ > 0) {
            pulse_left_ -= dt;
            if (pulse_left_ <= 0) pause_left_ = kPause;
        } else if (pause_left_ > 0) {
            pause_left_ -= dt;
        }
        if (pulse_left_ <= 0 && pause_left_ <= 0 && queue_) {
            way_ = queue_ > 0 ? 1 : -1;
            queue_ -= way_;
            pulse_left_ = kPulse;
        }
        shown_ = followed(shown_, angle(), 0.1f, kSettle, dt);
    }
    void publish(const std::string& id, Channels& channels) const override {
        const auto put = [&](const std::string& name, bool on) { channels[id + "." + name] = as_button(on); };
        put("next", pulse_left_ > 0 && way_ > 0);
        put("previous", pulse_left_ > 0 && way_ < 0);
        put("press", pressed());
        for (int n = 0; n < kMost; ++n) {
            const bool here = !endless_ && n == at_;
            put("pos_" + std::to_string(n + 1), here);
            put("press_" + std::to_string(n + 1), here && pressed());
        }
    }

    Pose part(const std::string& node) const override {
        if (node != node_) return {};
        return translation({0, pressed() || touched_ ? -kSink : 0, 0}) * rotation({0, 1, 0}, -shown_);
    }
    Pose hand_anchor(int) const override { return translation(grip_.center) * rotation({0, 1, 0}, -hand_turn_); }
    void decorate(Decoration& d) const override {
        d.labels.push_back(label_);
        if (endless_) return;
        const Vec3 top{0, label_.at.y, 0};
        const float half = count_ > kRoomy ? 0.0086f : 0.0114f;  // of a name
        for (int n = 0; n < count_; ++n) {
            const float a = mark_angle(n) / kDegreesPerRadian;
            const Vec3 out{std::sin(a), 0, -std::cos(a)};
            const bool on = n == at_;
            if (dial_ <= 0) {  // no room for names
                d.blocks.push_back({top + out * 0.0185f, {0.0012f, 0.0005f, 0.0012f}, {0.5f, 0.5f, 0.5f}, -1, on});
                continue;
            }
            const std::string name = n < static_cast<int>(names_.size()) && !names_[n].empty() ? names_[n] : std::to_string(n + 1);
            const Vec3 at = top + Vec3{out.x * dial_, 0, out.z * dial_ * 0.86f};
            d.blocks.push_back({at, {half, 0.0004f, 0.0055f}, {0.05f, 0.05f, 0.055f}, -1, on});
            d.labels.push_back({name, at + Vec3{0, 0.0008f, 0}, 0.0085f, half * 1.85f, on});
        }
    }
    Haptic take_haptic(int) override { return std::exchange(haptic_, {}); }

private:
    bool pressed() const { return pulled_ || (touched_ && ray_) || tap_left_ > 0; }
    void feel(Haptic h) { haptic_ = strongest(haptic_, h); }
    void click(int way) {
        feel(haptic::kNotch);
        if (queue_ * way < 0) queue_ = 0;  // turned back
        queue_ = std::clamp(queue_ + way, -kQueue, kQueue);
    }
    float spacing() const { return endless_ ? step_ : std::min(45.0f, (count_ > kRoomy ? 300.0f : 270.0f) / static_cast<float>(count_ - 1)); }
    float mark_angle(int n) const { return (static_cast<float>(n) - static_cast<float>(count_ - 1) / 2) * spacing(); }
    // The names need more room than the wrist can turn, so the knob may turn further than the hand.
    float angle() const { return (endless_ ? static_cast<float>(at_) * step_ : mark_angle(at_)) + offset_ / step_ * spacing() * kGive; }

    std::string node_;
    GripPoint grip_;
    int count_;
    float step_, dial_;
    std::vector<std::string> names_;
    Label label_;
    bool endless_ = true;
    std::vector<Pad> pads_;

    int at_ = 0;          // the position, from 0; endless: all clicks so far
    float offset_ = 0;    // of the hand from that click, degrees, + clockwise
    float hand_turn_ = 0;  // since the grab
    float shown_ = 0;
    Pose last_;
    bool held_ = false, armed_ = false, pulled_ = false, stopped_ = false;
    bool touched_ = false, ray_ = false;
    float depth_ = 0, tap_left_ = 0;
    int queue_ = 0, way_ = 0;  // clicks to be sent, + next
    float pulse_left_ = 0, pause_left_ = 0;
    Haptic haptic_;
};

}  // namespace

Behavior rotary_behavior() {
    return {.name = "rotary", .make = make<Rotary>, .section = Section::Dials, .label = "DIAL",
            .channels = {{"next", "Click clockwise"}, {"previous", "Click back"}, {"press", "Press"}, {"pos_", "Mark {}"}, {"press_", "Press at mark {}"}},
            .settings = {explained({"turn", "Turns", 0, 0, 0, {{"without end", "endless"}, {"between marks", "marks"}}}, "Clicks for ever either way, or a position for each mark"),
                         {"positions", "Marks", 2, kMost, 1, {}, "turn", "marks"},
                         {"step_deg", "Turn per click, °", 15, 45, 5}},
            .more = {"marks", "initial"},
            .unused = [](const std::string& channel, const nlohmann::json& params) {
                if (channel.find(".pos_") == std::string::npos && channel.find(".press_") == std::string::npos) return false;
                return params.value("turn", "") != "marks" || std::stoi(channel.substr(channel.find_last_of('_') + 1)) > params.value("positions", 0);
            },
            .stands = [](const std::string& channel, const nlohmann::json&) { return channel.find(".pos_") != std::string::npos; },
            .marks = [](const nlohmann::json& params) { return params.contains("dial_radius") && params.value("turn", "") == "marks" ? params.value("positions", 0) : 0; },
            .reference = "- `marks` — names of the marks, only for `selector_dial`: `[\"BOMB\", \"CARGO\"]`; up to 6 capitals (4 with 9 or 10 marks, longer names get small), set `positions` to their number\n"
                         "- `initial` — the mark it stands at first: 1..10; normally `1`\n"};
}

}  // namespace anycockpit

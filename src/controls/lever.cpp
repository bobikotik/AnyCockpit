// Lever that slides along a straight path and stays where it is left, e.g. a throttle; or, with "pivot" and "swing_deg", rises
// about an axis behind the hand, as the collective of a helicopter.
// Two-sided: the middle is zero and has a detent. One-sided: thrust from 0 to 100 %, with detents at both ends and at a mark
// between them, where many games begin the afterburner. In a detent the handle stands still until the hand has moved far enough.
// With "rest_mm" it does so everywhere: a lever that has stopped does not follow a trembling hand, only a real push.
#include "controls/behaviors.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>

#include "core/feel.h"

namespace anycockpit {

namespace {


class Lever final : public IControl {
public:
    explicit Lever(const nlohmann::json& p)
        : node_(p.value("moving_node", "handle")),
          swing_(p.value("swing_deg", 0.0f)),
          pivot_(swing_ != 0 ? vec3(p.at("pivot")) : Vec3{}),
          travel_(swing_ != 0 ? Vec3{} : vec3(p.at("travel"))),
          grip_{vec3(p.at("grip").at("center")), p.at("grip").at("radius").get<float>()},
          one_sided_(one_sided(p)),
          mark_(one_sided_ ? p.value("detent_percent", 80.0f) / 100 : 0.5f),
          notches_(one_sided_ ? std::vector<float>{0, mark_ * 100, 100} : p.value("notches_percent", std::vector<float>{0, 50, 100})),
          value_(std::clamp(p.value("initial", p.contains("mode") && !one_sided_ ? 0.5f : 0.0f), 0.0f, 1.0f)),
          rest_(p.value("rest_mm", 0.0f) / 1000),
          buttons_(p) {
        if (!(rest_ >= 0 && rest_ <= 0.03f)) throw std::runtime_error("lever: rest_mm must be 0..30");
        if (!(swing_ >= 0 && swing_ <= 90)) throw std::runtime_error("lever: swing_deg must be 0..90");
        way_ = swing_ != 0 ? std::hypot(grip_.center.y - pivot_.y, grip_.center.z - pivot_.z) * swing_ / kDegreesPerRadian : length(travel_);
        if (way_ < 0.01f) throw std::runtime_error("lever: travel is too short");
        const float width = p.value("middle_zone", 0.0f);
        if (!(width >= 0 && width < 1)) throw std::runtime_error("lever: middle_zone must be 0..1");
        if (!(mark_ >= 0.5f && mark_ <= 0.95f)) throw std::runtime_error("lever: detent_percent must be 50..95");
        if (width > 0) {
            const float room = 1 - mark_, half = one_sided_ ? std::min(width / 2, room * 0.6f) : width / 2;
            if (one_sided_) detents_.push_back({0, std::min(half / 2, room * 0.2f)});
            detents_.push_back({mark_, half});
            if (one_sided_) detents_.push_back({1, std::min(half / 2, room * 0.2f)});
        }
        if (p.contains("scale")) scale_ = vec3(p.at("scale"));
        notches_.reset(value_ * 100);
        caught_ = detent();
        stop_.reset(value_ * 2 - 1);
    }

    GripPoint grip() const override { return {moved().apply(grip_.center), grip_.radius}; }
    void grab(const HandState& hand) override {
        from_ = hand.palm.p;
        value_at_grab_ = value_;
        steps_.reset({handle(), 0, 0});
        held_ = true;
        stand(hand.palm.p);
        hold(hand);
    }
    void hold(const HandState& hand) override {
        palm_ = hand.palm.p;
        if (standing_) {
            if (std::fabs(since(stood_at_, palm_)) * way_ < rest_) {
                haptic_ = strongest(haptic_, buttons_.update(hand));
                return;
            }
            standing_ = false;
            value_at_grab_ = value_;  // goes on from here without a jump
            from_ = palm_;
        }
        const float wanted = value_at_grab_ + since(from_, hand.palm.p);
        value_ = std::clamp(wanted, 0.0f, 1.0f);
        // Pushing past the end stop must not have to be undone before the lever moves back.
        if (wanted != value_) {
            value_at_grab_ = value_;
            from_ = hand.palm.p;
        }
        Haptic felt = buttons_.update(hand);
        if (steps_.update({handle(), 0, 0})) felt = strongest(felt, haptic::step(0.22f));
        for (const float mark : notches_.update(value_ * 100))
            if (detents_.empty() || (!one_sided_ && mark != 50)) felt = strongest(felt, haptic::kNotch);
        // Lost a little further out than caught, so that trembling on the edge is silent.
        const int before = caught_;
        if (caught_ < 0 || std::fabs(value_ - detents_[caught_].at) > detents_[caught_].half * 1.35f) caught_ = detent();
        if (caught_ != before) {
            const bool end = caught_ >= 0 && detents_[caught_].at != mark_;  // the stop follows there
            felt = strongest(felt, caught_ < 0 ? haptic::kUnlock : end ? haptic::kNotch : haptic::kLock);
        }
        if (stop_.update(value_ * 2 - 1)) felt = haptic::kStop;
        haptic_ = strongest(haptic_, felt);
    }
    void release(int) override {
        held_ = standing_ = false;
        if (const int d = detent(); d >= 0) value_ = detents_[d].at;  // the next grab starts from its very middle
        buttons_.clear();
    }
    void publish(const std::string& id, Channels& channels) const override {
        channels[id + ".value"] = {ChannelKind::Slider, handle()};
        buttons_.publish(id, channels);
    }
    Pose part(const std::string& node) const override {
        const Pose slid = moved();
        if (const auto button = buttons_.part(node)) return slid * *button;
        return without_side(node) == node_ ? slid : Pose{};
    }
    Pose hand_anchor(int hand) const override { return moved() * buttons_.palm(hand).value_or(translation(grip_.center)); }
    bool seats_hand() const override { return buttons_.palm(0).has_value(); }
    std::vector<Tunable> tunables() const override {
        std::vector<Tunable> all;
        buttons_.add_tunable(all);
        return all;
    }
    // Marks beside the slot show which mode it is.
    void decorate(Decoration& d) const override {
        if (!scale_) return;
        const auto mark = [&](float value, const char* name) {
            const Vec3 at = *scale_ + travel_ * value;
            for (const float side : {-1.0f, 1.0f}) d.blocks.push_back({{at.x * side, at.y, at.z}, {0.004f, 0.0006f, 0.0007f}, {0.5f, 0.5f, 0.5f}});
            if (*name) d.labels.push_back({name, {at.x + 0.0075f, at.y + 0.0004f, at.z - 0.0065f}, 0.0085f});
        };
        mark(0, one_sided_ ? "0" : "");
        mark(mark_, one_sided_ ? percent_.c_str() : "0");
        mark(1, one_sided_ ? "100" : "");
    }
    bool lit(const std::string& node) const override { return buttons_.lit(node); }
    std::vector<std::string> followers() const override {
        std::vector<std::string> all{"value"};
        HeldButtons::add_followers(all);
        return all;
    }
    void imitate(const std::map<std::string, float>& moves) override {
        if (const auto m = moves.find("value"); m != moves.end()) value_ = std::clamp((m->second + 1) / 2, 0.0f, 1.0f);
        buttons_.imitate(moves);
    }
    void tick(float dt) override {
        buttons_.tick(dt);
        if (!held_ || rest_ <= 0 || standing_) return;
        if (std::fabs(value_ - still_value_) * way_ > kStill) {
            still_value_ = value_;
            still_for_ = 0;
        } else if ((still_for_ += dt) > kStillSeconds) {
            stand(palm_);
        }
    }
    Haptic take_haptic(int) override { return std::exchange(haptic_, {}); }

private:
    static constexpr float kStill = 0.003f, kStillSeconds = 0.3f;  // metres; moved less than that for so long: it has stopped

    Pose moved() const {
        if (swing_ == 0) return translation(travel_ * handle());
        return translation(pivot_) * rotation({1, 0, 0}, swing_ * handle()) * translation(pivot_ * -1.0f);
    }
    // How far a hand that went from one place to another pushes the lever, as a share of the travel.
    float since(Vec3 from, Vec3 to) const {
        if (swing_ == 0) return dot(to - from, travel_) / dot(travel_, travel_);
        const auto angle = [&](Vec3 at) { return std::atan2(at.y - pivot_.y, pivot_.z - at.z) * kDegreesPerRadian; };
        return (angle(to) - angle(from)) / swing_;
    }

    void stand(Vec3 palm) {
        standing_ = rest_ > 0;
        stood_at_ = palm;
        still_value_ = value_;
        still_for_ = 0;
    }
    struct Detent { float at, half; };  // shares of the travel

    static bool one_sided(const nlohmann::json& p) {
        const std::string mode = p.value("mode", "two-sided");
        if (mode != "one-sided" && mode != "two-sided") throw std::runtime_error("lever: mode must be \"one-sided\" or \"two-sided\"");
        return mode == "one-sided";
    }
    int detent() const {  // that the hand is in, or -1
        for (size_t i = 0; i < detents_.size(); ++i)
            if (std::fabs(value_ - detents_[i].at) <= detents_[i].half) return static_cast<int>(i);
        return -1;
    }
    // Where the handle stands, which is also what the game gets: 0..1. Still in a detent, evenly between them.
    float handle() const {
        float from = 0, start = 0;  // the hand and the handle at the end of the last detent
        const auto between = [&](float to, float end) { return start + (value_ - from) / (to - from) * (end - start); };
        for (const Detent& d : detents_) {
            if (value_ < d.at - d.half) return between(d.at - d.half, d.at);
            if (value_ <= d.at + d.half) return d.at;
            from = d.at + d.half, start = d.at;
        }
        return between(1, 1);
    }

    std::string node_;
    float swing_;  // degrees; 0: it slides
    Vec3 pivot_, travel_;
    float way_ = 0;  // of the grip from end to end, metres
    GripPoint grip_;
    bool one_sided_;
    float mark_;  // where the main detent is
    Notches notches_;
    float value_;  // where the hand has pushed it, 0..1
    Vec3 from_;
    float value_at_grab_ = 0;
    Ratchet steps_{0.05f};
    EndStop stop_;
    std::vector<Detent> detents_;  // from low to high
    int caught_ = -1;
    std::optional<Vec3> scale_;  // beside the slot at 0 %
    std::string percent_ = std::to_string(std::lround(mark_ * 100));
    Haptic haptic_;
    float rest_;  // metres the hand must move to push a lever that stands
    bool held_ = false, standing_ = false;
    Vec3 palm_, stood_at_;
    float still_value_ = 0, still_for_ = 0;
    HeldButtons buttons_;
};

}  // namespace

Behavior lever_behavior() {
    return {.name = "lever", .make = make<Lever>, .shelf = Behavior::Shelf::Held, .place = translation({0, -0.45f, -0.45f}),
            .settings = {{"mode", "Mode", 0, 0, 0, {{"two-sided", "two-sided"}, {"one-sided", "one-sided"}}},
                         {"detent_percent", "Detent at, %", 50, 95, 5, {}, "mode", "one-sided"},
                         {"middle_zone", "Detent width", 0, 0.4f, 0.05f},
                         ministick_setting()},
            .more = {"initial", "rest_mm", "notches_percent"},
            .reference = "- `initial` — where the lever stands at first: 0..1; normally in the middle with `\"mode\": \"two-sided\"`, otherwise `0`\n"
                         "- `rest_mm` — a lever that stands still moves only after a push of so many millimetres, so that a trembling hand does not change the thrust: 0..30; normally `0`\n"};
}

Behavior collective_behavior() {
    return {.name = "collective", .make = make<Lever>, .shelf = Behavior::Shelf::Held, .place = translation({0, -0.45f, -0.45f}),
            .settings = {{"swing_deg", "Travel, °", 15, 45, 5}, ministick_setting()},
            .more = {"initial", "rest_mm", "notches_percent"},
            .reference = "- `initial` — where the lever stands at first: 0..1, 1 is up; normally `0`\n- `rest_mm` — as for a throttle: 0..30; normally `0`\n"};
}

}  // namespace anycockpit

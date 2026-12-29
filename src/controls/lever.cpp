// Lever that slides along a straight path and stays where it is left, e.g. a throttle; or, with "pivot" and "swing_deg", rises
// about an axis behind the hand, as the collective of a helicopter.
// Two-sided: the middle is zero and has a detent. One-sided: thrust from 0 to 100 %, with detents at both ends and at a mark
// between them, where many games begin the afterburner. In a detent the handle stands still until the hand has moved far enough.
// With "rest_mm" it does so everywhere: a lever that has stopped does not follow a trembling hand, only a real push.
#include "controls/held.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <utility>

namespace anycockpit {

namespace {

class Lever final : public HeldByOne {
public:
    explicit Lever(const nlohmann::json& p)
        : HeldByOne(p),
          swing_(p.value("swing_deg", 0.0f)),
          pivot_(swing_ != 0 ? vec3(p.at("pivot")) : Vec3{}),
          travel_(swing_ != 0 ? Vec3{} : vec3(p.at("travel"))),
          one_sided_(one_sided(p)),
          mark_(one_sided_ ? p.value("detent_percent", 80.0f) / 100 : 0.5f),
          notches_(one_sided_ ? std::vector<float>{0, mark_ * 100, 100} : p.value("notches_percent", std::vector<float>{0, 50, 100})),
          value_(std::clamp(p.value("initial", p.contains("mode") && !one_sided_ ? 0.5f : 0.0f), 0.0f, 1.0f)),
          rest_(p.value("rest_mm", 0.0f) / 1000) {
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

    float at() const { return handle(); }  // 0..1, what the game gets
    Pose moved() const override {
        if (swing_ == 0) return translation(travel_ * handle());
        return about(pivot_, rotation({1, 0, 0}, swing_ * handle()));
    }
    using HeldByOne::feel;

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
                feel(buttons_.update(hand));
                return;
            }
            standing_ = false;
            value_at_grab_ = value_;  // goes on from here without a jump
            from_ = palm_;
        }
        value_ = within_way(value_at_grab_ + since(from_, hand.palm.p), 0, 1, value_at_grab_);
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
        feel(felt);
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

private:
    static constexpr float kStill = 0.003f, kStillSeconds = 0.3f;  // metres; moved less than that for so long: it has stopped

    // How far a hand that went from one place to another pushes the lever, as a share of the travel.
    float since(Vec3 from, Vec3 to) const {
        if (swing_ == 0) return dot(to - from, travel_) / dot(travel_, travel_);
        return (swing_angle(to, pivot_) - swing_angle(from, pivot_)) / swing_;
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

    float swing_;  // degrees; 0: it slides
    Vec3 pivot_, travel_;
    float way_ = 0;  // of the grip from end to end, metres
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
    float rest_;  // metres the hand must move to push a lever that stands
    bool held_ = false, standing_ = false;
    Vec3 palm_, stood_at_;
    float still_value_ = 0, still_for_ = 0;
};

// Two levers side by side, one for each engine, and a switch that says which of them the hand takes: left, both, right.
// There is one handle with the buttons; it stands on the chosen lever or between the two. Both do not have to be level: the
// other one stays where it is until the handle comes past and takes it along, so that no engine jumps when both are chosen.
// The hand on the handle chooses too, by moving sideways; "slide" turns that off.
class TwinLever final : public IControl {
public:
    explicit TwinLever(const nlohmann::json& p) : levers_{one(p), one(p)}, gap_(p.at("gap").get<float>()) {
        const nlohmann::json& s = p.at("selector");
        switch_ = vec3(s.at("center"));
        step_ = s.at("step").get<float>();
        for (int n = 0; n < 3; ++n) {
            Pad pad = pad_from_json(s);
            pad.center.x += step_ * static_cast<float>(n - kBoth);
            pads_.push_back(pad);
        }
        slide_on_ = p.value("slide", true);
        const std::string first = p.value("levers", "both");
        if (first != "left" && first != "both" && first != "right") throw std::runtime_error("twin_lever: levers must be \"left\", \"both\" or \"right\"");
        choose(first == "left" ? kLeft : first == "right" ? kRight : kBoth);
    }

    GripPoint grip() const override {
        GripPoint g = lead().grip();
        g.center.x += side();
        return g;
    }
    void grab(const HandState& hand) override {
        hand_ = hand;
        held_ = true;
        slide_ = 0;
        last_ = hand.palm.p;
        lead().grab(hand);
        follow(lead().at());
    }
    void hold(const HandState& hand) override {
        hand_ = hand;
        const float before = lead().at();
        lead().hold(hand);
        follow(before);
        slide(hand.palm.p);
    }
    void release(int hand) override {
        lead().release(hand);
        held_ = false;
        slide_ = 0;
        follow(lead().at());
    }
    Pose hand_anchor(int hand) const override { return translation({side(), 0, 0}) * lead().hand_anchor(hand); }
    bool seats_hand() const override { return lead().seats_hand(); }
    const HeldButtons* held_buttons(int hand) const override { return lead().held_buttons(hand); }

    const std::vector<Pad>& pads() const override { return pads_; }
    void press(int pad) override { choose(pad); }
    GripPoint pinch() const override { return {switch_ + Vec3{knob(), 0.006f, 0}, 0.035f}; }
    void pinched(Vec3 by) override {
        if (!std::exchange(pinched_, true)) from_ = static_cast<float>(chosen_);
        const float to = within_way(from_ + by.x / step_, 0, 2, from_);
        const int was = chosen_;
        if (std::fabs(to - static_cast<float>(chosen_)) > 0.65f) choose(static_cast<int>(std::lround(to)));
        lean_ = to - static_cast<float>(chosen_);
        if (chosen_ != was) clicked_ = haptic::kNotch;
    }
    void unpinch() override { pinched_ = false, lean_ = 0; }

    void publish(const std::string& id, Channels& channels) const override {
        lead().publish(id, channels);
        channels.erase(id + ".value");
        channels[id + ".left"] = {ChannelKind::Slider, levers_[0].at()};
        channels[id + ".right"] = {ChannelKind::Slider, levers_[1].at()};
    }
    Pose part(const std::string& node) const override {
        if (node == "base_selector") return translation({knob(), 0, 0});
        if (node == "base_lever_1") return levers_[0].moved();
        if (node == "base_lever_2") return levers_[1].moved();
        if (node.starts_with("base")) return {};
        return translation({side(), 0, 0}) * lead().part(node);
    }
    bool lit(const std::string& node) const override { return lead().lit(node); }
    std::vector<Tunable> tunables() const override { return lead().tunables(); }
    void decorate(Decoration& d) const override {
        lead().decorate(d);
        const char* names[] = {"L", "L+R", "R"};
        for (int n = 0; n < 3; ++n) {
            const Vec3 at = pads_[n].center + Vec3{0, -0.0005f, -pads_[n].half_z - 0.0065f};
            d.blocks.push_back({at, {step_ * 0.45f, 0.0004f, 0.0055f}, {0.05f, 0.05f, 0.055f}, n, n == chosen_});
            d.labels.push_back({names[n], at + Vec3{0, 0.0008f, 0}, 0.0085f, step_ * 0.8f, n == chosen_});
        }
    }
    void tick(float dt) override {
        for (Lever& l : levers_) l.tick(dt);
    }
    Haptic take_haptic(int hand) override { return held_ && hand == hand_.hand ? lead().take_haptic(hand) : std::exchange(clicked_, {}); }

private:
    enum { kLeft, kBoth, kRight };
    static constexpr float kSlide = 0.025f, kSlideForgets = 0.03f;  // metres to the side for the next choice; and along the levers
    static constexpr float kLevel = 0.004f;  // of the travel; no nearer than that: they are not level

    static Lever one(nlohmann::json p) {
        p["moving_node"] = "handle";
        return Lever(p);
    }
    Lever& lead() { return levers_[lead_]; }
    const Lever& lead() const { return levers_[lead_]; }
    float side() const { return (static_cast<float>(chosen_ - kBoth) + slide_ / kSlide * 0.35f) * gap_ / 2; }
    float knob() const { return (static_cast<float>(chosen_ - kBoth) + lean_ * 0.4f) * step_; }

    // Pushing the levers wears the way to the side off: an arm moves in an arc, and that is no choice.
    void slide(Vec3 to) {
        if (!slide_on_) return;
        slide_ += to.x - last_.x;
        last_.x = to.x;
        if (const float pushed = std::fabs(to.z - last_.z); pushed > 0.005f) {  // more than trembling
            slide_ *= std::max(0.0f, 1 - pushed / kSlideForgets);
            last_.z = to.z;
        }
        slide_ = std::clamp(slide_, chosen_ == kLeft ? 0 : -kSlide, chosen_ == kRight ? 0 : kSlide);
        if (std::fabs(slide_) < kSlide) return;
        choose(chosen_ + (slide_ > 0 ? 1 : -1));
        lead().feel(haptic::kNotch);
    }

    void choose(int which) {  // also while the other hand holds the handle
        if (which == chosen_) return;
        const bool held = held_;
        if (held) release(hand_.hand);
        chosen_ = which;
        if (which != kBoth) lead_ = which == kLeft ? 0 : 1;
        joined_ = false;
        follow(lead().at());
        if (held) grab(hand_);
    }
    // The other lever goes along, once the handle has met it on its way from `before`.
    void follow(float before) {
        if (chosen_ != kBoth) return;
        Lever& other = levers_[1 - lead_];
        if (!joined_) {
            const float was = before - other.at(), now = lead().at() - other.at();
            joined_ = was * now < 0 || std::fabs(now) < kLevel;
            if (!joined_) return;
            if (held_) lead().feel(haptic::kLock);
        }
        other = lead();
        other.take_haptic(0);  // felt once
    }

    std::array<Lever, 2> levers_;
    float gap_;  // between the levers
    Vec3 switch_;
    float step_ = 0;
    std::vector<Pad> pads_;
    int chosen_ = kBoth, lead_ = 0;  // the lever whose place the handle has
    bool joined_ = true, held_ = false, pinched_ = false;
    float from_ = 0, lean_ = 0;
    bool slide_on_ = true;
    float slide_ = 0;  // of the hand to the side since the last choice
    Vec3 last_;
    HandState hand_;
    Haptic clicked_;
};

}  // namespace

Behavior twin_lever_behavior() {
    Behavior b = lever_behavior();
    b.name = "twin_lever";
    b.make = make<TwinLever>;
    b.channels = {{"left", "Left lever", "SL0"}, {"right", "Right lever", "SL1"}};
    b.settings.insert(b.settings.begin(), explained({"levers", "Hand takes at first", 0, 0, 0, {{"both", "both"}, {"left", "left"}, {"right", "right"}}}, "Which of the two levers a hand moves when it takes the handle"));
    b.settings.insert(b.settings.begin() + 1, explained(yes_no("slide", "Hand chooses sideways", true), "Move the hand on the handle aside to take the other lever"));
    b.settings.insert(b.settings.begin() + 2, explained({"handle_deg", "Handle turned, °", 0, 90, 10}, "0: along the levers, 90: across them"));
    b.reference = "- `initial` — where both levers stand at first: 0..1; normally in the middle with `\"mode\": \"two-sided\"`, otherwise `0`\n"
                  "- `rest_mm` — as for a throttle: 0..30; normally `0`\n"
                  "\nThe switch at its near end says which lever the hand takes: L, L+R or R. The hand that holds the handle chooses as well: 2.5 cm to the side is the next one. The buttons are the same for all. "
                  "If the levers are not level, L+R moves the one that was moved last until it meets the other, then both.\n";
    return b;
}

Behavior lever_behavior() {
    return {.name = "lever", .make = make<Lever>, .section = Section::Throttles, .place = translation({0, -0.45f, -0.45f}),
            .channels = {{"value", "Lever", "SL0"}},
            .settings = {explained({"mode", "Mode", 0, 0, 0, {{"two-sided", "two-sided"}, {"one-sided", "one-sided"}}}, "Two-sided: zero in the middle, reverse behind it"),
                         explained({"detent_percent", "Detent at, %", 50, 95, 5, {}, "mode", "one-sided"}, "Where the afterburner of the game begins"),
                         explained({"middle_zone", "Detent width", 0, 0.4f, 0.05f}, "How firmly the lever clicks into its marks; 0: not at all"),
                         ministick_setting()},
            .more = {"initial", "rest_mm", "notches_percent"},
            .reference = "- `initial` — where the lever stands at first: 0..1; normally in the middle with `\"mode\": \"two-sided\"`, otherwise `0`\n"
                         "- `rest_mm` — a lever that stands still moves only after a push of so many millimetres, so that a trembling hand does not change the thrust: 0..30; normally `0`\n"};
}

Behavior collective_behavior() {
    return {.name = "collective", .make = make<Lever>, .section = Section::Throttles, .place = translation({0, -0.45f, -0.45f}),
            .channels = {{"value", "Lever", "SL0"}},
            .settings = {{"swing_deg", "Travel, °", 15, 45, 5}, ministick_setting()},
            .more = {"initial", "rest_mm", "notches_percent"},
            .reference = "- `initial` — where the lever stands at first: 0..1, 1 is up; normally `0`\n- `rest_mm` — as for a throttle: 0..30; normally `0`\n"};
}

}  // namespace anycockpit

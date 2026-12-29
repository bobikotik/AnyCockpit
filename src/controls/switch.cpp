// Toggle switch with 2 or 3 positions; or the lever of the landing gear, which is one that the whole hand can take, with the grip.
//   up, middle, down   pressed while the switch is in that position (with 2 positions: up is "on", no middle)
//   flip               a short press at every change, for games where one key toggles something
// With "pulse" the positions too are short presses at the change, for games where each has a key of its own.
// With "spring" it is pushed up or down and returns to the middle when let go: next and previous, more and less.
// With 2 positions any press flips it; with 3 the far half moves it up a step, the near half down.
// With "cover" a red lid lies over it. A press opens it, a press on its raised edge closes it, and with the trigger it is turned by
// hand. Closed over a switch that is on, it puts it back, as a real one does. With "cover_closes" it also closes by itself once the
// switch has been left alone for a while where it stood at first.
// Taken with the trigger, the lever follows the hand. On the way from one end to the other the middle is felt, but it
// only counts when the lever stops there: the game must not get a command that was only passed.
#include "controls/held.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace anycockpit {

namespace {

constexpr float kTravel = 0.015f;      // metres of the hand from one position to the next, unless "throw" gives the whole way
constexpr float kOver = 0.65f;         // share of it after which the lever jumps: no flutter between two
constexpr float kStop = 0.15f;         // seconds in the middle
constexpr float kLidSeconds = 0.12f, kLidWaits = 2.5f, kLidOpens = 105;  // to open; until it closes; degrees
constexpr float kLidPinch = 0.03f, kLidTap = 0.15f;  // metres from its edge; turned less than this share: it was a tap
constexpr float kPinch = 0.045f, kLever = 0.028f;  // metres: how close the finger must be, and to what above the pivot; "pinch", "lever"

class Switch final : public IControl {
public:
    explicit Switch(const nlohmann::json& p)
        : node_(p.value("moving_node", "bat")), pivot_(vec3(p.at("pivot"))), angle_(p.value("angle_deg", 24.0f)),
          spring_(p.value("spring", false)), three_(spring_ || p.value("positions", 2) == 3), pulse_(p.value("pulse", false)), position_(three_ ? 0 : -1), label_(label_from_json(p)) {
        const int positions = p.value("positions", 2);
        if (positions != 2 && positions != 3) throw std::runtime_error("switch: positions must be 2 or 3");
        home_ = position_;
        travel_ = p.contains("throw") ? p["throw"].get<float>() / (three_ ? 2 : 1) : kTravel;
        lever_ = p.value("lever", kLever), pinch_ = p.value("pinch", kPinch), grip_ = p.value("grip", 0.0f);
        if (const auto ends = p.find("ends"); ends != p.end())
            for (size_t n = 0; n < 2; ++n) ends_.push_back({ends->at("names").at(n), vec3(ends->at("at").at(n)), 0.008f, kLabelFit});
        Pad pad = pad_from_json(p.at("pad"));
        if (p.value("cover", false)) {
            hinge_ = vec3(p.at("cover_hinge"));
            lid_pads_ = {pad};
            const float top = p.at("cover_top").get<float>();
            lid_pads_[0].center.y = top;
            edge_ = {0, top - 0.008f, pad.center.z + pad.half_z};
            closes_ = p.value("cover_closes", false);
        }
        if (three_) {
            pad.half_z /= 2;
            pads_ = {pad, pad};
            pads_[0].center.z -= pad.half_z;
            pads_[1].center.z += pad.half_z;
        } else {
            pads_ = {pad};
        }
        if (hinge_) {  // behind the lever stands the open lid
            const Vec3 at = lid(1).apply(edge_);
            pads_.push_back({{0, at.y, hinge_->z - 0.0135f}, pad.half_x, 0.012f});
        }
    }
    const std::vector<Pad>& pads() const override { return shut() ? lid_pads_ : pads_; }
    void press(int pad) override {
        if (shut()) return open(true);
        if (hinge_ && pad == static_cast<int>(pads_.size()) - 1) return open(false);
        const int before = position_;
        if (spring_) position_ = 0;
        position_ = three_ ? std::clamp(position_ + (pad == 0 ? 1 : -1), -1, 1) : -position_;
        if (position_ != before || spring_) flip_left_ = kShortPress;
        pressed_ = true;
    }
    void unpress(int) override { pressed_ = false; }

    GripPoint pinch() const override { return held_ ? GripPoint{} : turning_ || shut() ? lid_edge() : GripPoint{tip(), pinch_}; }
    GripPoint pinch_near(Vec3 finger) const override {
        const GripPoint lever = pinch(), edge = lid_edge();
        return hinge_ && !held_ && length(finger - edge.center) < length(finger - lever.center) ? edge : lever;
    }
    void pinch_from(Vec3 finger) override {
        turning_ = hinge_ && (shut() || length(finger - lid_edge().center) < length(finger - tip()));
        finger_ = finger, lid_from_ = lid_, tapped_ = true;
    }
    GripPoint grip() const override { return pinched_ && !held_ ? GripPoint{} : GripPoint{tip(), grip_}; }
    void grab(const HandState& hand) override {
        held_ = true;
        grabbed_ = hand.palm.p;
        pinched({});
    }
    void hold(const HandState& hand) override { pinched(hand.palm.p - grabbed_); }
    void release(int) override {
        held_ = false;
        unpinch();
    }
    Pose hand_anchor(int) const override { return translation(tip()); }
    void pinched(Vec3 by) override {
        if (turning_) return turn(by);
        const int last = three_ ? 2 : 1;
        if (!pinched_) {
            pinched_ = true;
            at_ = index();
            from_ = static_cast<float>(at_);
        }
        const float to = within_way(from_ - by.z / travel_, 0, static_cast<float>(last), from_);  // away from the player is up
        const int was = at_;
        while (to - static_cast<float>(at_) > kOver) ++at_;
        while (static_cast<float>(at_) - to > kOver) --at_;
        lean_ = to - static_cast<float>(at_);
        if (at_ == was) return;
        haptic_ = haptic::kNotch;
        stopped_for_ = 0;
        if (!three_ || at_ != 1) settle();
    }
    void unpinch() override {
        if (std::exchange(turning_, false)) {
            if (tapped_) open(!open_);
            return;
        }
        if (!pinched_) return;
        settle();
        pinched_ = false;
        lean_ = 0;
    }
    Haptic take_haptic(int) override { return std::exchange(haptic_, {}); }
    void tick(float dt) override {
        flip_left_ = std::max(0.0f, flip_left_ - dt);
        if (pinched_ && (stopped_for_ += dt) > kStop) settle();
        if (spring_ && !pressed_ && !pinched_ && flip_left_ == 0) position_ = 0;
        if (!hinge_) return;
        if (turning_ && !tapped_) return;  // it is in the hand
        left_for_ = position_ == home_ && !pressed_ && !pinched_ && !turning_ ? left_for_ + dt : 0;
        if (closes_ && open_ && left_for_ > kLidWaits) open_ = false;
        lid_ = std::clamp(lid_ + (open_ ? dt : -dt) / kLidSeconds, 0.0f, 1.0f);
    }
    void publish(const std::string& id, Channels& channels) const override {
        const auto put = [&](const char* name, bool on) { channels[id + name] = as_button(on); };
        const bool on = !pulse_ || flip_left_ > 0;
        put(".up", on && position_ > 0);
        if (three_ && !spring_) put(".middle", on && position_ == 0);
        put(".down", on && position_ < 0);
        put(".flip", flip_left_ > 0);
        if (hinge_) put(".cover", open_);
    }
    Pose part(const std::string& node) const override {
        if (node == kLid && hinge_) return lid(lid_);
        if (node != node_) return {};
        return about(pivot_, rotation({1, 0, 0}, -angle_ * shown()));
    }
    bool hidden(const std::string& node) const override { return node == kLid && !hinge_; }
    float radius() const override { return hinge_ ? 0.065f : 0; }  // with the open lid
    void decorate(Decoration& d) const override {
        d.labels.push_back(label_);
        d.labels.insert(d.labels.end(), ends_.begin(), ends_.end());
    }

private:
    static constexpr const char* kLid = "cover";  // the node
    Vec3 tip() const { return part(node_).apply(pivot_ + Vec3{0, lever_, 0}); }
    bool shut() const { return hinge_ && !open_; }
    Pose lid(float open) const { return about(*hinge_, rotation({1, 0, 0}, -kLidOpens * open)); }
    GripPoint lid_edge() const { return hinge_ ? GripPoint{lid(lid_).apply(edge_), shut() ? pinch_ : kLidPinch} : GripPoint{}; }
    void open(bool on) {
        if (open_ == on) return;
        open_ = on, left_for_ = 0, haptic_ = on ? haptic::kUnlock : haptic::kLock;
        if (!on && std::exchange(position_, home_) != home_) flip_left_ = kShortPress;
    }
    void turn(Vec3 by) {  // the lid follows the finger about its hinge
        const auto angle = [&](Vec3 at) { return std::atan2(at.y - hinge_->y, at.z - hinge_->z) * kDegreesPerRadian; };
        float turned = angle(finger_ + by) - angle(finger_);
        if (turned < -180) turned += 360;
        if (turned > 180) turned -= 360;
        turned /= kLidOpens;
        if (tapped_ && std::fabs(turned) < kLidTap) return;
        tapped_ = false;
        lid_ = std::clamp(lid_from_ + turned, 0.0f, 1.0f);
        if (lid_ > 0.6f) open(true);
        if (lid_ < 0.4f) open(false);
    }
    int index() const { return three_ ? position_ + 1 : (position_ + 1) / 2; }
    void settle() {  // the position under the hand becomes the one the game gets
        const int to = three_ ? at_ - 1 : at_ * 2 - 1;
        if (std::exchange(position_, to) != to) flip_left_ = kShortPress;
    }
    float shown() const {
        if (!pinched_) return static_cast<float>(position_);
        const float at = static_cast<float>(at_) + lean_ * 0.4f;
        return three_ ? at - 1 : at * 2 - 1;
    }

    std::string node_;
    Vec3 pivot_;
    float angle_;
    bool spring_, three_, pulse_, pressed_ = false;
    int position_;  // -1 near, 0 middle, 1 far
    float flip_left_ = 0;
    bool pinched_ = false;
    int at_ = 0;  // under the hand, from 0, the near one
    float from_ = 0, lean_ = 0, stopped_for_ = 0;
    float travel_, lever_, pinch_, grip_;  // metres
    bool held_ = false;  // by the whole hand
    Vec3 grabbed_;
    std::vector<Label> ends_;
    Haptic haptic_;
    Label label_;
    std::vector<Pad> pads_, lid_pads_;
    int home_ = 0;  // where it stood at first
    std::optional<Vec3> hinge_;  // nullopt: no lid
    Vec3 edge_, finger_;  // of the shut lid, where it is taken; where the finger took hold of it
    bool open_ = false, closes_ = false;
    bool turning_ = false, tapped_ = false;  // by the trigger; and not yet moved
    float lid_ = 0, lid_from_ = 0, left_for_ = 0;  // 1: open; seconds
};

}  // namespace

Behavior switch_behavior() {
    return {.name = "switch", .make = make<Switch>, .section = Section::Buttons, .label = "SW",
            .channels = {{"up", "Up / on"}, {"middle", "Middle"}, {"down", "Down / off"}, {"flip", "Every flip"}, {"cover", "Cover open"}},
            .settings = {{"positions", "Positions", 0, 0, 0, {{"2", 2}, {"3", 3}}},
                         explained({"pulse", "Signal of a position", 0, 0, 0, {{"hold", false}, {"pulse", true}}}, "Hold: on while it stands there. Pulse: a short press at the move"),
                         explained(yes_no("spring", "Returns to middle", false), "Let go, it goes back to the middle by itself"),
                         explained(yes_no("cover", "Safety cover", false), "A cover to be opened first, against a press by accident"),
                         {"cover_closes", "Cover closes", 0, 0, 0, {{"by hand", false}, {"by itself", true}}, "cover", "true"}},
            .unused = [](const std::string& channel, const nlohmann::json& params) {
                return (channel.ends_with(".middle") && params.value("positions", 2) == 2) || (channel.ends_with(".cover") && !params.value("cover", false));
            },
            .stands = [](const std::string& channel, const nlohmann::json& params) { return channel.ends_with(".cover") || (!channel.ends_with(".flip") && !params.value("pulse", false)); },
            .all_channels = {{"positions", 3}, {"cover", true}}};
}

Behavior gear_lever_behavior() {
    Behavior b = switch_behavior();
    b.name = "gear_lever";
    b.label = "GEAR";
    std::erase_if(b.settings, [](const Setting& s) { return s.key != "positions" && s.key != "pulse"; });
    b.all_channels = {{"positions", 3}};
    return b;
}

}  // namespace anycockpit

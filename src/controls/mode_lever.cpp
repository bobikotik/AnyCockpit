// Mode lever: slides from one position to the next and never rests between them, while the trigger of the holding hand is the
// thrust. What the positions mean is up to the bindings: flight modes, gears of a ship, stages of a jump, stances.
//   pos_1..pos_7      on while it stands there; 1 is nearest to the player
//   enter_1..enter_7  a short press on arrival
//   leave_1..leave_7  a short press on the way out
//   thrust            the trigger, + forward, - back, as the position says
// A position counts once the lever has stood there for a moment, so that the game does not see those it is only pushed through.
#include "controls/behaviors.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace anycockpit {

namespace {

constexpr int kMost = 7;
constexpr float kWidest = 30;     // % of the way from one position to the next at most, unless "places" says otherwise
constexpr float kNarrowest = 10;  // %
constexpr float kOver = 0.6f;      // share of that way after which it jumps to the next one: no flutter between two
constexpr float kGive = 0.5f;      // how much of the way of the hand the handle shows before it jumps
constexpr float kStiff = 0.025f;   // metres more to push it into a stiff position
constexpr float kStiffGive = 0.3f;  // of the way to the next; there the handle waits until it breaks through
constexpr float kArrive = 0.15f;   // seconds
constexpr float kPulse = 0.12f;    // seconds; long enough for a game running at a low frame rate
constexpr float kSettle = 0.03f;   // seconds
constexpr Response kThrust{0.05f, 1.0f};
constexpr Haptic kBreak{0.060f, 100, 1.00f, 260};  // through into a stiff position

struct Position {
    std::string name;
    int way = 1;  // of the thrust: 1 forward, -1 back, 0: the trigger is a button
    bool stiff = false, springs = false;
};

std::string entry(const nlohmann::json& p, const char* key, int n, const char* usual) {
    const auto all = p.find(key);
    if (all == p.end()) return usual;
    if (!all->is_array()) throw std::runtime_error(std::string("mode_lever: ") + key + " must be a list, one entry for each position");
    return n < static_cast<int>(all->size()) && !(*all)[n].is_null() ? (*all)[n].get<std::string>() : usual;
}

Position position(const nlohmann::json& p, int n) {
    Position one;
    one.name = entry(p, "marks", n, "");
    if (one.name.empty()) one.name = std::to_string(n + 1);
    const std::string trigger = entry(p, "trigger", n, "forward"), lever = entry(p, "lever", n, "stays");
    if (trigger != "forward" && trigger != "back" && trigger != "button") throw std::runtime_error("mode_lever: trigger must be \"forward\", \"back\" or \"button\"");
    if (lever != "stays" && lever != "stiff" && lever != "springs") throw std::runtime_error("mode_lever: lever must be \"stays\", \"stiff\" or \"springs\"");
    one.way = trigger == "forward" ? 1 : trigger == "back" ? -1 : 0;
    one.stiff = lever == "stiff";
    one.springs = lever == "springs";
    return one;
}

// Where the positions are, % of the way. In a row whatever the settings say, so that the menu can change one after the other.
std::vector<float> places(const nlohmann::json& p) {
    const int count = p.value("positions", 5);
    const float step = std::min(kWidest, 100.0f / static_cast<float>(count - 1));
    std::vector<float> all;
    const auto own = p.find("places");
    if (own != p.end() && !own->is_array()) throw std::runtime_error("mode_lever: places must be a list, one number for each position");
    for (int n = 0; n < count; ++n) {
        float at = 50 + (static_cast<float>(n) - static_cast<float>(count - 1) / 2) * step;
        if (own != p.end() && n < static_cast<int>(own->size()) && !(*own)[n].is_null()) at = (*own)[n].get<float>();
        if (!(at >= 0 && at <= 100)) throw std::runtime_error("mode_lever: places must be 0..100");
        all.push_back(at);
    }
    for (int n = 1; n < count; ++n) all[n] = std::max(all[n], all[n - 1] + kNarrowest);
    all.back() = std::min(all.back(), 100.0f);
    for (int n = count - 2; n >= 0; --n) all[n] = std::min(all[n], all[n + 1] - kNarrowest);
    return all;
}

class ModeLever final : public IControl {
public:
    explicit ModeLever(const nlohmann::json& p)
        : node_(p.value("moving_node", "handle")),
          grip_{vec3(p.at("grip").at("center")), p.at("grip").at("radius").get<float>()},
          scale_(vec3(p.at("scale"))),
          response_(response_from(p, "thrust", kThrust)),
          buttons_(p) {
        const int count = p.value("positions", 5), first = p.value("initial", 1);
        if (count < 2 || count > kMost) throw std::runtime_error("mode_lever: positions must be 2..7");
        if (first < 1 || first > kMost) throw std::runtime_error("mode_lever: initial must be 1..7");
        for (int n = 0; n < count; ++n) positions_.push_back(position(p, n));
        const std::string thrust = p.value("thrust", "held");
        if (thrust != "held" && thrust != "kept") throw std::runtime_error("mode_lever: thrust must be \"held\" or \"kept\"");
        keeps_ = thrust == "kept";
        const Vec3 travel = vec3(p.at("travel"));
        const float whole = length(travel);
        if (whole < 0.03f) throw std::runtime_error("mode_lever: travel is too short");
        along_ = travel * (1 / whole);
        for (const float percent : places(p)) places_.push_back(percent / 100 * whole);
        at_ = seen_ = home_ = std::min(first, count) - 1;
        if (positions_[at_].springs)
            for (int n = count - 1; n >= 0; --n)
                if (!positions_[n].springs) home_ = n;
        shown_ = places_[at_];
    }

    GripPoint grip() const override { return {moved().apply(grip_.center), grip_.radius}; }
    void grab(const HandState& hand) override {
        last_ = hand.palm.p;
        offset_ = 0;
        stopped_ = pulling_ = false;
        steps_.reset({});
        hold(hand);
    }
    void hold(const HandState& hand) override {
        offset_ += dot(hand.palm.p - last_, along_);
        last_ = hand.palm.p;
        while (offset_ != 0) {
            const int way = offset_ > 0 ? 1 : -1, to = at_ + way;
            if (to < 0 || to >= static_cast<int>(positions_.size())) {
                if (std::fabs(offset_) > 0.006f && !std::exchange(stopped_, true)) feel(haptic::kStop);
                offset_ = 0;  // pushing past the end must not have to be undone
                break;
            }
            const bool stiff = positions_[to].stiff;
            const float gap = std::fabs(places_[to] - places_[at_]), needed = kOver * gap + (stiff ? kStiff : 0);
            if (std::fabs(offset_) <= needed) {
                if (stiff && std::fabs(offset_) > kOver * gap / 2 && steps_.update({offset_, 0, 0})) feel(haptic::step(0.4f));
                break;
            }
            at_ = to;
            arrived_for_ = 0;
            offset_ -= static_cast<float>(way) * (stiff ? needed : gap);
            steps_.reset({offset_, 0, 0});
            stopped_ = false;
            if (!positions_[at_].springs) home_ = at_;
            feel(stiff ? kBreak : haptic::kNotch);
        }

        const bool gas = positions_[seen_].way != 0;
        const float pull = std::clamp(hand.trigger, 0.0f, 1.0f);
        if (pull < 0.1f) pulling_ = true;  // a trigger that was down at the grab was not for this control
        const float wanted = gas && pulling_ ? pull : 0;
        pull_ = keeps_ ? std::max(pull_, response_.apply(wanted) > 0 ? wanted : 0) : wanted;
        feel(buttons_.update(hand, gas));
        if (keeps_ && hand.lower) pull_ = 0;
    }
    void release(int) override {
        offset_ = 0;
        buttons_.clear();
        if (!keeps_) pull_ = 0;
        if (positions_[at_].springs && at_ != home_) {
            at_ = home_;
            arrived_for_ = 0;
        }
    }
    void tick(float dt) override {
        buttons_.tick(dt);
        pulse_left_ = std::max(0.0f, pulse_left_ - dt);
        if (at_ != seen_ && (arrived_for_ += dt) >= kArrive) {
            if (positions_[at_].way != positions_[seen_].way) pull_ = 0, pulling_ = false;  // full ahead must not become full astern
            left_ = seen_;
            seen_ = at_;
            pulse_left_ = kPulse;
        }
        const float to = places_[at_] + give();
        shown_ = std::fabs(to - shown_) < 0.0001f ? to : shown_ + (to - shown_) * (1 - std::exp(-dt / kSettle));
    }
    void publish(const std::string& id, Channels& channels) const override {
        buttons_.publish(id, channels);
        const auto put = [&](const std::string& name, bool on) { channels[id + "." + name] = {ChannelKind::Button, on ? 1.0f : 0.0f}; };
        if (keeps_) put("lower", false);  // it takes the thrust off
        channels[id + ".thrust"] = {ChannelKind::Axis, static_cast<float>(positions_[seen_].way) * response_.apply(pull_)};
        for (int n = 0; n < kMost; ++n) {
            const std::string number = std::to_string(n + 1);
            put("pos_" + number, n == seen_);
            put("enter_" + number, n == seen_ && pulse_left_ > 0);
            put("leave_" + number, n == left_ && pulse_left_ > 0);
        }
    }

    Pose part(const std::string& node) const override {
        const Pose slid = moved();
        if (const auto button = buttons_.part(node)) return slid * *button;
        return without_side(node) == node_ ? slid : Pose{};
    }
    Pose hand_anchor(int hand) const override { return moved() * buttons_.palm(hand).value_or(translation(grip_.center)); }
    bool seats_hand() const override { return buttons_.palm(0).has_value(); }
    bool lit(const std::string& node) const override { return buttons_.lit(node) || (pull_ > 0 && without_side(node) == "trigger"); }
    std::vector<Tunable> tunables() const override {
        std::vector<Tunable> all{{"thrust", response_, pull_}};
        buttons_.add_tunable(all);
        return all;
    }
    // Names on both sides of the slot: the hand hides one of them.
    void decorate(Decoration& d) const override {
        constexpr float kHalf = 0.0145f;
        float deep = 0.0060f;
        for (size_t n = 1; n < places_.size(); ++n) deep = std::min(deep, (places_[n] - places_[n - 1]) * 0.42f);
        for (int n = 0; n < static_cast<int>(positions_.size()); ++n) {
            const Vec3 at = scale_ + along_ * places_[n];
            for (const float side : {-1.0f, 1.0f}) {
                const Vec3 here{at.x * side, at.y, at.z};
                d.blocks.push_back({here, {kHalf, 0.0004f, deep}, {0.05f, 0.05f, 0.055f}, -1, n == at_});
                d.labels.push_back({positions_[n].name, here + Vec3{0, 0.0008f, 0}, deep * 1.5f, kHalf * 1.85f, n == at_});
                if (positions_[n].stiff)  // a bar where it resists
                    d.blocks.push_back({here + along_ * ((places_[n > 0 ? n - 1 : 1] - places_[n]) / 2), {kHalf, 0.0006f, 0.0007f}, {0.62f, 0.04f, 0.02f}});
            }
        }
    }
    Haptic take_haptic(int) override { return std::exchange(haptic_, {}); }

private:
    void feel(Haptic h) { haptic_ = strongest(haptic_, h); }
    Pose moved() const { return translation(along_ * shown_); }
    float give() const {
        const int to = at_ + (offset_ > 0 ? 1 : -1);
        if (to < 0 || to >= static_cast<int>(positions_.size())) return 0;
        const float most = std::fabs(places_[to] - places_[at_]) * (positions_[to].stiff ? kStiffGive : kOver * kGive);
        return std::clamp(offset_ * kGive, -most, most);
    }

    std::string node_;
    GripPoint grip_;
    Vec3 scale_, along_;  // names beside the slot at its near end; the way of the lever
    std::vector<Position> positions_;
    std::vector<float> places_;  // metres along the slot, ascending
    bool keeps_ = false;  // the thrust stays when the trigger is let go

    int at_ = 0;    // where the lever is
    int seen_ = 0;  // what the game knows
    int home_ = 0;  // where it springs back to
    int left_ = -1;
    float arrived_for_ = 0, pulse_left_ = 0;  // seconds
    float offset_ = 0;  // metres, of the hand from the position
    float shown_ = 0;   // metres
    Vec3 last_;
    bool stopped_ = false, pulling_ = false;
    float pull_ = 0;
    Response response_;
    Ratchet steps_{0.005f};
    Haptic haptic_;
    HeldButtons buttons_;
};

bool any_trigger(const nlohmann::json& params, bool button) {
    for (int n = 0; n < params.value("positions", 5); ++n)
        if ((entry(params, "trigger", n, "forward") == "button") == button) return true;
    return false;
}

}  // namespace

Behavior mode_lever_behavior() {
    return {.name = "mode_lever", .make = make<ModeLever>, .shelf = Behavior::Shelf::Held, .place = translation({0, -0.45f, -0.45f}),
            .settings = {{"positions", "Positions", 2, kMost, 1},
                         {"thrust", "Thrust", 0, 0, 0, {{"while pulled", "held"}, {"stays", "kept"}}},
                         ministick_setting()},
            .mark_settings = {{.key = "places", .name = "Place, %", .low = 0, .high = 100, .step = 5, .row = places},
                              {"trigger", "Trigger", 0, 0, 0, {{"forward", "forward"}, {"back", "back"}, {"button", "button"}}},
                              {"lever", "Holding", 0, 0, 0, {{"stays", "stays"}, {"stiff", "stiff"}, {"springs back", "springs"}}}},
            .more = {"marks", "initial"},
            .unused = [](const std::string& channel, const nlohmann::json& params) {
                if (channel.ends_with(".lower")) return params.value("thrust", "held") == "kept";
                if (channel.ends_with(".trigger")) return !any_trigger(params, true);
                if (channel.ends_with(".thrust")) return !any_trigger(params, false);
                for (const char* kind : {".pos_", ".enter_", ".leave_"})
                    if (channel.find(kind) != std::string::npos) return std::stoi(channel.substr(channel.find_last_of('_') + 1)) > params.value("positions", 5);
                return false;
            },
            .stands = [](const std::string& channel, const nlohmann::json&) { return channel.find(".pos_") != std::string::npos; },
            .marks = [](const nlohmann::json& params) { return params.value("positions", 5); },
            .reference = "- `marks` — names of the positions, the first is nearest to the player: `[\"REV\", \"NORM\", \"TURBO\"]`; up to 6 capitals\n"
                         "- `initial` — the position it stands at first: 1..7; normally `1`\n"
                         "- `places` — the lever changes over a little past half of the way between two places, for a `stiff` one 2.5 cm later. At least 10 between two; normally evenly spread\n"
                         "\nWith `\"thrust\": \"kept\"` the thrust stays at the deepest pull of the trigger; `lower` (A/X) takes it off and is no button then. "
                         "It is also taken off when the lever goes to a position with another `trigger`. "
                         "A `stiff` position needs a much stronger push, one that `springs` sends the lever back when it is let go. "
                         "A position counts after the lever has stood there for 0.15 s, so those it is pushed through are not seen by the game. "
                         "`pos_1`… are on all the time, `enter_1`… and `leave_1`… are short presses, for a game that toggles a mode with a key.\n"};
}

}  // namespace anycockpit

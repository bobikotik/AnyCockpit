// Gear lever: an H-shaped gate where a gear stays engaged, or a sequential one that springs back.
#include "controls/behaviors.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "core/feel.h"

namespace anycockpit {

namespace {

// Metres at the knob.
constexpr float kColumn = 0.040f, kThrow = 0.050f;
constexpr float kEnter = 0.018f, kLeave = 0.012f;  // from the neutral lane into a gear, and back
constexpr float kPlay = 0.6f;                      // how much of the way to kEnter the lever shows
constexpr float kEngaged = 0.7f, kDisengaged = 0.5f;  // shares of the throw
constexpr float kReversePause = 0.2f;  // seconds in neutral, so that 5-4 and 5-6 never end in reverse
constexpr float kSettle = 0.03f;       // seconds; the lever follows its logical place
constexpr int kReverse = 8, kUp = 9, kDown = 10;

const char* channel_of(int gear) {
    static const char* const kNames[] = {"", ".gear_1", ".gear_2", ".gear_3", ".gear_4", ".gear_5", ".gear_6", ".gear_7", ".gear_r", ".shift_up", ".shift_down"};
    return kNames[gear];
}

class Shifter final : public IControl {
public:
    explicit Shifter(const nlohmann::json& p)
        : node_(p.value("moving_node", "handle")),
          pivot_(vec3(p.at("pivot"))),
          grip_{vec3(p.at("grip").at("center")), p.at("grip").at("radius").get<float>()},
          plate_(p.at("plate_height").get<float>()),
          buttons_(p) {
        const std::string gate = p.value("gate", "6");
        if (gate == "sequential") gears_ = {{kDown, kUp}};
        else if (gate == "5") gears_ = {{1, 2}, {3, 4}, {5, kReverse}};
        else if (gate == "6") gears_ = {{1, 2}, {3, 4}, {5, 6}, {0, kReverse}};
        else if (gate == "7") gears_ = {{1, 2}, {3, 4}, {5, 6}, {7, kReverse}};
        else throw std::runtime_error("shifter: gate must be \"5\", \"6\", \"7\" or \"sequential\"");
        length_ = grip_.center.y - pivot_.y;
        if (!(length_ > 2 * kThrow) || !(plate_ > pivot_.y)) throw std::runtime_error("shifter: the pivot must lie deeper under the grip and the plate");
        x_ = shown_x_ = rest();
    }

    bool drives() const override { return true; }
    GripPoint grip() const override { return {tilt().apply(grip_.center), grip_.radius}; }

    void grab(const HandState& hand) override {
        held_ = true;
        from_ = hand.palm.p;
        base_x_ = x_;
        base_y_ = y_;
        refused_ = false;
        hold(hand);
    }
    void hold(const HandState& hand) override {
        float x = base_x_ + hand.palm.p.x - from_.x;
        float y = base_y_ - (hand.palm.p.z - from_.z);  // + forward
        // Pushing past the end must not have to be undone before the lever moves back.
        if (const float in = std::clamp(x, column_x(0), column_x(last())); in != x) base_x_ += in - x, x = in;
        if (const float in = std::clamp(y, -kThrow, kThrow); in != y) {
            base_y_ += in - y, y = in;
            if (side_) base_x_ += column_x(column_) - x, x = column_x(column_);  // the gear is in: the next way starts from it
        }

        if (side_ && static_cast<float>(side_) * y < kLeave) {
            side_ = 0;
            neutral_for_ = 0;
            reverse_free_ = false;
        }
        if (!side_) {
            const int before = nearest(x_);
            x_ = x;
            y_ = std::clamp(y, -kEnter, kEnter) * kPlay;
            if (nearest(x_) != before) feel(haptic::step(0.35f));
            if (std::fabs(y) < kEnter) {
                refused_ = false;
                if (neutral_for_ >= kReversePause) reverse_free_ = true;
            } else {
                const int c = nearest(x), to = y > 0 ? 1 : -1, gear = gear_at(c, to);
                if (gear && (gear != kReverse || reverse_free_)) {
                    column_ = c;
                    side_ = to;
                } else if (!std::exchange(refused_, true)) {
                    feel(haptic::kStop);
                }
            }
        }
        if (side_) {
            x_ = column_x(column_);
            y_ = y;
        }
        settle_gear();

        HandState rest = hand;
        rest.trigger = 0;  // a pedal, not a button
        feel(buttons_.update(rest));
    }
    void release(int) override {
        held_ = false;
        buttons_.clear();
        if (side_ && gear_ && !sequential()) {
            y_ = static_cast<float>(side_) * kThrow;
            return;
        }
        if (side_) neutral_for_ = 0;
        side_ = 0;
        y_ = 0;
        x_ = rest();
        settle_gear();
    }
    void tick(float dt) override {
        buttons_.tick(dt);
        if (!side_) neutral_for_ += dt;
        const float blend = 1 - std::exp(-dt / kSettle);
        const auto follow = [blend](float& shown, float to) { shown = std::fabs(to - shown) < 0.0002f ? to : shown + (to - shown) * blend; };
        follow(shown_x_, x_);
        follow(shown_y_, y_);
    }

    void publish(const std::string& id, Channels& channels) const override {
        for (int gear = 1; gear <= kDown; ++gear) channels[id + channel_of(gear)] = {ChannelKind::Button, gear == gear_ ? 1.0f : 0.0f};
        buttons_.publish(id, channels);
        channels.erase(id + ".trigger");
    }
    std::vector<Tunable> tunables() const override {
        std::vector<Tunable> all;
        buttons_.add_tunable(all);
        return all;
    }
    Pose part(const std::string& node) const override { return node == node_ ? tilt() : Pose{}; }
    Pose hand_anchor(int) const override { return tilt() * translation(grip_.center); }
    Haptic take_haptic(int) override { return std::exchange(haptic_, {}); }

    // The gate is where the lever passes through the plate.
    void decorate(Decoration& d) const override {
        const float scale = (plate_ - pivot_.y) / length_, top = plate_ + 0.0004f;
        const auto at = [&](float x, float y) { return Vec3{pivot_.x + x * scale, top, pivot_.z - y * scale}; };
        constexpr float kLine = 0.0012f, kLabelOut = 0.0095f;
        const Vec3 shine{0.5f, 0.5f, 0.5f};
        const float wide = (column_x(last()) - column_x(0)) / 2 * scale;
        d.blocks.push_back({at(0, 0), {wide + kLine, 0.0004f, kLine}, shine});
        for (int c = 0; c <= last(); ++c)
            for (const int to : {1, -1}) {
                const int gear = gear_at(c, to);
                if (!gear) continue;
                const float half = kThrow * scale / 2, sign = static_cast<float>(to);
                d.blocks.push_back({at(column_x(c), sign * kThrow / 2), {kLine, 0.0004f, half}, shine});
                const Vec3 mark = at(column_x(c), sign * kThrow) + Vec3{0, 0, -sign * kLabelOut};
                const bool on = gear == gear_;
                d.blocks.push_back({mark, {0.0075f, 0.0004f, 0.0065f}, {0.05f, 0.05f, 0.055f}, -1, on});
                const std::string name = gear == kReverse ? "R" : gear == kUp ? "+" : gear == kDown ? "-" : std::to_string(gear);
                d.labels.push_back({name, mark + Vec3{0, 0.0008f, 0}, 0.011f, 0, on});
            }
    }

private:
    struct Column { int forward, back; };  // gears; 0: there is none

    bool sequential() const { return gears_.size() == 1; }
    int last() const { return static_cast<int>(gears_.size()) - 1; }
    float column_x(int c) const { return (static_cast<float>(c) - static_cast<float>(last()) / 2) * kColumn; }
    float rest() const { return column_x(std::min(1, last())); }  // between the third and the fourth gear
    int nearest(float x) const { return std::clamp(static_cast<int>(std::lround(x / kColumn + static_cast<float>(last()) / 2)), 0, last()); }
    int gear_at(int c, int to) const { return to > 0 ? gears_[c].forward : gears_[c].back; }

    void settle_gear() {
        const float in = side_ ? std::fabs(y_) / kThrow : 0;
        const int now = in >= kEngaged || (in >= kDisengaged && gear_ == gear_at(column_, side_)) ? gear_at(column_, side_) : 0;
        if (now != gear_) feel(now ? haptic::kNotch : haptic::kRelease);
        gear_ = now;
    }
    void feel(Haptic h) {
        if (held_) haptic_ = strongest(haptic_, h);
    }
    Pose tilt() const {
        const float side = std::asin(shown_x_ / length_), forward = std::asin(shown_y_ / length_ / std::cos(side));
        return translation(pivot_) * rotation({1, 0, 0}, -forward * kDegreesPerRadian) * rotation({0, 0, 1}, -side * kDegreesPerRadian) * translation(pivot_ * -1.0f);
    }

    std::string node_;
    Vec3 pivot_;
    GripPoint grip_;
    float plate_, length_ = 0;
    std::vector<Column> gears_;
    HeldButtons buttons_;
    bool held_ = false;
    int column_ = 0, side_ = 0;  // the gear slot it is in: 1 forward, -1 back, 0 the neutral lane
    float x_ = 0, y_ = 0;        // of the knob: right, forward
    int gear_ = 0;
    Vec3 from_;
    float base_x_ = 0, base_y_ = 0;
    float neutral_for_ = 0;
    bool reverse_free_ = true, refused_ = false;
    float shown_x_ = 0, shown_y_ = 0;
    Haptic haptic_;
};

}  // namespace

Behavior shifter_behavior() {
    return {.name = "shifter", .make = make<Shifter>, .shelf = Behavior::Shelf::Held, .place = translation({0.3f, -0.55f, -0.4f}),
            .settings = {{"gate", "Pattern", 0, 0, 0, {{"5 + R", "5"}, {"6 + R", "6"}, {"7 + R", "7"}, {"sequential", "sequential"}}}, ministick_setting()},
            .unused = [](const std::string& channel, const nlohmann::json& params) {
                const std::string gate = params.value("gate", "");
                const auto has = [&](const char* part) { return channel.find(part) != std::string::npos; };
                if (gate == "sequential" ? has(".gear_") : has(".shift_")) return true;
                return (gate == "5" && has(".gear_6")) || ((gate == "5" || gate == "6") && has(".gear_7"));
            }};
}

}  // namespace anycockpit

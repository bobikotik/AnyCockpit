#include <algorithm>
#include <cmath>

#include "controls/held.h"

namespace anycockpit {

namespace {
constexpr float kLongestTap = 0.25f;
constexpr Response kMini{0.12f, 1.3f};

bool is_hat(const nlohmann::json& params) {
    const std::string mode = params.value("ministick", "axis");
    if (mode != "axis" && mode != "hat") throw std::runtime_error("ministick must be \"axis\" or \"hat\"");
    return mode == "hat";
}

// The Quest 3 controller in its own space (metres, handle along +Z), measured on the model that comes with SteamVR.
// The left one is its mirror image. tools/assets/make_models.py builds the head from the same numbers.
constexpr float kFaceSlope = 35.4f;  // the face with the buttons, from +Y towards -Z
const Vec3 kPalm{0, 0.003f, 0.097f}, kTriggerPivot{0, -0.0287f, 0.0406f};
const Vec3 kStickPivot{0.0052f, -0.0077f, 0.0450f};  // right hand
constexpr float kPalmTilt = 5.0f, kTriggerSwing = 16, kStickSwing = 20, kTravel = 0.0015f;

// "roll_deg" turns the hand about the forearm until it lies on top, "yaw_deg" the elbow outwards; "apart" puts each hand on its own
// side of the middle, for what is held by both. So it is another head for each hand.
// `yaw`: instead of its own.
std::optional<std::array<Pose, 2>> heads_of(const nlohmann::json& params, std::optional<float> yaw = std::nullopt) {
    if (!params.contains("head")) return std::nullopt;
    const auto& h = params.at("head");
    const Pose tilt = rotation({1, 0, 0}, h.at("tilt_deg").get<float>());
    const Vec3 palm = vec3(h.at("position")) + tilt.apply(kPalm);  // stays where it is
    const auto turned = [&](float side) {
        return translation(palm + Vec3{side * h.value("apart", 0.0f), 0, 0}) * rotation({0, 1, 0}, side * yaw.value_or(h.value("yaw_deg", 0.0f))) * tilt * rotation({0, 0, 1}, side * h.value("roll_deg", 0.0f)) * translation(kPalm * -1.0f);
    };
    return std::array{turned(-1), turned(1)};
}
}  // namespace

HeldButtons::HeldButtons(const nlohmann::json& params) : HeldButtons(is_hat(params), heads_of(params, params.contains("handle_deg") ? std::optional(params["handle_deg"].get<float>()) : std::nullopt), heads_of(params), response_from(params, "mini", kMini)) {}

void HeldButtons::add_tunable(std::vector<Tunable>& all) const {
    if (!hat_mode_) all.push_back({"mini", mini_, std::min(std::hypot(lean_x_, lean_y_), 1.0f)});
}

std::string without_side(const std::string& node) {
    for (const char* side : {"_left", "_right"})
        if (node.ends_with(side)) return node.substr(0, node.size() - std::string(side).size());
    return node;
}

std::optional<Pose> HeldButtons::palm(int hand) const {
    if (!heads_) return std::nullopt;
    return (*heads_)[hand] * translation(kPalm) * rotation({1, 0, 0}, kPalmTilt);
}

std::optional<Pose> HeldButtons::part(const std::string& node) const {
    if (!heads_) return std::nullopt;
    const size_t hand = node.ends_with("_left") ? 0 : 1;
    const Pose &head = (*heads_)[hand], &built = (*built_)[hand];
    const std::string name = without_side(node);
    const Pose face = rotation({1, 0, 0}, -kFaceSlope);
    const auto pressed = [&](bool on) { return translation(face.rotate({0, on ? -kTravel : 0.0f, 0})); };
    Pose moved;
    if (name == "trigger") moved = about(kTriggerPivot, rotation({1, 0, 0}, -kTriggerSwing * pull_));
    else if (name == "lower") moved = pressed(lower_.on);
    else if (name == "upper") moved = pressed(upper_.on);
    else if (name == "ministick") {
        Vec3 pivot = kStickPivot;
        if (node.ends_with("_left")) pivot.x = -pivot.x;
        moved = pressed(click_.on) * about(pivot, face * rotation({1, 0, 0}, -kStickSwing * lean_y_) *
                                                      rotation({0, 0, 1}, -kStickSwing * lean_x_) * inverse(face));
    } else if (name != "rest") return std::nullopt;
    return head * moved * inverse(built);
}

bool HeldButtons::lit(const std::string& node) const {
    if (!heads_) return false;
    const std::string name = without_side(node);
    return (name == "trigger" && trigger_.on) || (name == "lower" && lower_.on) || (name == "upper" && upper_.on) ||
           (name == "ministick" && (click_.on || hat_ >= 0 || x_ != 0 || y_ != 0)) || (name == "rest" && rest_.on);
}

void HeldButtons::Latch::update(bool pressed) {
    if (!pressed) armed = true;
    on = pressed && armed;
}

Haptic HeldButtons::update(const HandState& h, bool gas) {
    const bool before[] = {trigger_.on, lower_.on, upper_.on, click_.on};
    const int hat_before = hat_;
    const bool rested = rest_.on;
    pull_ = std::clamp(h.trigger, 0.0f, 1.0f);
    lean_x_ = std::clamp(h.stick_x, -1.0f, 1.0f);
    lean_y_ = std::clamp(h.stick_y, -1.0f, 1.0f);
    rest_.update(h.thumbrest);
    const bool tapped = rested && !rest_.on && touched_for_ <= kLongestTap;
    if (tapped) tap_left_ = kShortPress;
    if (!rest_.on) touched_for_ = 0;
    if (gas) trigger_ = {};
    else trigger_.update(h.trigger > (trigger_.on ? 0.4f : 0.6f));
    lower_.update(h.lower);
    upper_.update(h.upper);
    click_.update(h.stick_click);
    const bool pushed = std::hypot(h.stick_x, h.stick_y) >= (stick_.on ? 0.4f : 0.6f);
    stick_.update(pushed);
    x_ = y_ = 0;
    hat_ = -1;
    if (hat_mode_) {
        if (stick_.on) hat_ = std::fabs(h.stick_y) > std::fabs(h.stick_x) ? (h.stick_y > 0 ? 0 : 2) : (h.stick_x > 0 ? 1 : 3);
    } else if (const float push = std::hypot(h.stick_x, h.stick_y); stick_.armed && push > mini_.deadzone) {
        // Shaped by the distance from the centre, so that diagonals stay diagonal.
        const float scale = mini_.apply(push) / push;
        x_ = h.stick_x * scale;
        y_ = h.stick_y * scale;
    }

    Haptic felt = hat_ != hat_before && hat_ >= 0 ? haptic::kHat : Haptic{};
    const bool after[] = {trigger_.on, lower_.on, upper_.on, click_.on};
    for (int i = 0; i < 4; ++i)
        if (before[i] != after[i]) felt = strongest(felt, after[i] ? haptic::kPress : haptic::kRelease);
    return tapped ? strongest(felt, haptic::kHat) : felt;
}

void HeldButtons::imitate(const std::map<std::string, float>& moves) {
    const auto at = [&](const char* name) { const auto m = moves.find(name); return m == moves.end() ? 0.0f : m->second; };
    HandState h;
    h.trigger = at("trigger"), h.stick_x = at("mini_x"), h.stick_y = at("mini_y");
    h.lower = at("lower") > 0.5f, h.upper = at("upper") > 0.5f, h.stick_click = at("click") > 0.5f;
    update(h);
}

bool HeldButtons::is_button(const std::string& f) { return f == "trigger" || f == "lower" || f == "upper" || f == "click"; }

void HeldButtons::add_followers(std::vector<std::string>& all) {
    for (const char* f : {"mini_x", "mini_y", "trigger", "lower", "upper", "click"}) all.push_back(f);
}

void HeldButtons::tick(float dt) {
    if (rest_.on) touched_for_ += dt;
    tap_left_ = std::max(0.0f, tap_left_ - dt);
}

void HeldButtons::publish(const std::string& id, Channels& channels) const {
    const auto put = [&](const char* name, bool on) { channels[id + "." + name] = {ChannelKind::Button, on ? 1.0f : 0.0f}; };
    channels[id + ".mini_x"] = {ChannelKind::Axis, x_};  // + right
    channels[id + ".mini_y"] = {ChannelKind::Axis, y_};  // + up
    put("trigger", trigger_.on);
    put("lower", lower_.on);
    put("upper", upper_.on);
    put("click", click_.on);
    put("rest", rest_.on);
    put("rest_tap", tap_left_ > 0);
    put("hat_up", hat_ == 0);
    put("hat_right", hat_ == 1);
    put("hat_down", hat_ == 2);
    put("hat_left", hat_ == 3);
}

}  // namespace anycockpit

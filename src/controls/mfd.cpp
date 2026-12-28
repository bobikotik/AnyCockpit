// A display with five keys on each side, as in the cockpit of a fighter: btn_1..btn_20, clockwise from the far left corner.
// The names of the keys stand on the display beside them, as the pages of a real one do. In the middle there is a window of the
// desktop, or a half of it, over the whole display, with the names on top; without one the name of the display, or nothing at all, so that a
// display of the game is seen there.
#include "controls/behaviors.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace anycockpit {

namespace {

constexpr int kSide = 5, kKeys = 4 * kSide;
constexpr float kHalfX = 0.0975f, kHalfZ = 0.0905f;       // of the frame, metres
constexpr float kScreenX = 0.0750f, kScreenZ = 0.0680f;   // half of the display
constexpr float kPitchX = 0.0275f, kPitchZ = 0.0250f;     // from key to key
constexpr float kTop = 0.0080f, kGlass = 0.0062f;         // heights
constexpr float kKeyUp = 0.0035f, kKeyIn = 0.0022f;       // a key above the frame; how deep it goes
constexpr float kLetter = 0.0072f;
constexpr float kNameX = 0.030f, kNameZ = 0.0125f;        // room for names at the sides, and far and near

class Mfd final : public IControl {
public:
    explicit Mfd(const nlohmann::json& p) : names_(p.value("marks", std::vector<std::string>{})), title_(p.value("label", "")) {
        names_.resize(kKeys);
        const std::string part = p.value("part", "all");
        if (part != "all" && part != "left" && part != "right") throw std::runtime_error("mfd: part must be \"all\", \"left\" or \"right\"");
        const std::string middle = p.value("middle", "dark");
        if (middle != "dark" && middle != "open") throw std::runtime_error("mfd: middle must be \"dark\" or \"open\"");
        open_ = middle == "open" && p.value("window", "").empty();
        screen_ = {p.value("window", ""), p.value("fps", 15.0f), {}, 0, 0, part == "left" ? Screen::Part::Left : part == "right" ? Screen::Part::Right : Screen::Part::All};
        if (!(screen_.fps >= 1 && screen_.fps <= 60)) throw std::runtime_error("fps must be 1..60");
        const std::string picture = p.value("picture", "fill");
        if (picture != "fill" && picture != "whole") throw std::runtime_error("mfd: picture must be \"fill\" or \"whole\"");
        screen_.fill = picture == "fill";
        const auto room = [&](int side, float wide) {
            return screen_.source.empty() && std::any_of(names_.begin() + side * kSide, names_.begin() + (side + 1) * kSide, [](const std::string& n) { return !n.empty(); }) ? wide : 0.001f;
        };
        const float far = kScreenZ - room(0, kNameZ), right = kScreenX - room(1, kNameX), near = kScreenZ - room(2, kNameZ), left = kScreenX - room(3, kNameX);
        screen_.center = {(right - left) / 2, kGlass + 0.0005f, (near - far) / 2};
        screen_.half_x = (left + right) / 2, screen_.half_z = (far + near) / 2;
        for (int n = 0; n < kKeys; ++n) pads_.push_back({key(n) + Vec3{0, kTop + kKeyUp, 0}, across(n) ? 0.0120f : 0.0115f, across(n) ? 0.0115f : 0.0110f});
    }

    const std::vector<Pad>& pads() const override { return pads_; }
    void press(int pad) override { ++down_[pad]; }
    void unpress(int pad) override { down_[pad] = std::max(0, down_[pad] - 1); }
    void publish(const std::string& id, Channels& channels) const override {
        for (int n = 0; n < kKeys; ++n) channels[id + ".btn_" + std::to_string(n + 1)] = {ChannelKind::Button, down_[n] ? 1.0f : 0.0f};
    }
    Pose part(const std::string&) const override { return {}; }
    std::optional<Screen> screen() const override { return screen_; }
    void decorate(Decoration& d) const override {
        const Vec3 body{0.055f, 0.06f, 0.07f}, dark{0.01f, 0.012f, 0.014f};
        if (!open_) {
            d.blocks.push_back({{0, kGlass / 2, 0}, {kScreenX + 0.002f, kGlass / 2, kScreenZ + 0.002f}, dark});
            d.blocks.push_back({{0, 0.0015f, 0}, {kHalfX - 0.004f, 0.0015f, kHalfZ - 0.004f}, dark});  // closes the corners
        }
        // The frame, of four bars.
        const float x = (kHalfX + kScreenX) / 2, z = (kHalfZ + kScreenZ) / 2, wide = (kHalfX - kScreenX) / 2, deep = (kHalfZ - kScreenZ) / 2;
        for (const float side : {-1.0f, 1.0f}) {
            d.blocks.push_back({{0, kTop / 2, side * z}, {kHalfX, kTop / 2, deep}, body});
            d.blocks.push_back({{side * x, kTop / 2, 0}, {wide, kTop / 2, kScreenZ}, body});
        }
        for (int n = 0; n < kKeys; ++n) {
            const float up = kTop + (down_[n] ? kKeyUp - kKeyIn : kKeyUp);
            const Vec3 at = key(n);
            d.blocks.push_back({{at.x, up / 2, at.z}, {0.0085f, up / 2, 0.0075f}, {0.12f, 0.125f, 0.135f}, n, down_[n] > 0});
            // A line on the key that points at its name.
            d.blocks.push_back({{at.x, up + 0.0002f, at.z}, across(n) ? Vec3{0.0006f, 0.0003f, 0.0035f} : Vec3{0.0035f, 0.0003f, 0.0006f}, {0.75f, 0.75f, 0.75f}});
            if (names_[n].empty()) continue;
            const float fit = across(n) ? kPitchX * 0.92f : kNameX * 0.92f;
            const float side = n < 2 * kSide && n >= kSide ? 1.0f : -1.0f, end = n < kSide ? -1.0f : 1.0f;
            const Vec3 name = across(n) ? Vec3{at.x, kGlass + 0.0006f, end * (kScreenZ - kNameZ / 2)} : Vec3{side * (kScreenX - kNameX / 2), kGlass + 0.0006f, at.z};
            const bool over = !screen_.source.empty();  // on the picture, which a plate keeps from under the letters
            if (over || down_[n]) d.blocks.push_back({name + Vec3{0, over ? 0.0003f : -0.0004f, 0}, {fit / 2, 0.0003f, kLetter * 0.75f}, dark, -1, down_[n] > 0});
            d.labels.push_back({names_[n], over ? name + Vec3{0, 0.0007f, 0} : name, kLetter, fit, down_[n] > 0});
        }
        if (!title_.empty() && !open_) d.labels.push_back({title_, {screen_.center.x, kGlass + 0.0002f, screen_.center.z}, 0.016f, screen_.half_x * 1.7f});
    }

private:
    static bool across(int n) { return n / kSide % 2 == 0; }  // in the far or the near row
    static Vec3 key(int n) {
        const float along = static_cast<float>(n % kSide - kSide / 2), x = (kHalfX + kScreenX) / 2, z = (kHalfZ + kScreenZ) / 2;
        switch (n / kSide) {
            case 0: return {along * kPitchX, 0, -z};
            case 1: return {x, 0, along * kPitchZ};
            case 2: return {-along * kPitchX, 0, z};
            default: return {-x, 0, -along * kPitchZ};
        }
    }

    std::vector<std::string> names_;
    std::string title_;
    bool open_ = false;  // nothing in the middle
    Screen screen_;
    std::vector<Pad> pads_;
    std::array<int, kKeys> down_{};  // by how many hands
};

}  // namespace

Behavior mfd_behavior() {
    return {.name = "mfd", .make = make<Mfd>, .place = with_angles({-0.2f, -0.3f, -0.5f}, {10, 50, 0}), .label = "MFD",
            .channels = {{"btn_", "Key {}"}},
            .settings = {{"middle", "Without a window", 0, 0, 0, {{"dark", "dark"}, {"see-through", "open"}}},
                         {"part", "Part of the window", 0, 0, 0, {{"all", "all"}, {"left half", "left"}, {"right half", "right"}}},
                         {"picture", "The window fills", 0, 0, 0, {{"the display, edges cut off", "fill"}, {"in full, with bars", "whole"}}},
                         {"fps", "Pictures a second", 0, 0, 0, {{"5", 5}, {"15", 15}, {"30", 30}}}},
            .more = {"marks", "window"},
            .marks = [](const nlohmann::json&) { return kKeys; },
            .reference = "- `marks` — names of the keys, clockwise from the far left corner, five to a side; `\"\"` for none: `[\"NAV\", \"MAP\", \"\", \"TGT\"]`\n"
                         "- `window` — what is shown in the middle, as for `window_panel`; `\"\"`: only `label` and the names\n"};
}

}  // namespace anycockpit

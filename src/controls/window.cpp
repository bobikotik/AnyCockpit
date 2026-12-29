// Shows a window of the desktop, or a whole screen. Only to look at: nothing goes to the window, so the game keeps the keyboard.
#include "controls/behaviors.h"
#include "controls/size.h"
#include "core/board.h"
#include "core/language.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace anycockpit {

namespace {

constexpr float kThickness = 0.004f, kBorder = Board::kFrame, kBarGap = 0.022f;

class WindowPanel final : public IControl {
public:
    explicit WindowPanel(const nlohmann::json& p) {
        const float width = width_ = p.value("width", 0.5f);
        if (!(width >= kNarrowest && width <= kWidest)) throw std::runtime_error("width must be 0.2..1.6");
        static const std::map<std::string, float> shapes{{"16:9", 16.0f / 9}, {"21:9", 21.0f / 9}, {"4:3", 4.0f / 3}, {"1:1", 1.0f}, {"9:16", 9.0f / 16}};
        const std::string wanted = p.value("shape", "auto");
        auto_ = wanted == "auto";
        const auto shape = shapes.find(auto_ ? "16:9" : wanted);  // until there is a picture
        if (shape == shapes.end()) throw std::runtime_error("shape must be \"auto\", \"16:9\", \"21:9\", \"4:3\", \"1:1\" or \"9:16\"");
        screen_ = {p.value("window", ""), p.value("fps", 15.0f), {0, kThickness + 0.001f, 0}, width / 2, width / 2 / shape->second};
        if (!(screen_.fps >= 1 && screen_.fps <= 60)) throw std::runtime_error("fps must be 1..60");
    }
    float radius() const override { return std::hypot(screen_.half_x + kBorder, screen_.half_z + kBarGap + 0.01f); }
    void publish(const std::string&, Channels&) const override {}
    Pose part(const std::string&) const override { return {}; }
    std::optional<Screen> screen() const override { return screen_; }
    void fit(float aspect) override {
        if (!auto_ || !(aspect > 0)) return;
        const float half = width_ / 2;  // of the longer side: a tall window must not become a tower
        aspect = std::clamp(aspect, 0.2f, 5.0f);
        screen_.half_x = std::min(half, half * aspect), screen_.half_z = std::min(half, half / aspect);
    }
    GripPoint carry_bar() const override { return {{0, kThickness, (screen_.half_z + kBarGap) * (joined_ ? -1.0f : 1.0f)}, 0.03f}; }
    void join(std::optional<float> angle, Edge own) override { joined_ = angle && own == Edge::Near; }  // it stands on the edge that has the bar
    void decorate(Decoration& d) const override {
        d.blocks.push_back({{0, kThickness / 2, 0}, {screen_.half_x + kBorder, kThickness / 2, screen_.half_z + kBorder}, {0.05f, 0.05f, 0.055f}});
        d.blocks.push_back({carry_bar().center, {std::min(0.07f, screen_.half_x * 0.6f), 0.004f, 0.005f}, {0.5f, 0.5f, 0.5f}});
        // Seen until the first picture has come.
        d.labels.push_back({screen_.source.empty() ? tr("Choose a window in the menu") : screen_name(screen_.source), {0, kThickness + 0.0005f, 0}, 0.02f, screen_.half_x * 1.7f});
    }

private:
    Screen screen_;
    float width_ = 0;
    bool auto_ = false, joined_ = false;
};

}  // namespace

Shown fitted(const Screen& s, float aspect) {
    std::array<float, 4> r{s.part == Screen::Part::Right ? 0.5f : 0.0f, 0, s.part == Screen::Part::All ? 1.0f : 0.5f, 1};
    aspect *= r[2];
    if (!s.fill) {
        const float half_x = std::min(s.half_x, s.half_z * aspect);
        return {half_x, half_x / aspect, r};
    }
    const float wanted = s.half_x / s.half_z, wide = std::min(1.0f, wanted / aspect), high = std::min(1.0f, aspect / wanted);
    return {s.half_x, s.half_z, {r[0] + r[2] * (1 - wide) / 2, (1 - high) / 2, r[2] * wide, high}};
}

std::string screen_name(const std::string& source) {
    if (source.starts_with("screen:")) return tr("Screen {}", source.substr(7));
    return source.ends_with(".exe") ? source.substr(0, source.size() - 4) : source;
}

Behavior window_behavior() {
    return {.name = "window", .make = make<WindowPanel>, .place = with_angles({-0.5f, -0.12f, -0.5f}, {40, 65, 0}),
            .settings = {{"width", "Width, m", kNarrowest, kWidest, 0.05f},
                         {"shape", "Shape", 0, 0, 0, {{"Auto", "auto"}, {"16:9", "16:9"}, {"21:9", "21:9"}, {"4:3", "4:3"}, {"1:1", "1:1"}, {"9:16", "9:16"}}},
                         {"fps", "Pictures a second", 0, 0, 0, {{"5", 5}, {"15", 15}, {"30", 30}}}},
            .more = {"window"}, .on_panels = false,
            .reference = "- `window` — what is shown: the program that the window belongs to, `\"Discord.exe\"`, or a whole screen, `\"screen:1\"`. The shape `auto` is that of the window, and `width` its longer side; another one leaves dark bars.\n"};
}

}  // namespace anycockpit

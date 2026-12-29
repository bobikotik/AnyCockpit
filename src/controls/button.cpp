// Push button: channel "press". Latching buttons stay pressed until pushed again.
#include "controls/held.h"

#include <algorithm>

namespace anycockpit {

namespace {

class Button final : public IControl {
public:
    explicit Button(const nlohmann::json& p)
        : node_(p.value("moving_node", "cap")), travel_(p.value("travel", 0.005f)), color_(vec3(p.at("color"))),
          latching_(p.value("latching", false)), label_(label_from_json(p)) {
        pads_.push_back(pad_from_json(p.at("pad")));
    }
    const std::vector<Pad>& pads() const override { return pads_; }
    void press(int) override {
        down_ = true;
        on_ = latching_ ? !on_ : true;
    }
    void unpress(int) override {
        down_ = false;
        if (!latching_) on_ = false;
    }
    void sink(int, float metres) override { sink_ = metres; }
    void publish(const std::string& id, Channels& channels) const override {
        channels[id + ".press"] = as_button(on_);
    }
    Pose part(const std::string& node) const override {
        return node == node_ ? translation({0, down_ ? -std::clamp(sink_, travel_ * 0.4f, travel_) : on_ ? -travel_ / 2 : 0, 0}) : Pose{};
    }
    std::optional<Vec3> tint(const std::string& node) const override {
        if (node != node_) return std::nullopt;
        return on_ ? glowing(color_) : color_;
    }
    void decorate(Decoration& d) const override { d.labels.push_back(label_); }

private:
    std::string node_;
    float travel_, sink_ = 0;
    Vec3 color_;
    bool latching_, down_ = false, on_ = false;
    Label label_;
    std::vector<Pad> pads_;
};

}  // namespace

Behavior button_behavior() {
    return {.name = "button", .make = make<Button>, .section = Section::Buttons,
            .channels = {{"press", "Press"}},
            .settings = {explained(yes_no("latching", "Stays down", false), "Pressed once it stays on, pressed again it goes off"),
                         color_setting()},
            .stands = [](const std::string&, const nlohmann::json& params) { return params.value("latching", false); }};
}

}  // namespace anycockpit

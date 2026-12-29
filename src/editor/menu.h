// The menu as a control: flat buttons on a sheet. Pages are filled in by the editor.
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "controls/control.h"

namespace anycockpit {

class Menu final : public IControl {
public:
    static constexpr float kWidth = 0.26f, kRow = 0.0235f, kRadius = 0.185f;
    static constexpr int kRows = 10;
    static constexpr float kHeight = kRow * kRows + 0.012f;

    // The bar below the sheet, by which it is carried.
    static constexpr float kCarryHalf = 0.05f, kCarryOut = 0.013f;
    static constexpr Vec3 kCarry{0, -0.002f, kHeight / 2 + kCarryOut};
    void light_bar(bool on) { bar_lit_ = on; }

    using Action = std::function<void()>;

    void clear();
    // Columns run from 0 to 12. A button without an action is shown but cannot be pressed.
    void button(int row, float from, float to, const std::string& text, Action action, bool active = false,
                std::optional<Vec3> color = std::nullopt);
    // For a list of `total` lines of which `rows` fit on the page: returns the first one to show. If they do not all fit, there
    // is a bar at the right, from column kBar on; it is dragged, and the thumbstick moves the list as well.
    static constexpr float kBar = 11.1f;
    int scrollbar(int row, int rows, int total, float height = 1);  // each line is that many rows high
    int top() const { return top_; }
    void scroll_to(int line) { top_ = line; }
    void text(int row, float from, float to, const std::string& text);
    // What this part of a row is for: said while a finger or a ray is on it.
    void hint(int row, float from, float to, const std::string& text) { hint(static_cast<float>(row), 1, from, to, text); }
    void hint(float row, float rows, float from, float to, const std::string& text);
    std::string hint_at(Vec3 at) const;  // in the space of the menu; "": nothing to say
    // A control to choose: small as it is, with its name below. `row` and `rows` may be fractions.
    struct Tile { std::string type, name, more; };  // `more`: a second line, what sets it apart
    void tile(float row, float rows, float from, float to, const Tile& tile, Action action, bool active = false);
    void button_with(int row, float from, float to, const std::string& type, const std::string& text, Action action, bool active);  // the control to the left of the text
    // A line through y(x), both 0..1, in a square whose top is at `row`; a bright spot on it at `x` if that is not 0.
    void graph(int row, float from, float to, const std::function<float(float)>& y, float x);
    Action take_pressed() { return std::exchange(pressed_, nullptr); }
    bool has(const std::string& text) const;  // for tests
    int pad_of(const std::string& text) const;

    const std::vector<Pad>& pads() const override { return pads_; }
    void press(int pad) override;
    void drag(int pad, Vec3 at) override;
    void scroll(int hand, float stick_y, float dt) override;
    Haptic take_haptic(int hand) override { return std::exchange(felt_[hand], {}); }
    void publish(const std::string&, Channels&) const override {}
    Pose part(const std::string&) const override { return {}; }
    void decorate(Decoration& d) const override { d = shown_; }

private:
    std::vector<Pad> pads_;  // the last one is the sheet: it stops the ray from reaching what is behind
    std::vector<Action> actions_;
    std::vector<std::string> names_;
    std::vector<std::pair<Pad, std::string>> hints_;
    Decoration shown_;
    Action pressed_;
    int top_ = 0, lines_ = 0, visible_ = 0;  // of the list
    bool bar_lit_ = false;
    int bar_ = -1;                           // pad
    float push_[2] = {};                     // of the thumbsticks: lines still to go
    Haptic felt_[2];
};

// The button on the left wrist that opens the menu.
class WristButton final : public IControl {
public:
    static constexpr float kRadius = 0.04f;

    WristButton();
    bool take_pressed() { return std::exchange(pressed_, false); }

    const std::vector<Pad>& pads() const override { return pads_; }
    void press(int) override { pressed_ = true; }
    void publish(const std::string&, Channels&) const override {}
    Pose part(const std::string&) const override { return {}; }
    void decorate(Decoration& d) const override;

private:
    std::vector<Pad> pads_;
    bool pressed_ = false;
};

}  // namespace anycockpit

// One frame from the hands to the outputs: the cockpit, its editor, what is felt and what the game gets.
// Knows neither VR nor Windows, so that all of it can be tested.
#pragma once

#include <array>
#include <memory>
#include <vector>

#include "editor/editor.h"
#include "interact/cockpit.h"
#include "outputs/output.h"

namespace anycockpit {

using Outputs = std::vector<std::unique_ptr<IOutput>>;

struct PilotInput {
    std::array<HandFrame, 2> hands;
    Pose head;
    std::vector<RealDevice> devices;  // the real joysticks
    bool carrier_valid = false;
    Pose carrier;  // the model of the left hand, which carries the button of the menu
};

struct PilotOutput {
    std::array<Haptic, 2> events;     // as they are, for the sound
    std::array<Haptic, 2> vibration;  // to start now, as strong as the profile wants it; strength 0: nothing
    std::array<bool, 2> hide{};       // this controller from the game
    bool recentred = false;
};

class Pilot {
public:
    // `menu`: always shows this page and this part of it, for pictures; -1: the menu opens and closes as usual.
    Pilot(Cockpit& cockpit, Editor& editor, int menu = -1, int section = 1);

    void seat(const Pose& head);  // for the first time
    bool seated() const { return seated_; }
    void recentre() { recentre_ = true; }  // with the next frame

    PilotOutput frame(const PilotInput& in, float dt, const Outputs& outputs);  // only when seated
    void release(const Outputs& outputs);  // everything, at the end

private:
    Taps taps_;
    bool both_sticks_held(const std::array<HandFrame, 2>& hands, float dt);  // true once, after a second

    Cockpit& cockpit_;
    Editor& editor_;
    const int menu_, section_;
    int bindings_version_;
    bool seated_ = false, recentre_ = false, clicks_done_ = false;
    float clicks_held_ = 0;
    std::array<HapticPlayer, 2> players_;
};

}  // namespace anycockpit

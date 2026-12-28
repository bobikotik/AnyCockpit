#include "session/pilot.h"

#include <algorithm>
#include <utility>

namespace anycockpit {

namespace {
constexpr float kHoldToRecentre = 1;  // seconds
constexpr Haptic kRecentred{0.1f, 160, 0.7f};
}

Pilot::Pilot(Cockpit& cockpit, Editor& editor, int menu, int section) : cockpit_(cockpit), editor_(editor), menu_(menu), section_(section), bindings_version_(editor.bindings_version()) {}

void Pilot::seat(const Pose& head) {
    cockpit_.seat(head);
    seated_ = true;
}

// Clicking both thumbsticks with nothing in the hands.
bool Pilot::both_sticks_held(const std::array<HandFrame, 2>& hands, float dt) {
    bool both = true;
    for (int i = 0; i < 2; ++i) both = both && hands[i].valid && hands[i].state.stick_click && cockpit_.held_by(i) < 0;
    clicks_held_ = both ? clicks_held_ + dt : 0;
    return !std::exchange(clicks_done_, clicks_held_ >= kHoldToRecentre) && clicks_done_;
}

PilotOutput Pilot::frame(const PilotInput& in, float dt, const Outputs& outputs) {
    PilotOutput out;
    const bool by_hand = both_sticks_held(in.hands, dt);
    if (std::exchange(recentre_, false) || by_hand) {
        cockpit_.seat(in.head);
        out.recentred = true;
    }

    cockpit_.set_devices(in.devices);
    cockpit_.update(in.hands, dt);
    if (menu_ >= 0) editor_.pin(translation({0, 1.45f, 0.35f}) * rotation({1, 0, 0}, -40) * translation({0, 0, -0.32f}) * rotation({1, 0, 0}, 90));
    editor_.update(in.head, in.carrier_valid, in.carrier, dt);
    if (menu_ >= 0) editor_.show(menu_, section_);
    if (editor_.take_recentre()) recentre_ = true;

    if (editor_.bindings_version() != bindings_version_) {
        // What was pressed through an old binding would stay down.
        bindings_version_ = editor_.bindings_version();
        for (const auto& output : outputs) output->release_all();
        taps_.reset();
    }
    Rumble game;
    for (const auto& output : outputs) {
        const Rumble r = output->rumble();
        game = {std::max(game.heavy, r.heavy), std::max(game.light, r.light)};
    }
    for (int i = 0; i < 2; ++i) {
        out.events[i] = cockpit_.take_haptic(i);
        Haptic own = out.events[i];
        own.strength *= editor_.profile().haptics;
        // Only through a control: an empty hand holds no gamepad.
        Haptic& v = out.vibration[i] = players_[i].next(own, dt, cockpit_.held_by(i) >= 0 ? feel_of(game, editor_.profile().game_vibration) : Haptic{});
        v.strength = std::min(v.strength, 1.0f);
        if (by_hand && v.strength < kRecentred.strength) v = kRecentred;
        out.hide[i] = cockpit_.hidden_from_game(i);
    }
    OutputState state = route(editor_.bindings(), editor_.channels());
    taps_.hold(state, dt);
    for (const auto& output : outputs)
        if (const auto it = state.find(output->scheme()); it != state.end()) output->apply(it->second);
    return out;
}

void Pilot::release(const Outputs& outputs) {
    cockpit_.release_all();
    for (const auto& output : outputs) output->release_all();
}

}  // namespace anycockpit

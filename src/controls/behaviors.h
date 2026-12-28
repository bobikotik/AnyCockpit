// The built-in behaviours, for factory.cpp.
#pragma once

#include <stdexcept>
#include <utility>

#include "controls/control.h"

namespace anycockpit {

Behavior stick_behavior();
Behavior lever_behavior();
Behavior twin_lever_behavior();  // two of them under one hand
Behavior collective_behavior();  // a lever that rises about an axis
Behavior mode_lever_behavior();
Behavior wheel_behavior();
Behavior handlebar_behavior();
Behavior yoke_behavior();
Behavior shifter_behavior();
Behavior handbrake_behavior();
Behavior button_behavior();
Behavior switch_behavior();
Behavior gear_lever_behavior();  // a switch for the whole hand
Behavior pull_behavior();
Behavior rotary_behavior();
Behavior slider_behavior();
Behavior keyboard_behavior();
Behavior grid_behavior();
Behavior window_behavior();
Behavior mfd_behavior();  // a window with keys around it
Behavior swinging_behavior();  // for the mood: sways with the cockpit
Behavior loose_behavior();     // for the mood: is taken in the hand and goes back to its holder

template <typename T> std::unique_ptr<IControl> make(const nlohmann::json& params) { return std::make_unique<T>(params); }

}  // namespace anycockpit

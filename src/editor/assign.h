// Which outputs a profile uses, and giving free ones to new controls.
#pragma once

#include <string>
#include <vector>

#include "core/channels.h"
#include "core/config.h"

namespace anycockpit {

extern const std::vector<std::string> kVJoyAxes, kXboxAxes, kXboxButtons, kKeyNames;

std::string user_of(const Profile& profile, const std::string& target);  // the channel bound to it, or ""
std::string free_button(const Profile& profile, int device);  // "vjoy:1:button:24", or "" if all are taken

// Binds the channels of a new control to free vJoy axes and buttons. Axes of one control stay on one device if possible.
// A profile for a gamepad gets nothing: a game that wants a gamepad would not see a joystick. Returns false then.
bool bind_free(Profile& profile, const Channels& channels);

std::string unique_id(const Profile& profile, const std::string& type);  // "stick_basic" -> "stick", "stick2"...

// Belongs to a mode of the control that is not the one set in `params`: those of control.json with the ones of the profile over them.
bool is_unused(const std::string& channel, const nlohmann::json& params);

// For people, in the language of the interface.
std::string channel_name(const std::string& channel);  // "stick.x" -> "Roll"
int channel_rank(const std::string& channel);           // the usual order for lists
std::string target_name(const std::string& target);    // "vjoy:1:axis:X" -> "vJoy 1 axis X"

}  // namespace anycockpit

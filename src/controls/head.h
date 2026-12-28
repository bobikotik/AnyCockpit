// The upper part of the player's controller, with its buttons: the same for everything that is held. Which one it is, SteamVR says.
// One is a folder in assets/heads with head.json and model.glb, so one more needs no code.
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "controls/control.h"

namespace anycockpit {

struct Head {
    std::string id, name;
    std::vector<std::string> controllers;  // what SteamVR calls them: Prop_ControllerType_String
    std::filesystem::path model;           // nodes handle, rest, trigger, lower, upper, ministick with "_left" and "_right"
    HeadShape shape;
    std::optional<Pose> palm;  // on this controller, where SteamVR's own "handgrip" is not in the middle of the hand
};

constexpr const char* kDefaultHead = "quest";

Head parse_head(const std::string& id, const std::string& text);  // throws std::runtime_error
// The default first. Folders that cannot be used are left out and named in `problems`.
std::vector<Head> load_heads(const std::filesystem::path& folder, std::vector<std::string>& problems);
// By the name of the controller or the id of the head; for a controller that nobody knows the first one.
size_t head_for(const std::vector<Head>& heads, const std::string& controller);

}  // namespace anycockpit

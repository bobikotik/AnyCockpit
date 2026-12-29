// What the controls of a profile and their channels are called for the player, in the menu and in the window.
#pragma once

#include <string>
#include <vector>

#include "core/grid.h"

namespace anycockpit {

struct Names {
    const Profile& profile;
    const ControlTypes& types;

    std::string control(const Placement& p) const;
    std::string channel(const std::string& channel) const;  // like channel_name(), with the player's names of marks
    std::string stand(const std::string& channel) const;    // of a condition: "TARGET: CARGO"
    std::string targets(const std::string& channel, const std::vector<Binding>& bindings, const std::string* when = nullptr) const;  // under this condition, or all in short
    const Placement* owner(const std::string& channel) const;  // the control it is of
};

}  // namespace anycockpit

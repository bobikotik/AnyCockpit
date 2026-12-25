// What the menu does to the controls and bindings of a profile.
#pragma once

#include <string>
#include <vector>

#include "core/grid.h"
#include "interact/cockpit.h"

namespace anycockpit {

int free_cells(const Profile& profile, const std::string& panel, const ControlTypes& types);
bool has_room(const Profile& profile, const std::string& panel, const ControlType& type, const ControlTypes& types);

// Adds a control as the last one, bound to free outputs, somewhere in sight or into a cell of the panel.
// Returns false if the player has to bind it.
bool add_control(Profile& profile, const std::string& type, const std::string& panel, const ControlTypes& types);
// Beside the original or into the next cell; a panel with everything on it. The copy is the first of the new controls.
void copy_control(Profile& profile, int which, const Cockpit& cockpit);
// Other looks of the same thing, itself included: they take the same room and stand in the same place, so one can be put
// for another and keeps its bindings and settings. One entry: there are no others.
std::vector<std::string> models_of(const std::string& type, const ControlTypes& types);
void remove_control(Profile& profile, int which);  // with its bindings and those of others that depend on it
int dependents(const Profile& profile, const std::string& id);  // bindings of other controls that depend on this one
// Instead of what the channel had under the same condition; "": none.
void set_target(Profile& profile, const std::string& channel, const std::string& when, const std::string& target);

}  // namespace anycockpit

// What the menu does to the controls and bindings of a profile.
#pragma once

#include <set>
#include <string>
#include <vector>

#include "core/board.h"
#include "core/grid.h"
#include "interact/cockpit.h"

namespace anycockpit {

int free_cells(const Profile& profile, const std::string& panel, const ControlTypes& types);
bool has_room(const Profile& profile, const std::string& panel, const ControlType& type, const ControlTypes& types);

// Adds a control as the last one, bound to free outputs, somewhere in sight, into a cell of the panel or, without cells, anywhere on it. A new panel is joined to the edge.
// Returns false if the player has to bind it.
bool add_control(Profile& profile, const std::string& type, const std::string& panel, const ControlTypes& types);
// Beside the original or into the next cell; a panel with everything on it. The copy is the first of the new controls.
void copy_control(Profile& profile, int which, const Cockpit& cockpit);
// Everything on its own that stands over this free panel or just under it now stands on it. Returns how many.
int gather(Profile& profile, int panel, const ControlTypes& types);
// The type that stands for its family in the menu "Add a control".
const std::string& family_of(const std::string& type, const ControlTypes& types);
// What can be put for this one, itself included: its family, and models of the same kind and size. One entry: there are no others.
std::vector<std::string> models_of(const std::string& type, const ControlTypes& types);
// Keeps the bindings, the settings and, unless a panel gives its place, where the hand takes it. One that
// still stands where it was added goes to the usual place of the new model.
void put_model(Placement& control, const std::string& type, const ControlTypes& types);
// What went with a control, for another one that is put in its place.
struct Removed {
    Placement control;
    std::vector<Binding> bindings;  // its own and those of others that depended on it
    std::set<std::string> shared;   // targets that other controls have too
};
Removed remove_control(Profile& profile, int which);  // with its bindings and those of others that depend on it
// Gives the control the bindings of a removed one of its family, and the settings that they need, instead of its own. `own`: settings
// that the player has already changed on it, they stay. Targets that somebody else has by now are left out.
// Changes nothing and returns false if there is nothing to take over.
bool take_over(Profile& profile, size_t which, const Removed& from, const nlohmann::json& own, const ControlTypes& types);
int dependents(const Profile& profile, const std::string& id);  // bindings of other controls that depend on this one
constexpr size_t kLongestName = 16, kLongestInscription = 24;  // letters
inline size_t longest_name(const Behavior& behavior, int mark) { return mark == 0 && behavior.inscribed ? kLongestInscription : kLongestName; }
void put_name(Placement& control, int mark, const std::string& text);  // mark 0: the control itself, or one of its marks, from 1; "": none
// With what has to follow from it in the rest of the profile.
void put_setting(Profile& profile, int which, const std::string& key, const nlohmann::json& value, const ControlTypes& types);
double stepped(const Setting& setting, float value, float by);  // so many steps farther, within its limits
// What the player can set on it as it is now. `follows`: a real joystick, so that what is about the hand says nothing.
std::vector<Setting> settings_of(const Behavior& behavior, const nlohmann::json& params, bool follows);
// Instead of what the channel had under the same condition; "": none.
void set_target(Profile& profile, const std::string& channel, const std::string& when, const std::string& target);

}  // namespace anycockpit

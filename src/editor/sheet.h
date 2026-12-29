// All that the window shows of the controls of a profile, as plain data: the profile itself belongs to the thread of the engine.
#pragma once

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "controls/control.h"
#include "editor/catalogue.h"
#include "editor/unfold.h"
#include "interact/cockpit.h"

namespace anycockpit {

struct Sheet {
    struct Bound {
        std::string when, when_name;  // "": always
        std::string target, shown;    // and what it is called
        int part = 0;
        bool invert = false;
    };
    struct Line { std::string channel, name; std::vector<Bound> bound; };
    struct Control {
        std::string id, type, behavior;
        std::string name;   // for people
        std::string kind;   // the name of its type
        std::string label;  // its own name, "" if there is none
        nlohmann::json params;  // all of them
        std::vector<std::pair<std::string, std::string>> models;  // that it can have, and their names; empty: no other
        std::vector<Line> lines;  // its channels
        int marks = 0;            // see Behavior::marks
        bool keyboard = false;    // its keys are bound by themselves
        bool follows = false;     // a real joystick
        std::vector<std::pair<Tunable, std::string>> tunables;  // its axes, and their names
        std::string cover;     // its own look: kHologram, the id of a material, or "": as the panel it is on or all the others
        bool on_panel = false;  // in a cell of it
        std::string on;         // the panel it stands on, in a cell or not
        Slot slot;
        Edge edge = Edge::None;  // that it is joined to
        Model model;               // what it is in the catalogue
        std::optional<Grid> grid;  // of a panel
        std::optional<Board> board;
        int needed_by = 0;  // bindings of others that depend on it
        Figure place;
    };
    std::vector<Control> controls;  // a panel before what stands on it
    float width = 0, height = 0;
    std::vector<ModelGroup> catalogue;

    const Control* find(const std::string& id) const;
};
constexpr const char* kHologram = "hologram";
constexpr float kSheetLine = 17;  // height of a line of text on a control

std::shared_ptr<const Sheet> make_sheet(const Profile& profile, const Cockpit& cockpit);

}  // namespace anycockpit

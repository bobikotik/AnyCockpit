// Everything that can be added to a cockpit, by sections, for the menu and for the window.
#pragma once

#include <string>
#include <vector>

#include "controls/control.h"
#include "core/grid.h"

namespace anycockpit {

struct Model {
    std::string type, name, variant;  // for people; `variant` only if its family has several
    Cells cells;
    bool on_panels = false;  // fits into cells
    bool joins = false;      // a panel or a window, see core/board.h
};
struct ModelGroup {
    Section section;
    std::string name;
    std::vector<Model> models;  // those of one family side by side
};
std::vector<ModelGroup> catalogue(const ControlTypes& types);

}  // namespace anycockpit

// Something carried over the flat cockpit with the mouse: where it would go, and putting it there.
#pragma once

#include <optional>
#include <string>

#include "editor/sheet.h"

namespace anycockpit {

struct Drop {
    enum class To { Nowhere, Cell, Surface, Edge, Air } to = To::Nowhere;
    std::string on;   // the panel
    Slot slot;        // of the cell
    std::string swap; // what is in that cell and changes places with it
    Mount mount;      // on the surface or at the edge
    Direction look;   // in the air: seen from the head
    Figure shown;     // the place to light up; without a size there is none
};
// `id`: of a control that is there already, "" for a new one of this model. x, y: on the sheet, of its middle.
Drop drop_at(const Sheet& sheet, const Model& model, const std::string& id, float x, float y);
// Whether there is any other place for it on the sheet: what stands on its own is arranged in the headset.
bool movable(const Sheet& sheet, const Sheet::Control& control);

void put(Profile& profile, const std::string& id, const Drop& drop, const ControlTypes& types);

}  // namespace anycockpit

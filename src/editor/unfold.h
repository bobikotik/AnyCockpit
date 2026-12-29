// The cockpit laid out flat, for the window: what stands round the player goes to the left and right by its direction and up and
// down by its height in the view; joined panels lie side by side as if their joints were straight.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "core/board.h"

namespace anycockpit {

struct Figure {
    std::string id;  // of the control
    float x = 0, y = 0, w = 0, h = 0;  // from the left upper corner of the whole
    bool board = false;  // others stand on it: they come after it
    float right() const { return x + w; }
    float bottom() const { return y + h; }
};
struct Unfolded {
    std::vector<Figure> figures;
    float width = 0, height = 0;
};

constexpr float kUnfoldedMetre = 2000;  // so many units; a cell of a panel is 100 wide
constexpr float kBoardTitle = 26;       // above what is on a panel
struct Size2 { float w = 0, h = 0; };
// `least`: how much room the texts of a control need, by id. What is in a cell of a panel has the size of the cell.
// Nothing covers anything else, except that a panel is under what stands on it.
Unfolded unfold(const Profile& profile, const ControlTypes& types, const std::map<std::string, Size2>& least);

}  // namespace anycockpit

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
    float mid_x = 0, mid_y = 0;    // where the middle of the thing itself is: a panel has a title too, and may be larger here
    float from_x = 0, from_y = 0;  // and where that was before everything was pushed apart: see direction()
    bool turned = false;           // a panel that stands by its left or right edge
    float right() const { return x + w; }
    float bottom() const { return y + h; }
};
struct Unfolded {
    std::vector<Figure> figures;
    float width = 0, height = 0;
};

// Of a place as in Figure::from_x, seen from the head: radians to the right and down.
struct Direction { float side = 0, down = 0; };
Direction direction(float from_x, float from_y);

constexpr float kUnfoldedMetre = 2000;  // so many units; a cell of a panel is 100 wide
constexpr float kBoardTitle = 26;       // above what is on a panel
struct Size2 { float w = 0, h = 0; };
// `least`: how much room the texts of a control need, by id. What is in a cell of a panel has the size of the cell.
// Nothing covers anything else, except that a panel is under what stands on it.
Unfolded unfold(const Profile& profile, const ControlTypes& types, const std::map<std::string, Size2>& least);

}  // namespace anycockpit

// Where the pictures of panel.h have to stand for SteamVR to show them in the right order. Whatever sort order it is told, it
// compares the distance of the flat pictures in every point: that of a table, turned to the eyes, passes in front of what stands
// on its far half and would hide it. So a picture that belongs over others is moved towards the eyes and, if that is less far,
// turned like one of them. What it shows does not change, because it is drawn for the place where it is.
#pragma once

#include <array>
#include <vector>

#include "core/panel.h"

namespace anycockpit {

struct Standing {
    Vec3 center;
    float radius = 0;  // of what is seen in it
    Panel panel;
};
using Eyes = std::array<Vec3, 2>;

// The panel for this sphere, in front of all of `under` where both are seen.
Panel stand_before(Vec3 center, float radius, const std::vector<Standing>& under, Vec3 head, const Eyes& eyes);
// Is it still in front of them, after they or the head have moved?
bool stands_before(const Standing& it, const std::vector<Standing>& under, const Eyes& eyes);
// May it stay as it is, although the head has moved? SteamVR takes a new place at once but a new picture only when the graphics
// card has drawn it. With a busy card the old picture is seen in the new place for a moment, and the control twitches. So a
// place is kept while it is not far from the best one.
bool may_stay(const Standing& it, const std::vector<Standing>& under, Vec3 head, const Eyes& eyes);

}  // namespace anycockpit

// Which picture covers which. SteamVR lays whole pictures over each other, by itself in the order of their distance. That is wrong
// for a large panel: its middle may be nearer to the eyes than what stands on its far half, which then seems to sink into it.
#pragma once

#include <optional>
#include <vector>

#include "core/math.h"

namespace anycockpit {

struct Seen {
    Vec3 center;
    float radius = 0;
    struct Flat {  // a panel: what is on the side of the eyes covers it, what is behind it is covered
        Pose pose;  // its middle, +Y out of it
        float half_x = 0, half_z = 0;
    };
    std::optional<Flat> flat = {};
};
bool overlap(const Seen& a, const Seen& b, Vec3 eye);  // in what the eye sees
// For every one of them its place in the order, 0 is drawn first.
std::vector<int> drawing_order(const std::vector<Seen>& all, Vec3 eye);

}  // namespace anycockpit

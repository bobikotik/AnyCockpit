// The fingers of a hand that holds nothing. The skeleton of SteamVR always closes them round the controller.
#pragma once

#include <vector>

#include "core/math.h"

namespace anycockpit {

// The 31 bones of the SteamVR hand skeleton: a finger begins at its first bone and ends with its tip.
namespace bone {
constexpr int kWrist = 1, kThumb = 2, kIndex = 6, kIndexTip = 10, kLittleTip = 25, kCount = 31;
}

// Opens the fingers of `live` as far as the grip is let go: to those of `rest`, the index finger straight along `aim`.
// All in the space of the hand; `rest` may stand elsewhere, only its shape counts. Without live bones the rest pose is taken.
// The trigger does not move the index finger: what it points at must not run away while the trigger is pulled.
void open_hand(std::vector<Pose>& live, const std::vector<Pose>& rest, Vec3 aim, float grip);

}  // namespace anycockpit

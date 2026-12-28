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

// Something round and long in the hand: a can, the ear of a mug.
struct Rod {
    Vec3 at, along;  // a point of its axis, and the direction from the little finger to the thumb, of length 1
    float radius = 0;
    Vec3 out{};      // from it to the palm, of length 1 and square to `along`
};
// Where the hand has to be, in the space of the rod, for the rod to lie in its palm. `bones`: in the space of the hand.
Pose hand_round(const std::vector<Pose>& bones, bool right, const Rod& rod);
// The open hand with its fingers closed joint by joint until they touch the rod. What the player's own fingers do round the
// controller, which is thinner, does not matter.
std::vector<Pose> clasp(std::vector<Pose> open, const Rod& rod);

// A hand that the headset sees without a controller. Made into what a controller gives: the pose of the palm, the grip and the
// trigger. A fist is the grip. With a free hand the pinch is the trigger; in a fist, where every finger touches the thumb, it is the
// index finger: stretch it, then bend it.
class BareHand {
public:
    struct Input {
        Pose palm;  // in the space of the bones, turned like the "handgrip" of a controller: the fist is closed round its Z axis
        float grip = 0, trigger = 0;
    };
    // All bones of the skeleton; `pinch` of thumb and index finger, 0 to 1.
    Input read(const std::vector<Pose>& bones, bool right, float pinch);

private:
    bool fist_ = false, pinching_ = false, ready_ = false;  // ready_: the index finger has been straight in this fist
};

// How far a finger is bent, all joints together: about 0 degrees stretched, 240 in a fist. `finger`: its first bone.
float bend_of(const std::vector<Pose>& bones, int finger);

}  // namespace anycockpit

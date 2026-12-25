// How controls respond to the hand: axis shaping, grip hysteresis, notches, wrist angles.
// Ported from FoG-hand-control/src/hotas.* (itself a port of NOVR vhotas/core.py).
#pragma once

#include <vector>

#include "core/math.h"

namespace anycockpit {

struct Attitude { float heading = 0, elevation = 0, bank = 0; };  // degrees

// Attitude of the pose's -Z axis: elevation > 0 nose up, heading > 0 turned right, bank > 0 rolled right.
Attitude attitude(const Pose& pose);

// Wrist rotation since the grab, in the hand's own frame, so the stick is centred in any hand position.
Attitude wrist_since_grab(const Pose& at_grab, const Pose& now);

// Rotation since the grab about the control's own axes, as if the hand were clamped to a real stick: twisting round
// the vertical handle is pure heading whatever the angle at which the controller is held. Poses are in control space.
Attitude handle_since_grab(const Pose& at_grab, const Pose& now);

// Deadzone with rescale, then a power curve. The result is within -1..1.
float shape(float value, float deadzone, float exponent);

// How an axis answers to the hand: v = -1..1 in, -1..1 out.
struct Response {
    float deadzone = 0;
    float curve = 1;    // > 1: finer near the centre
    float gain = 1;     // > 1: full output before the stop, < 1: never full
    float out_min = 0;  // the output starts here outside the deadzone, to get over the deadzone of the game itself

    float apply(float v) const;
};

constexpr float kGripOn = 0.65f;
constexpr float kGripOff = 0.35f;
constexpr float kNotchRearm = 2.0f;  // distance from a notch before it can fire again

// Hysteresis on grip pressure. After tracking loss the grip must be released first.
class GripLatch {
public:
    bool update(bool valid, float grip);
    bool held() const { return held_; }

private:
    bool held_ = false;
    bool armed_ = true;
};

// Reports marks crossed by a moving value, once per crossing.
class Notches {
public:
    explicit Notches(std::vector<float> marks);
    void reset(float value);
    std::vector<float> update(float value);

private:
    std::vector<float> marks_;
    std::vector<bool> armed_;
    bool has_last_ = false;
    float last_ = 0;
};

}  // namespace anycockpit

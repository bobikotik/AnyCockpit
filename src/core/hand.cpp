#include "core/hand.h"

#include <algorithm>
#include <cmath>

namespace anycockpit {

namespace {
constexpr float kOpen = 0.15f, kClosed = 0.6f;  // of the grip
constexpr float kMostBend = 60;                 // degrees that the index finger can point away from the hand
constexpr float kThumbShare = 0.6f;             // the thumb partly stays with the buttons it touches

// Without a controller. Degrees of bend_of().
constexpr float kFingersOpen = 80, kFingersClosed = 200;   // the grip from 0 to 1
constexpr float kTriggerStart = 95, kTriggerFull = 175;    // of the index finger in a fist
constexpr float kFist = 0.65f, kNoFist = 0.35f;            // of the grip, as in GripLatch
constexpr float kPinchOn = 0.5f, kPinchOff = 0.3f;
constexpr float kSurelyFist = 0.9f;                        // the other fingers are half bent in a pinch too
constexpr float kToPalm = 0.030f, kToWrist = 0.010f;       // metres from the knuckles to the middle of a handle in the fist
constexpr float kGripToHandgrip = -15.6f;                  // degrees between the axis of the fist and "handgrip" on Quest controllers

Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Vec3 unit(Vec3 a) { return a * (1 / std::max(length(a), 1e-6f)); }

Pose turn_to(Vec3 from, Vec3 to) {  // both of length 1
    const Vec3 axis = cross(from, to);
    const float sine = length(axis);
    return sine < 1e-5f ? Pose{} : rotation(axis * (1 / sine), std::atan2(sine, dot(from, to)) * kDegreesPerRadian);
}

Pose between(const Pose& a, const Pose& b, float t) {
    const auto column = [&](int c) { return Vec3{a.m[0][c], a.m[1][c], a.m[2][c]} * (1 - t) + Vec3{b.m[0][c], b.m[1][c], b.m[2][c]} * t; };
    const Vec3 x = unit(column(0)), z = unit(cross(x, column(1))), y = cross(z, x);
    return {{{x.x, y.x, z.x}, {x.y, y.y, z.y}, {x.z, y.z, z.z}}, a.p * (1 - t) + b.p * t};
}

float ramp(float x, float from, float to) { return std::clamp((x - from) / (to - from), 0.0f, 1.0f); }

// The pose `rest` with its wrist where that of `live` is.
std::vector<Pose> moved_to(const std::vector<Pose>& live, std::vector<Pose> rest) {
    const Pose moved = live[bone::kWrist] * inverse(rest[bone::kWrist]);
    for (Pose& p : rest) p = moved * p;
    return rest;
}

void blend_fingers(std::vector<Pose>& live, const std::vector<Pose>& to, float share) {
    for (int i = bone::kThumb; i < bone::kCount; ++i) live[i] = between(live[i], to[i], i < bone::kIndex ? share * kThumbShare : share);
}
}  // namespace

float bend_of(const std::vector<Pose>& bones, int finger) {
    float sum = 0;
    for (int joint = finger + 1; joint < finger + 4; ++joint) {
        const Vec3 before = unit(bones[joint].p - bones[joint - 1].p), after = unit(bones[joint + 1].p - bones[joint].p);
        sum += std::acos(std::clamp(dot(before, after), -1.0f, 1.0f)) * kDegreesPerRadian;
    }
    return sum;
}

BareHand::Input BareHand::read(const std::vector<Pose>& bones, bool right, float pinch) {
    using namespace bone;
    constexpr int kFinger = 5;  // bones
    if (bones.size() != kCount) return *this = {}, Input{};
    Input in;
    // From the knuckles, which stay where they are when the fingers bend.
    const auto knuckle = [&](int finger) { return bones[kIndex + finger * kFinger + 1].p; };
    const Vec3 middle = (knuckle(1) + knuckle(2)) * 0.5f, forward = unit(middle - bones[kWrist].p);
    const Vec3 z = unit(knuckle(3) - knuckle(0)), x = unit(cross(z, forward)), y = cross(z, x);  // x: right in the palm of a left hand, out of the back of a right one
    const Vec3 centre = middle + x * (right ? -kToPalm : kToPalm) - forward * kToWrist;
    in.palm = Pose{{{x.x, y.x, z.x}, {x.y, y.y, z.y}, {x.z, y.z, z.z}}, centre} * rotation({1, 0, 0}, kGripToHandgrip);

    float bend = 0;
    for (int finger = 1; finger < 4; ++finger) bend += bend_of(bones, kIndex + finger * kFinger) / 3;
    in.grip = ramp(bend, kFingersOpen, kFingersClosed);
    pinching_ = !fist_ && in.grip < kSurelyFist && pinch > (pinching_ ? kPinchOff : kPinchOn);
    if (pinching_) in.grip = 0;
    fist_ = in.grip > (fist_ ? kNoFist : kFist);
    const float pull = ramp(bend_of(bones, kIndex), kTriggerStart, kTriggerFull);
    ready_ = fist_ && (ready_ || pull == 0);
    in.trigger = !fist_ ? pinch : ready_ ? pull : 0;
    return in;
}

void open_hand(std::vector<Pose>& live, const std::vector<Pose>& rest, Vec3 aim, float grip) {
    using namespace bone;
    if (rest.size() != kCount) return;
    if (live.size() != kCount) live = rest;
    const float open = std::clamp((kClosed - grip) / (kClosed - kOpen), 0.0f, 1.0f);
    if (open <= 0) return;

    std::vector<Pose> to = moved_to(live, rest);
    // Joint by joint, so that the finger is straight.
    const Vec3 along = unit(to[kIndexTip].p - to[kIndex + 1].p);
    aim = unit(aim);
    if (dot(along, aim) >= std::cos(kMostBend / kDegreesPerRadian))
        for (int joint = kIndex + 1; joint < kIndexTip; ++joint) {
            const Pose turn = translation(to[joint].p) * turn_to(unit(to[joint + 1].p - to[joint].p), aim) * translation(to[joint].p * -1.0f);
            for (int i = joint; i <= kIndexTip; ++i) to[i] = turn * to[i];
        }
    blend_fingers(live, to, open);
}

void loosen_hand(std::vector<Pose>& live, const std::vector<Pose>& rest, float share) {
    if (rest.size() != bone::kCount) return;
    if (live.size() != bone::kCount) live = rest;
    else blend_fingers(live, moved_to(live, rest), share);
}

}  // namespace anycockpit

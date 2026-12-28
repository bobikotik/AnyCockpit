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

Pose turn_to(Vec3 from, Vec3 to) {  // both of length 1
    const Vec3 axis = cross(from, to);
    const float sine = length(axis);
    return sine < 1e-5f ? Pose{} : rotation(axis * (1 / sine), std::atan2(sine, dot(from, to)) * kDegreesPerRadian);
}

Pose from_axes(Vec3 x, Vec3 y, Vec3 z, Vec3 at) { return {{{x.x, y.x, z.x}, {x.y, y.y, z.y}, {x.z, y.z, z.z}}, at}; }

Pose between(const Pose& a, const Pose& b, float t) {
    const auto column = [&](int c) { return Vec3{a.m[0][c], a.m[1][c], a.m[2][c]} * (1 - t) + Vec3{b.m[0][c], b.m[1][c], b.m[2][c]} * t; };
    const Vec3 x = unit(column(0)), z = unit(cross(x, column(1))), y = cross(z, x);
    return from_axes(x, y, z, a.p * (1 - t) + b.p * t);
}

float ramp(float x, float from, float to) { return std::clamp((x - from) / (to - from), 0.0f, 1.0f); }

// The middle of the closed fist. Z: its axis, towards the little finger; X: right in the palm of a left hand, out of the back of a
// right one. From the knuckles, which stay where they are when the fingers bend.
Pose fist_of(const std::vector<Pose>& bones, bool right) {
    using namespace bone;
    const auto knuckle = [&](int finger) { return bones[kIndex + finger * 5 + 1].p; };
    const Vec3 middle = (knuckle(1) + knuckle(2)) * 0.5f, forward = unit(middle - bones[kWrist].p);
    const Vec3 z = unit(knuckle(3) - knuckle(0)), x = unit(cross(z, forward));
    return from_axes(x, cross(z, x), z, middle + x * (right ? -kToPalm : kToPalm) - forward * kToWrist);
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
    in.palm = fist_of(bones, right) * rotation({1, 0, 0}, kGripToHandgrip);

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

    std::vector<Pose> to(rest.size());
    const Pose moved = live[kWrist] * inverse(rest[kWrist]);
    for (size_t i = 0; i < rest.size(); ++i) to[i] = moved * rest[i];
    // Joint by joint, so that the finger is straight.
    const Vec3 along = unit(to[kIndexTip].p - to[kIndex + 1].p);
    aim = unit(aim);
    if (dot(along, aim) >= std::cos(kMostBend / kDegreesPerRadian))
        for (int joint = kIndex + 1; joint < kIndexTip; ++joint) {
            const Pose turn = translation(to[joint].p) * turn_to(unit(to[joint + 1].p - to[joint].p), aim) * translation(to[joint].p * -1.0f);
            for (int i = joint; i <= kIndexTip; ++i) to[i] = turn * to[i];
        }
    for (int i = kThumb; i < kCount; ++i) live[i] = between(live[i], to[i], i < kIndex ? open * kThumbShare : open);
}

Pose hand_round(const std::vector<Pose>& bones, bool right, const Rod& rod) {
    constexpr float kPalmFlesh = 0.014f;  // from the knuckles to the skin of the palm
    if (bones.size() != bone::kCount) return translation(rod.at);
    const Vec3 z = rod.along * -1.0f, x = right ? rod.out : rod.out * -1.0f;
    return from_axes(x, cross(z, x), z, rod.at + rod.out * (rod.radius + kPalmFlesh - kToPalm)) * inverse(fist_of(bones, right));
}

std::vector<Pose> clasp(std::vector<Pose> hand, const Rod& rod) {
    using namespace bone;
    constexpr float kStep = 3, kMostArch = 60;               // degrees
    constexpr float kFlesh = 0.0085f, kThumbFlesh = 0.010f;  // from the bone to the skin
    constexpr float kFinger[3][2] = {{-25, 80}, {-20, 95}, {-15, 65}}, kThumbs[3][2] = {{-30, 30}, {-20, 40}, {-20, 60}};
    if (hand.size() != kCount) return hand;
    const auto to_rod = [&](Vec3 p) {  // the shortest way to its axis
        const Vec3 way = rod.at - p;
        return way - rod.along * dot(way, rod.along);
    };
    // The index and the middle finger, which the thumb lies on.
    const auto touches_finger = [&](Vec3 p) {
        for (int first = kIndex; first < kIndex + 10; first += 5)
            for (int i = first + 1; i < first + 4; ++i) {
                const Vec3 from = hand[i].p, bone = hand[i + 1].p - from;
                const float share = std::clamp(dot(p - from, bone) / std::max(dot(bone, bone), 1e-9f), 0.0f, 1.0f);
                if (length(from + bone * share - p) < kThumbFlesh + kFlesh) return true;
            }
        return false;
    };
    // Bends joint after joint, each as far as it goes. False: something is in the way even of the straight finger.
    const auto close = [&](int base, bool thumb) {
        const int tip = base + 3;
        const float room = rod.radius + (thumb ? kThumbFlesh : kFlesh);
        const Vec3 hinge = unit(cross(hand[tip].p - hand[base].p, to_rod((hand[base].p + hand[tip].p) * 0.5f)));
        bool clear = true;
        for (int joint = base; joint < tip; ++joint) {
            const float* range = (thumb ? kThumbs : kFinger)[joint - base];
            const Vec3 from = hand[joint].p, bone = hand[joint + 1].p - from;
            const auto free = [&](float degrees) {
                const Vec3 turned = rotation(hinge, degrees).rotate(bone);
                for (const float share : {0.4f, 0.7f, 1.0f})
                    if (const Vec3 at = from + turned * share; length(to_rod(at)) < room || (thumb && touches_finger(at))) return false;
                return true;
            };
            float bend = range[0];
            clear = clear && free(bend);
            while (bend + kStep <= range[1] && free(bend + kStep)) bend += kStep;
            const Pose turn = about(from, rotation(hinge, bend));
            for (int i = joint; i <= tip; ++i) hand[i] = turn * hand[i];
        }
        return clear;
    };
    for (int first = kIndex; first <= kLittleTip; first += 5) close(first + 1, false);  // the first bone of a finger is in the palm
    std::vector<Pose> fist = hand;
    if (close(kThumb, true)) return hand;
    // The closed fingers are in its way: it lies on top of them instead, in an arch, with the tip over the middle joint of the index finger.
    const Vec3 root = fist[kThumb].p, way = fist[kIndex + 2].p + rod.along * (kThumbFlesh + kFlesh) - root, over = unit(cross(rod.along, way));
    const int tip = kThumb + 3;
    const auto turn_from = [&](int joint, const Pose& by) {
        const Pose turn = about(fist[joint].p, by);
        for (int i = joint; i <= tip; ++i) fist[i] = turn * fist[i];
    };
    turn_from(kThumb, turn_to(unit(fist[tip].p - root), unit(way)));
    for (float bent = 0; bent < kMostArch && length(fist[tip].p - root) > length(way); bent += kStep)
        for (int joint = kThumb + 1; joint < tip; ++joint) turn_from(joint, rotation(over, kStep));
    turn_from(kThumb, turn_to(unit(fist[tip].p - root), unit(way)));
    return fist;
}

}  // namespace anycockpit

#include "core/hand.h"

#include <algorithm>
#include <cmath>

namespace anycockpit {

namespace {
constexpr float kOpen = 0.15f, kClosed = 0.6f;  // of the grip
constexpr float kMostBend = 60;                 // degrees that the index finger can point away from the hand
constexpr float kThumbShare = 0.6f;             // the thumb partly stays with the buttons it touches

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
}  // namespace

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

}  // namespace anycockpit

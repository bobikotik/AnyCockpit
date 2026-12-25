#include "render/wristwatch.h"

#include <algorithm>
#include <cmath>

#include "core/gloves.h"

namespace anycockpit {

namespace {

constexpr int kWristBone = 1, kAround = 48;
constexpr float kBehind = 0.014f;                        // the strap, from the wrist towards the elbow
constexpr float kHalfStrap = 0.009f, kStrap = 0.0018f, kSlack = 0.0008f;
constexpr float kHalfX = 0.0185f, kHalfZ = 0.0155f;      // of the case
constexpr float kTurn = 2 * kPi / kAround;

Color paint(Finish finish, Vec3 c) { return {c.x, c.y, c.z, static_cast<float>(finish)}; }

}  // namespace

Wristwatch make_wristwatch(const HandMesh& hand, bool right, bool painted) {
    const std::vector<Pose> bones = hand.rest_bones();
    if (bones.size() <= kWristBone) return {};
    // In the space of the hand: fingers along -Z, the thumb up, the back of the left hand to -X.
    const std::vector<Vertex> skin = hand.pose({});
    float end = -1;
    for (const Vertex& v : skin) end = std::max(end, v.position.z);
    const float z = std::min(bones[kWristBone].p.z + kBehind, end - kHalfStrap);
    std::vector<Vec3> slice;
    Vec3 low{1, 1, 0}, high{-1, -1, 0};
    for (const Vertex& v : skin) {
        if (std::fabs(v.position.z - z) > kHalfStrap + 0.002f) continue;
        slice.push_back(v.position);
        low = {std::min(low.x, v.position.x), std::min(low.y, v.position.y), 0};
        high = {std::max(high.x, v.position.x), std::max(high.y, v.position.y), 0};
    }
    if (slice.empty()) return {};
    const Vec3 middle{(low.x + high.x) / 2, (low.y + high.y) / 2, z};

    // How far the convex outline of the arm reaches in every direction.
    float reach[kAround], radius[kAround];
    for (int k = 0; k < kAround; ++k) {
        const float a = kTurn * static_cast<float>(k);
        reach[k] = 0;
        for (const Vec3& p : slice) reach[k] = std::max(reach[k], (p.x - middle.x) * std::cos(a) + (p.y - middle.y) * std::sin(a));
    }
    for (int k = 0; k < kAround; ++k) {
        radius[k] = 1;
        for (int n = 0; n < kAround; ++n)
            if (const float c = std::cos(kTurn * static_cast<float>(k - n)); c > 0.1f) radius[k] = std::min(radius[k], reach[n] / c);
        radius[k] += kSlack;
    }

    Wristwatch w;
    const Pose to_bone = inverse(bones[kWristBone]);
    const auto quad = [&](const Vec3 (&p)[4], const Vec3 (&n)[4], Color color) {
        const auto first = static_cast<uint32_t>(w.vertices.size());
        for (int i = 0; i < 4; ++i) w.vertices.push_back({to_bone.apply(p[i]), to_bone.rotate(n[i]), 0, 0, {1, 1, 1}, painted ? color : Color{1, 1, 1, 0}});
        for (const uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) w.indices.push_back(first + i);
    };

    const Color strap = paint(Finish::Leather, {0.022f, 0.021f, 0.021f});
    for (int k = 0; k < kAround; ++k) {
        const auto at = [&](int n, float out, float along) {
            const float a = kTurn * static_cast<float>(n), r = radius[n % kAround] + out;
            return middle + Vec3{r * std::cos(a), r * std::sin(a), along};
        };
        const auto facing = [&](int n) { return Vec3{std::cos(kTurn * static_cast<float>(n)), std::sin(kTurn * static_cast<float>(n)), 0}; };
        const Vec3 a = facing(k), b = facing(k + 1);
        quad({at(k, kStrap, -kHalfStrap), at(k + 1, kStrap, -kHalfStrap), at(k + 1, kStrap, kHalfStrap), at(k, kStrap, kHalfStrap)}, {a, b, b, a}, strap);
        for (const float side : {-1.0f, 1.0f}) {
            const Vec3 n{0, 0, side};
            const float s = side * kHalfStrap;
            quad({at(k, -kSlack, s), at(k + 1, -kSlack, s), at(k + 1, kStrap, s), at(k, kStrap, s)}, {n, n, n, n}, strap);
        }
    }

    // On the back of the wrist, to be read with the forearm across the chest: twelve is on the side of the little finger.
    const float out = right ? 1.0f : -1.0f;
    const Vec3 x{0, 0, out}, y{out, 0, 0}, down{0, 1, 0};
    Pose face{{{x.x, y.x, down.x}, {x.y, y.y, down.y}, {x.z, y.z, down.z}}, middle + y * (radius[right ? 0 : kAround / 2] + kStrap)};
    const auto ring = [&](int k, float size, float height) {
        const float a = kTurn * static_cast<float>(k), c = std::cos(a), s = std::sin(a);
        const float round = size / std::pow(std::pow(std::fabs(c), 5.0f) + std::pow(std::fabs(s), 5.0f), 0.2f);
        return face.apply({kHalfX * c * round, height, kHalfZ * s * round});
    };
    struct Level { float size, height; };
    const Level levels[] = {{1, -0.006f}, {1, 0.0038f}, {0.93f, 0.0052f}, {0.90f, 0.0052f}, {0.88f, 0.0048f}};
    const Color metal = paint(Finish::Hard, {0.16f, 0.165f, 0.175f}), light = paint(Finish::Light, {}), glass = paint(Finish::Hard, {0.004f, 0.004f, 0.005f});
    const Color colors[] = {metal, metal, light, glass};
    for (int k = 0; k < kAround; ++k) {
        const auto side = [&](int n) { return Vec3{std::cos(kTurn * static_cast<float>(n)), 0, std::sin(kTurn * static_cast<float>(n))}; };
        for (int l = 0; l < 4; ++l) {
            const float up = l == 0 ? 0.0f : l == 1 ? 1.0f : 8.0f;
            const auto normal = [&](int n) {
                const Vec3 v = side(n) + Vec3{0, up, 0};
                return face.rotate(v * (1 / length(v)));
            };
            const Vec3 a = normal(k), b = normal(k + 1);
            quad({ring(k, levels[l].size, levels[l].height), ring(k + 1, levels[l].size, levels[l].height), ring(k + 1, levels[l + 1].size, levels[l + 1].height),
                  ring(k, levels[l + 1].size, levels[l + 1].height)}, {a, b, b, a}, colors[l]);
        }
        const auto first = static_cast<uint32_t>(w.vertices.size());
        for (const Vec3 p : {ring(k, levels[4].size, levels[4].height), ring(k + 1, levels[4].size, levels[4].height), face.apply({0, levels[4].height, 0})})
            w.vertices.push_back({to_bone.apply(p), to_bone.rotate(y), 0, 0, {1, 1, 1}, painted ? glass : Color{1, 1, 1, 0}});
        w.indices.insert(w.indices.end(), {first, first + 1, first + 2});
    }
    face = face * translation({0, levels[4].height, 0});
    w.face = to_bone * face;
    return w;
}

}  // namespace anycockpit

// A control is shown on a square "window" standing in the world at the control's position and facing the viewer.
// SteamVR keeps the window in place at display time; each eye gets the picture seen through it from that eye.
#pragma once

#include <algorithm>

#include "core/math.h"

namespace anycockpit {

struct Panel {
    Pose pose;       // centre; +X right, +Y up, +Z towards the viewer
    float half = 0;  // half of the side, metres
};

// `radius` encloses everything drawn in the panel. It must not change from frame to frame: SteamVR applies the size and
// the picture separately, so a changing size would make the control jitter.
inline Panel make_panel(Vec3 center, float radius, Vec3 viewer) {
    Vec3 z = viewer - center;
    const float distance = length(z);
    z = distance > 1e-4f ? z * (1 / distance) : Vec3{0, 0, 1};
    Vec3 x{z.z, 0, -z.x};  // up x z
    const float flat = length(x);
    x = flat > 1e-3f ? x * (1 / flat) : Vec3{1, 0, 0};
    const Vec3 y{z.y * x.z - z.z * x.y, z.z * x.x - z.x * x.z, z.x * x.y - z.y * x.x};
    Panel p;
    p.pose = {{{x.x, y.x, z.x}, {x.y, y.y, z.y}, {x.z, y.z, z.z}}, center};
    p.half = radius * 1.3f;  // a sphere seen from 1.6 radii or farther fits
    return p;
}

// Pixels per eye for a panel; `full` is enough for a whole stick on a desk. Small panels cost as much as big ones at the same
// size, and a cockpit has a dozen of them.
// A large one with small letters on it needs more: `fine`.
inline unsigned panel_pixels(float radius, unsigned full, bool fine = false) {
    if (fine && radius > 0.45f) return full * 2;
    return radius > 0.3f ? full * 4 / 3 : radius > 0.1f ? full : radius > 0.07f ? full / 2 : full / 3;
}

// SteamVR keeps a picture in its place, but what stands out of the panel's plane was drawn for the old eye position.
// By what angle, in radians, may it be off now? A sphere of `radius` holds everything.
inline float parallax_error(Vec3 center, float radius, Vec3 eye_then, Vec3 eye_now) {
    const float distance = length(center - eye_now), nearest = std::max(distance - radius, 0.05f);
    return length(eye_now - eye_then) * radius / (std::max(distance, 0.05f) * nearest);
}
constexpr float kPixel = 0.00045f;  // of a Quest 3, radians

// Can any of the sphere be seen? `fov` holds tangents.
inline bool in_view(const Fov& fov, const Pose& eye, Vec3 center, float radius) {
    const Vec3 c = inverse(eye).apply(center);
    const auto outside = [&](float across, float edge) { return across + c.z * edge > radius * std::sqrt(1 + edge * edge); };
    return !outside(c.x, fov.right) && !outside(-c.x, -fov.left) && !outside(c.y, fov.up) && !outside(-c.y, -fov.down);
}

struct PanelView {
    Pose camera;
    Fov fov;
};

// The camera at `eye` whose frustum passes exactly through the panel's edges.
inline PanelView look_through(const Panel& panel, Vec3 eye) {
    const Vec3 e = inverse(panel.pose).apply(eye);
    const float depth = std::max(e.z, 0.05f);
    PanelView v;
    v.camera = panel.pose;
    v.camera.p = eye;
    v.fov = {(-panel.half - e.x) / depth, (panel.half - e.x) / depth, (-panel.half - e.y) / depth, (panel.half - e.y) / depth};
    return v;
}

}  // namespace anycockpit

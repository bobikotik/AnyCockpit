#include <doctest.h>

#include "core/stack.h"

using namespace anycockpit;

namespace {
const Vec3 kHead{0, 0, 0};
const Eyes kEyes{Vec3{-0.032f, 0, 0}, Vec3{0.032f, 0, 0}};

float met(const Panel& p, Vec3 eye, Vec3 at) {  // how far the picture is on the way to a point, 1: just there
    const Vec3 out = p.pose.rotate({0, 0, 1});
    return dot(p.pose.p - eye, out) / dot(at - eye, out);
}
}  // namespace

TEST_CASE("stack: a keyboard on the far half of a table is in front of its picture") {
    const Vec3 desk{0.04f, -0.45f, -0.38f}, keys{0.04f, -0.42f, -0.45f};  // as in the headset where it was lost
    const Panel table = make_panel(desk, 0.40f, kHead), usual = make_panel(keys, 0.17f, kHead);
    CHECK(met(usual, kEyes[0], keys) > met(table, kEyes[0], keys));  // it was behind
    const std::vector<Standing> under{{desk, 0.40f, table}};
    const Panel p = stand_before(keys, 0.17f, under, kHead, kEyes);
    CHECK(stands_before({keys, 0.17f, p}, under, kEyes));
    CHECK(length(p.pose.p) > 0.9f * length(keys));  // not nearer than needed
    CHECK(p.half == usual.half);                    // the size does not change from frame to frame
    for (const Vec3 eye : kEyes)
        for (const float x : {-0.15f, 0.0f, 0.15f}) CHECK(met(p, eye, keys + Vec3{x, 0, 0}) < met(table, eye, keys + Vec3{x, 0, 0}));
}

TEST_CASE("stack: many pictures over each other, seen from several places") {
    const float radius[] = {0.45f, 0.17f, 0.22f, 0.04f, 0.1f, 0.17f, 0.17f};
    const Vec3 center[] = {{0, -0.5f, -0.45f}, {0.05f, -0.47f, -0.6f}, {0.2f, -0.4f, -0.5f}, {-0.1f, -0.48f, -0.62f}, {0, -0.35f, -0.7f}, {0.1f, -0.4f, -0.4f}, {-0.1f, -0.45f, -0.6f}};
    for (const Vec3 head : {Vec3{0, 0, 0}, Vec3{0.15f, -0.1f, -0.2f}, Vec3{-0.2f, 0.1f, 0.1f}}) {
        const Eyes eyes{head - Vec3{0.032f, 0, 0}, head + Vec3{0.032f, 0, 0}};
        std::vector<Standing> all;
        for (size_t n = 0; n < std::size(center); ++n) {
            Standing it{center[n], radius[n], stand_before(center[n], radius[n], all, head, eyes)};
            CHECK(stands_before(it, all, eyes));
            CHECK(length(it.panel.pose.p - head) > 0.6f * length(center[n] - head));
            all.push_back(it);
        }
    }
}

TEST_CASE("stack: what does not overlap stays where it is") {
    const Vec3 a{-0.5f, 0, -0.5f}, b{0.5f, 0, -0.6f};
    const std::vector<Standing> under{{a, 0.1f, make_panel(a, 0.1f, kHead)}};
    CHECK(length(stand_before(b, 0.1f, under, kHead, kEyes).pose.p - b) < 1e-6f);
    CHECK(length(stand_before(b, 0.1f, {}, kHead, kEyes).pose.p - b) < 1e-6f);
}

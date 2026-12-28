#include <doctest.h>

#include <cmath>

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

TEST_CASE("stack: the pictures stay in their places while the pilot sways in the seat") {
    // The panels of a cockpit, some of which overlap.
    const Vec3 center[] = {{-0.395f, -0.38f, -0.705f}, {-0.435f, -0.51f, -0.53f}, {-0.24f, -0.61f, -0.485f}, {0, -0.47f, -0.62f}, {-0.015f, -0.545f, -0.485f},
                           {0.365f, -0.38f, -0.715f}, {0.615f, -0.385f, -0.545f}, {0.505f, -0.55f, -0.455f}, {0.59f, -0.555f, -0.26f}, {0.715f, -0.425f, -0.305f}};
    const float radius[] = {0.13f, 0.08f, 0.22f, 0.1f, 0.13f, 0.15f, 0.13f, 0.08f, 0.14f, 0.13f};
    std::vector<Standing> last;
    int moved = 0, steps = 0;
    for (int step = 0; step < 600; ++step, ++steps) {
        const float t = static_cast<float>(step) / 72;
        const Vec3 head{0.05f * std::sin(t * 1.7f), 0.015f * std::sin(t * 2.9f), 0.04f * std::sin(t * 1.1f)};
        const Eyes eyes{head - Vec3{0.032f, 0, 0}, head + Vec3{0.032f, 0, 0}};
        std::vector<Standing> now;
        for (size_t n = 0; n < std::size(center); ++n) {
            Standing it{center[n], radius[n], {}};
            if (!last.empty()) it.panel = last[n].panel;
            if (last.empty() || !may_stay(it, now, head, eyes)) {
                it.panel = stand_before(center[n], radius[n], now, head, eyes);
                moved += !last.empty();
            }
            CHECK(stands_before(it, now, eyes));
            now.push_back(it);
        }
        last = now;
    }
    MESSAGE("moved " << moved << " times in " << steps << " frames");
    CHECK(moved < 60);  // each would twitch on a busy graphics card; it was 6000
    // Leaning far to the side turns it anew.
    const Vec3 far{0.6f, 0, -0.2f};
    CHECK_FALSE(may_stay(last[0], {}, far, {far, far}));
}

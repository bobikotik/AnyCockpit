#include <doctest.h>

#include "core/panel.h"

using namespace anycockpit;

TEST_CASE("panel faces the viewer with a right-handed upright frame") {
    const Vec3 center{0.3f, 1.0f, -0.6f}, viewer{0, 1.5f, 0};
    const Panel p = make_panel(center, 0.1f, viewer);
    const Vec3 v = inverse(p.pose).apply(viewer);
    CHECK(v.x == doctest::Approx(0).epsilon(1e-4));
    CHECK(v.y == doctest::Approx(0).epsilon(1e-4));
    CHECK(v.z == doctest::Approx(length(viewer - center)));
    const auto& m = p.pose.m;
    const float det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                      m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    CHECK(det == doctest::Approx(1));
    CHECK(m[1][1] > 0);  // upright
}

TEST_CASE("a point on the panel lands on the same texel for any eye position") {
    const Panel p = make_panel({0, 1, -0.6f}, 0.1f, {0, 1.4f, 0});
    const Vec3 point = p.pose.apply({0.05f, -0.03f, 0});
    for (const Vec3 eye : {Vec3{-0.03f, 1.4f, 0}, Vec3{0.03f, 1.4f, 0}, Vec3{0.2f, 1.3f, 0.1f}}) {
        const PanelView v = look_through(p, eye);
        const Vec3 c = inverse(v.camera).apply(point);
        CHECK((c.x / -c.z - v.fov.left) / (v.fov.right - v.fov.left) == doctest::Approx(0.5f + 0.05f / (2 * p.half)));
        CHECK((c.y / -c.z - v.fov.down) / (v.fov.up - v.fov.down) == doctest::Approx(0.5f - 0.03f / (2 * p.half)));
    }
}

TEST_CASE("small panels are drawn smaller but not coarser") {
    const auto density = [](float radius) { return panel_pixels(radius, 1536) / radius; };
    CHECK(panel_pixels(0.22f, 1536) == 1536);
    CHECK(panel_pixels(0.045f, 1536) == 512);
    CHECK(density(0.33f) >= 0.85f * density(0.22f));  // a big one costs more, but not without limit
    for (const float radius : {0.04f, 0.07f, 0.1f, 0.14f, 0.21f}) CHECK(density(radius) >= density(0.22f));
}

TEST_CASE("how wrong an old picture may be") {
    // A point as far out of the panel as the sphere allows, seen from where it was drawn and from the new eye position.
    const Vec3 center{0.1f, 1.0f, -0.5f}, then{0, 1.4f, 0};
    for (const float radius : {0.045f, 0.2f})
        for (const Vec3 step : {Vec3{0.01f, 0, 0}, Vec3{0, 0.004f, 0}, Vec3{0.003f, 0, -0.01f}}) {
            const Panel p = make_panel(center, radius, then);
            const Vec3 now = then + step;
            for (const Vec3 out : {Vec3{0, 0, radius}, Vec3{0, 0, -radius}, Vec3{radius * 0.7f, 0, radius * 0.7f}}) {
                const Vec3 e = inverse(p.pose).apply(then), d = out - e, on_panel = e + d * (-e.z / d.z);  // where the picture has it
                const Vec3 a = p.pose.apply(on_panel) - now, b = p.pose.apply(out) - now;
                const float off = std::acos(std::min(dot(a, b) / (length(a) * length(b)), 1.0f));
                CHECK(off <= parallax_error(center, radius, then, now) * 1.15f + 4e-4f);  // acos is no better than that
            }
        }
    CHECK(parallax_error(center, 0.045f, then, then) == 0);
}

TEST_CASE("what is out of view") {
    const Fov fov{-1.2f, 1, -1, 1};
    const Pose eye = translation({0, 1.5f, 0});
    CHECK(in_view(fov, eye, {0, 1.5f, -1}, 0.05f));
    CHECK_FALSE(in_view(fov, eye, {0, 1.5f, 1}, 0.05f));
    CHECK(in_view(fov, eye, {-1.15f, 1.5f, -1}, 0.05f));
    CHECK_FALSE(in_view(fov, eye, {1.15f, 1.5f, -1}, 0.05f));
    CHECK(in_view(fov, eye, {1.15f, 1.5f, -1}, 0.2f));  // reaches into it
    CHECK_FALSE(in_view(fov, eye, {0, 0.4f, -1}, 0.05f));
    CHECK(in_view(fov, eye * rotation({1, 0, 0}, -40), {0, 0.4f, -1}, 0.05f));
    CHECK(in_view(fov, eye, {0, 1.5f, 0.1f}, 0.2f));  // around the eye
}

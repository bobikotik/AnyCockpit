#include <doctest.h>

#include "core/order.h"

using namespace anycockpit;

namespace {
const Vec3 kEye{0, 0, 0};
Seen panel(const Pose& at, float half_x, float half_z) { return {at.p, std::hypot(half_x, half_z), Seen::Flat{at, half_x, half_z}}; }
bool covers(const Seen& over, const Seen& under) {  // whatever their order in the list
    const auto a = drawing_order({over, under}, kEye), b = drawing_order({under, over}, kEye);
    CHECK((a[0] > a[1]) == (b[1] > b[0]));
    return a[0] > a[1];
}
}  // namespace

TEST_CASE("order: what stands on a large panel covers it, also on its far half") {
    const Seen table = panel(translation({0, -0.5f, -0.4f}), 0.7f, 0.4f);
    for (const float z : {-0.75f, -0.4f, -0.05f})
        for (const float x : {-0.6f, 0.0f, 0.6f}) {
            CHECK(covers({{x, -0.42f, z}, 0.1f}, table));
            CHECK(covers(table, {{x * 0.8f, -0.6f, z}, 0.05f}));  // under it
        }
    CHECK(covers({{0, -0.6f, 0.1f}, 0.1f}, table));  // a hand at the bar of the near edge, lower than the panel
    // A window that stands upright on the far half, and one that lies there.
    CHECK(covers(panel(translation({0, -0.38f, -0.7f}) * rotation({1, 0, 0}, 80), 0.2f, 0.12f), table));
    CHECK(covers(panel(translation({0, -0.498f, -0.7f}), 0.2f, 0.12f), table));
    // A panel that hangs down from its far edge.
    CHECK(covers(table, panel(translation({0, -0.6f, -0.8f}) * rotation({1, 0, 0}, -90), 0.3f, 0.1f)));
}

TEST_CASE("order: the nearer one covers the other, and all of it fits together") {
    const Seen near{{0, 0, -0.3f}, 0.1f}, far{{0.02f, 0, -0.6f}, 0.1f};
    CHECK(covers(near, far));
    const Seen table = panel(translation({0, -0.5f, -0.4f}), 0.7f, 0.4f), stick{{0.1f, -0.4f, -0.7f}, 0.12f}, hand{{0.1f, -0.33f, -0.55f}, 0.12f}, button{{0.1f, -0.49f, -0.78f}, 0.03f};
    const auto place = drawing_order({hand, table, button, stick}, kEye);
    CHECK((place[1] < place[2] && place[2] < place[3] && place[3] < place[0]));
    CHECK(drawing_order({}, kEye).empty());
}

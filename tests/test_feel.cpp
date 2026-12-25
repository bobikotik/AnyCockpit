#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest.h>

#include "core/feel.h"

using namespace anycockpit;
using doctest::Approx;

namespace {
const Vec3 X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1};
}

TEST_CASE("inverse undoes a pose") {
    const Pose p = translation({1, 2, 3}) * rotation(Y, 40) * rotation(X, -25);
    const Vec3 v = (inverse(p) * p).apply({0.3f, -0.2f, 0.7f});
    CHECK(v.x == Approx(0.3f));
    CHECK(v.y == Approx(-0.2f));
    CHECK(v.z == Approx(0.7f));
}

TEST_CASE("attitude signs") {
    CHECK(attitude(rotation(X, 20)).elevation == Approx(20));
    CHECK(attitude(rotation(Y, -30)).heading == Approx(30));
    CHECK(attitude(rotation(Z, -15)).bank == Approx(15));
}

TEST_CASE("stick is centred wherever the hand grabs it") {
    const Pose grab = rotation(Y, -60) * rotation(X, -40) * rotation(Z, -20);
    Attitude a = wrist_since_grab(grab, grab);
    CHECK(std::fabs(a.elevation) < 0.05f);
    CHECK(std::fabs(a.heading) < 0.05f);
    CHECK(std::fabs(a.bank) < 0.05f);
    a = wrist_since_grab(grab, grab * rotation(X, 12.5f));
    CHECK(a.elevation == Approx(12.5f).epsilon(0.01));
    CHECK(std::fabs(a.bank) < 0.05f);
    a = wrist_since_grab(grab, grab * rotation(Z, -25));
    CHECK(a.bank == Approx(25).epsilon(0.01));
}

TEST_CASE("twisting the handle is pure yaw however the controller is tilted") {
    for (const float tilt : {0.0f, 40.0f, 60.0f}) {
        const Pose grab = rotation(Y, 15) * rotation(X, tilt);
        const Attitude old = wrist_since_grab(grab, rotation(Y, -25) * grab);
        MESSAGE("tilt ", tilt, ": wrist axes give yaw ", old.heading, " roll ", old.bank);
        Attitude a = handle_since_grab(grab, rotation(Y, -25) * grab);
        CHECK(a.heading == Approx(25).epsilon(0.01));
        CHECK(std::fabs(a.bank) < 0.05f);
        CHECK(std::fabs(a.elevation) < 0.05f);
        a = handle_since_grab(grab, rotation(X, 10) * rotation(Z, -20) * rotation(Y, -15) * grab);
        CHECK(a.elevation == Approx(10).epsilon(0.01));
        CHECK(a.bank == Approx(20).epsilon(0.01));
        CHECK(a.heading == Approx(15).epsilon(0.01));
    }
}

TEST_CASE("shape: deadzone, saturation, curve") {
    CHECK(shape(0.03f, 0.06f, 1.5f) == 0);
    CHECK(shape(1.0f, 0.06f, 1.5f) == Approx(1));
    CHECK(shape(-2.0f, 0.06f, 1.5f) == Approx(-1));
    CHECK(shape(0.5f, 0.06f, 1.5f) < 0.5f);
}

TEST_CASE("response: past the deadzone of the game, gain, never beyond the end") {
    const Response r{0.1f, 1, 1, 0.2f};
    CHECK(r.apply(0) == 0);
    CHECK(r.apply(0.1f) == 0);
    CHECK(r.apply(0.101f) == Approx(0.2f).epsilon(0.01));
    CHECK(r.apply(-0.101f) == Approx(-0.2f).epsilon(0.01));
    CHECK(r.apply(0.55f) == Approx(0.6f));
    CHECK(r.apply(1) == 1);
    CHECK(r.apply(-1.5f) == -1);
    CHECK(Response{0, 1, 2}.apply(0.5f) == 1);
    CHECK(Response{0, 1, 0.5f}.apply(1) == Approx(0.5f));
    for (const Response any : {Response{0.06f, 1.5f, 1.3f, 0.18f}, Response{0, 0.5f}, Response{0.4f, 3, 0.5f}}) {
        float last = -1.01f;
        for (float v = -1; v <= 1; v += 0.01f) {  // never turns back
            CHECK(any.apply(v) >= last);
            last = any.apply(v);
        }
    }
}

TEST_CASE("grip hysteresis and tracking loss") {
    GripLatch g;
    CHECK_FALSE(g.update(true, 0.5f));
    CHECK(g.update(true, 0.7f));
    CHECK(g.update(true, 0.5f));
    CHECK_FALSE(g.update(true, 0.3f));
    CHECK(g.update(true, 0.9f));
    CHECK_FALSE(g.update(false, 0.9f));
    CHECK_FALSE(g.update(true, 0.9f));  // still squeezed after tracking returned: not a new grab
    g.update(true, 0.0f);
    CHECK(g.update(true, 0.9f));
}

TEST_CASE("notches fire once per crossing") {
    Notches n({0, 50, 100});
    n.reset(40);
    CHECK(n.update(49).empty());
    CHECK(n.update(51) == std::vector<float>{50});
    CHECK(n.update(49.5f).empty());  // jitter on the mark
    CHECK(n.update(60).empty());
    CHECK(n.update(45) == std::vector<float>{50});
    CHECK(n.update(100) == std::vector<float>{100});
}

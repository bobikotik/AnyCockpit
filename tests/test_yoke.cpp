#include <doctest.h>

#include "editor/assign.h"
#include "interact/cockpit.h"

using namespace anycockpit;
using doctest::Approx;
using nlohmann::json;

namespace {

const std::filesystem::path kRoot = ANYCOCKPIT_ROOT;
constexpr float kDt = 1 / 72.0f;

// The yoke alone: 90 degrees to a side, 7 cm to and fro.
struct Plane {
    Profile profile;
    std::unique_ptr<Cockpit> c;
    std::array<HandFrame, 2> hands;

    explicit Plane(const json& params = json::object()) {
        profile.controls = {{"yoke", "yoke_basic", with_angles({0.05f, -0.4f, -0.45f}, {15, 5, 0}), params}};
        c = std::make_unique<Cockpit>(profile, load_control_types(kRoot / "assets/controls"));
        c->seat({});
        for (int n = 0; n < 2; ++n) hands[n].valid = true, put(n, 0, 0);
        step();
    }
    void step(int frames = 1) {
        for (int i = 0; i < frames; ++i) c->update(hands, kDt);
    }
    void put(int hand, float right, float back) {
        hands[hand].state.palm = c->world(c->instances()[0]) * translation({0, 0, back}) * rotation({0, 0, 1}, -right) * translation({hand ? 0.15f : -0.15f, 0, 0});
    }
    void move(float right, float back, bool left_hand = true, bool right_hand = true) {
        const float from_right = right_, from_back = back_;
        for (int i = 1; i <= 30; ++i) {
            const float t = static_cast<float>(i) / 30;
            right_ = from_right + (right - from_right) * t, back_ = from_back + (back - from_back) * t;
            if (left_hand) put(0, right_, back_);
            if (right_hand) put(1, right_, back_);
            step();
        }
    }
    void grip(int hand, float grip) {
        hands[hand].grip = grip;
        step();
    }
    float at(const std::string& channel) { return c->channels().at("yoke." + channel).value; }
    float leaned(int axis) { return c->instances()[0].control->tunables()[axis].deflection; }
    float right_ = 0, back_ = 0;
};

}  // namespace

TEST_CASE("yoke: turning is the roll, pulling the pitch, with both hands") {
    Plane p;
    p.grip(0, 1), p.grip(1, 1);
    REQUIRE(p.c->held_by(0) == 0);
    REQUIRE(p.c->held_by(1) == 0);
    CHECK(p.at("x") == 0);
    CHECK(p.at("y") == 0);
    p.move(45, 0);
    CHECK(p.leaned(0) == Approx(0.5f).epsilon(0.01));
    CHECK(p.at("y") == 0);
    p.move(45, 0.035f);  // towards the pilot
    CHECK(p.leaned(0) == Approx(0.5f).epsilon(0.01));
    CHECK(p.leaned(1) == Approx(0.5f).epsilon(0.01));
    CHECK(p.at("x") > 0.35f);
    CHECK(p.at("y") > 0.35f);
    for (int n = 0; n < 2; ++n) CHECK(length(p.c->shown_palm(n).p - p.hands[n].state.palm.p) < 0.005f);

    p.move(130, -0.12f);  // past both stops, and all the way back
    CHECK(p.at("x") == 1);
    CHECK(p.at("y") == -1);
    p.move(0, 0);
    CHECK(p.at("x") == 0);
    CHECK(p.at("y") == 0);
}

TEST_CASE("yoke: one hand is enough, and letting go does not make it jump") {
    Plane p;
    p.grip(0, 1), p.grip(1, 1);
    p.move(-45, 0.035f);
    p.grip(1, 0);
    CHECK(p.leaned(0) == Approx(-0.5f).epsilon(0.01));
    CHECK(p.leaned(1) == Approx(0.5f).epsilon(0.01));
    p.move(-18, 0.014f, true, false);
    CHECK(p.leaned(0) == Approx(-0.2f).epsilon(0.02));
    CHECK(p.leaned(1) == Approx(0.2f).epsilon(0.02));
    p.grip(0, 0);
    p.step(150);
    CHECK(p.leaned(0) == 0);
    CHECK(p.leaned(1) == 0);

    Plane stays({{"returns", false}});
    stays.grip(1, 1);
    stays.move(0, 0.035f);
    stays.grip(1, 0);
    stays.step(150);
    CHECK(stays.leaned(1) == Approx(0.5f).epsilon(0.01));
}

TEST_CASE("yoke: the triggers are buttons or the rudder") {
    Plane p;
    p.grip(0, 1), p.grip(1, 1);
    p.hands[1].state.trigger = 1;
    p.step();
    CHECK(p.at("right.trigger") == 1);
    CHECK(p.at("left.trigger") == 0);
    CHECK(p.at("rudder") == 0);

    Plane r({{"triggers", "rudder"}});
    r.grip(0, 1), r.grip(1, 1);
    r.hands[1].state.trigger = 0.75f;
    r.step();
    CHECK(r.at("rudder") == Approx(0.75f));
    CHECK(r.at("right.trigger") == 0);
    r.hands[0].state.trigger = 0.25f;
    r.step();
    CHECK(r.at("rudder") == Approx(0.5f));
    r.grip(1, 0);
    CHECK(r.at("rudder") == Approx(-0.25f));

    CHECK(is_unused("yoke.rudder", json{{"behavior", "yoke"}}));
    CHECK(!is_unused("yoke.rudder", json{{"behavior", "yoke"}, {"triggers", "rudder"}}));
    CHECK(is_unused("yoke.left.trigger", json{{"behavior", "yoke"}, {"triggers", "rudder"}}));
    CHECK_THROWS(Plane({{"triggers", "pedals"}}));
}

TEST_CASE("yoke: follows a real one") {
    Plane p({{"follows", {{"x", {{"device", "Yoke"}, {"axis", "X"}}}, {"y", {{"device", "Yoke"}, {"axis", "Y"}}}}}});
    std::vector<RealDevice> all{{"{1}", "Yoke"}};
    all[0].axes = {0.5f, -1};
    p.c->set_devices(all);
    p.step();
    CHECK(p.leaned(0) == Approx(0.5f));
    CHECK(p.leaned(1) == Approx(-1));
    CHECK(p.c->channels().empty());
}

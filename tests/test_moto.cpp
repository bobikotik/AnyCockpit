#include <doctest.h>

#include "editor/assign.h"
#include "interact/cockpit.h"

using namespace anycockpit;
using doctest::Approx;
using nlohmann::json;

namespace {

const std::filesystem::path kRoot = ANYCOCKPIT_ROOT;
constexpr float kDt = 1 / 72.0f;

// The handlebar alone: 70 degrees from stop to stop, 50 of throttle.
struct Moto {
    Profile profile;
    std::unique_ptr<Cockpit> c;
    std::array<HandFrame, 2> hands;

    explicit Moto(const json& params = json::object()) {
        profile.controls = {{"bar", "handlebar_basic", with_angles({0.05f, -0.4f, -0.45f}, {15, 5, 0}), params}};
        c = std::make_unique<Cockpit>(profile, load_control_types(kRoot / "assets/controls"));
        c->seat({});
        for (int n = 0; n < 2; ++n) hands[n].valid = true, put(n, 0);
        step();
    }
    void step(int frames = 1) {
        for (int i = 0; i < frames; ++i) c->update(hands, kDt);
    }
    // The hand holds the bar from above, thumb inwards, with the bar turned by `steer` and the wrist rolled back by `roll`.
    void put(int hand, float steer, float roll = 0) {
        const float side = hand ? 1.0f : -1.0f;
        hands[hand].state.palm = c->world(c->instances()[0]) * rotation({1, 0, 0}, 25) * rotation({0, 1, 0}, -steer) *
                                 translation({0.27f * side, 0.02f, 0.06f}) * rotation({0, 1, 0}, -30 * side) * rotation({1, 0, 0}, roll) *
                                 rotation({0, 1, 0}, 90 * side) * rotation({0, 0, 1}, 20);
    }
    void take(int hand) {
        hands[hand].grip = 0;
        step();
        hands[hand].grip = 1;
        step();
        REQUIRE(c->held_by(hand) == 0);
    }
    void let_go(int hand) {
        hands[hand].grip = 0;
        step();
    }
    float at(const std::string& channel) { return c->channels().at("bar." + channel).value; }
    float turned() { return c->instances()[0].control->tunables()[0].deflection * 35; }
    float rolled() { return c->instances()[0].control->tunables()[1].deflection; }
};

}  // namespace

TEST_CASE("handlebar: turns with both hands or one, straight hands are a straight bar") {
    Moto m;
    m.take(0), m.take(1);
    CHECK(m.at("steer") == 0);
    m.put(0, 20), m.put(1, 20);
    m.step(2);
    CHECK(m.turned() == Approx(20).epsilon(0.01));  // right
    CHECK(m.at("steer") > 0.4f);
    CHECK(m.at("gas") == 0);  // steering does not open the throttle
    for (int n = 0; n < 2; ++n) CHECK(length(m.c->shown_palm(n).p - m.hands[n].state.palm.p) < 0.003f);

    m.put(0, 60), m.put(1, 60);  // past the stop
    m.step(2);
    CHECK(m.at("steer") == 1);
    m.put(0, 0), m.put(1, 0);
    m.step(2);
    CHECK(m.turned() == Approx(0).epsilon(0.01));

    for (int n = 0; n < 2; ++n) m.hands[n].state.palm.p = m.hands[n].state.palm.p + Vec3{0, 0, -0.1f};  // both arms stretched
    m.step(2);
    CHECK(std::fabs(m.turned()) < 4);

    m.put(0, -20), m.put(1, -20);
    m.step(2);
    m.let_go(0);
    CHECK(m.turned() == Approx(-20).epsilon(0.01));  // no jump
    m.put(1, -10);
    m.step(2);
    CHECK(m.turned() == Approx(-10).epsilon(0.01));
    m.let_go(1);
    m.step(100);
    CHECK(m.at("steer") == 0);
}

TEST_CASE("handlebar: rolling the right hand back is the throttle") {
    Moto m;
    m.take(0), m.take(1);
    m.put(1, 0, 25);
    m.step(2);
    CHECK(m.rolled() == Approx(0.5f).epsilon(0.01));
    CHECK(m.at("gas") > 0.4f);
    CHECK(m.at("steer") == 0);
    m.put(0, 25), m.put(1, 25, 25);
    m.step(2);
    CHECK(m.rolled() == Approx(0.5f).epsilon(0.02));
    m.put(0, 0), m.put(1, 0, 80);
    m.step();
    CHECK(m.at("gas") == 1);
    m.put(1, 0, 55);  // no dead travel after the stop
    m.step();
    CHECK(m.rolled() == Approx(0.5f).epsilon(0.02));
    m.put(1, 0, 0);
    m.step();
    CHECK(m.at("gas") == 0);
    m.put(1, 0, 25);  // shut a bit too far: it opens at once again
    m.step();
    CHECK(m.rolled() == Approx(0.5f).epsilon(0.02));
    m.put(0, 0, 40);
    m.step();
    CHECK(m.rolled() == Approx(0.5f).epsilon(0.02));  // the left hand has no throttle
    m.let_go(1);
    CHECK(m.at("gas") == 0);
    CHECK(m.c->held_by(0) == 0);
}

TEST_CASE("handlebar: leaning with both hands") {
    // The hands on the bar after the body has leaned to the right and moved aside with it.
    const auto lean = [](Moto& m, float degrees, float aside = 0, float steer = 0) {
        const Pose at = m.c->world(m.c->instances()[0]);
        for (int n = 0; n < 2; ++n) {
            m.put(n, steer);
            m.hands[n].state.palm = at * translation({aside, 0, 0}) * rotation({0, 0, 1}, -degrees) * inverse(at) * m.hands[n].state.palm;
        }
        m.step(2);
    };
    Moto off;
    CHECK(off.at("lean") == 0);
    CHECK(is_unused("bar.lean", json{{"behavior", "handlebar"}}));
    CHECK(!is_unused("bar.lean", json{{"behavior", "handlebar"}, {"lean", "axis"}}));

    Moto alone(json{{"lean", "steer"}, {"lean_deg", 20}});
    alone.take(0), alone.take(1);
    CHECK(alone.at("steer") == 0);
    lean(alone, 20);
    CHECK(alone.at("steer") > 0.95f);
    CHECK(alone.at("lean") == 0);  // it goes out as the steering
    CHECK(alone.at("gas") < 0.05f);
    for (int n = 0; n < 2; ++n) CHECK(length(alone.c->shown_palm(n).p - alone.hands[n].state.palm.p) < 0.01f);  // the bar leans with the hands
    lean(alone, -10, -0.15f);
    CHECK(alone.at("steer") < -0.3f);
    lean(alone, 0, 0.15f);
    CHECK(alone.at("steer") == 0);  // only aside
    lean(alone, 0, 0, 25);
    CHECK(std::fabs(alone.at("steer")) < 0.6f);  // the raked bar goes down a little on the inner side
    lean(alone, 15);
    const float before = alone.at("steer");
    alone.let_go(0);
    CHECK(alone.at("steer") == Approx(before));  // no jump
    alone.step(5);
    CHECK(alone.at("steer") == Approx(before));
    alone.let_go(1);
    alone.step(100);
    CHECK(alone.at("steer") == 0);

    Moto both(json{{"lean", "both"}, {"deadzone", 0}});
    both.take(0), both.take(1);
    lean(both, 0, 0, 15);
    const float bar = both.at("steer");
    lean(both, 12, 0, 15);
    CHECK(bar > 0.3f);
    CHECK(both.at("steer") > bar + 0.2f);

    Moto axis(json{{"lean", "axis"}});
    axis.take(0), axis.take(1);
    lean(axis, 25, 0.1f);
    CHECK(axis.at("lean") > 0.95f);
    CHECK(std::fabs(axis.at("steer")) < 0.1f);
    CHECK_THROWS(Moto(json{{"lean", "yes"}}));
}

TEST_CASE("handlebar: the triggers are the levers") {
    for (const char* throttle : {"twist", "trigger"}) {
        CAPTURE(throttle);
        const bool twist = throttle == std::string("twist");
        Moto m(json{{"throttle", throttle}});
        m.take(0), m.take(1);
        m.hands[0].state.trigger = 0.25f;
        m.hands[1].state.trigger = 0.75f;
        m.hands[1].state.lower = true;
        m.step();
        CHECK(m.at("brake") == Approx(twist ? 0.75f : 0.25f));
        CHECK(m.at("clutch") == Approx(twist ? 0.25f : 0));
        CHECK(m.at("gas") == Approx(twist ? 0 : 0.75f));
        CHECK(m.at("right.lower") == 1);
        CHECK(m.at("left.lower") == 0);
        CHECK(m.c->channels().count("bar.right.trigger") == 0);
        CHECK(is_unused("bar.clutch", json{{"behavior", "handlebar"}, {"throttle", throttle}}) == !twist);
        const Vec3 tip{0.32f, 0, 0};
        CHECK(length(m.c->instances()[0].control->part("brake_lever").apply(tip) - tip) > 0.01f);
    }
    CHECK_THROWS(Moto(json{{"throttle", "pedal"}}));
}

TEST_CASE("handlebar: the buttons sit at the thumbs and turn with the throttle") {
    for (const char* type : {"handlebar_basic", "handlebar_sport"}) {
        CAPTURE(type);
        const auto types = load_control_types(kRoot / "assets/controls");
        Profile p;
        p.controls = {{"bar", type, {}}};
        Cockpit c(p, types);
        const IControl& bar = *c.instances()[0].control;
        REQUIRE(bar.seats_hand());
        for (int hand = 0; hand < 2; ++hand) {
            const Pose palm = bar.hand_anchor(hand);
            CHECK(length(palm.p - bar.grip_near({}, hand).center) < 0.001f);
            CHECK(palm.rotate({0, 0, -1}).x * (hand ? -1 : 1) > 0.5f);  // the hands point inwards
            CHECK(palm.rotate({hand ? 1.0f : -1.0f, 0, 0}).y > 0.8f);   // the backs of the hands look up
        }
    }
    Moto moto;
    const IControl& bar = *moto.c->instances()[0].control;
    moto.take(1);
    moto.put(1, 0, 25);
    moto.hands[1].state.upper = true;
    moto.step(2);
    CHECK(bar.lit("upper_right"));
    CHECK(!bar.lit("upper_left"));
    CHECK(length(bar.part("handle_right").p - bar.part("throttle").p) < 0.0001f);
    CHECK(length(bar.part("handle_right").p) > 0.005f);
    CHECK(length(bar.part("handle_left").p) < 0.0001f);
}

TEST_CASE("handlebar: each hand has its own grip") {
    Moto m;
    m.hands[0].state.palm = m.hands[1].state.palm;  // the left hand at the throttle
    m.step();
    m.hands[0].grip = 1;
    m.step();
    CHECK(m.c->held_by(0) == -1);
}

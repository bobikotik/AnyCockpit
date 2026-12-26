#include <doctest.h>

#include <cstdio>

#include <set>

#include "editor/assign.h"
#include "interact/cockpit.h"

using namespace anycockpit;
using doctest::Approx;
using nlohmann::json;

namespace {

const std::filesystem::path kRoot = ANYCOCKPIT_ROOT;
constexpr float kDt = 1 / 72.0f;

// The wheel alone, 540 degrees from stop to stop, next to a joystick and a button.
struct Car {
    Profile profile;
    std::unique_ptr<Cockpit> c;
    std::array<HandFrame, 2> hands;
    float on_rim[2] = {180, 0};  // degrees, counterclockwise from the right

    explicit Car(const json& params = json::object()) {
        profile.controls = {{"wheel", "wheel_basic", with_angles({0, -0.35f, -0.45f}, {10, 5, 0}), params},
                            {"stick", "stick_basic", translation({0.6f, -0.5f, -0.4f})},
                            {"button", "button_round", translation({0.3f, -0.5f, -0.4f})}};
        c = std::make_unique<Cockpit>(profile, load_control_types(kRoot / "assets/controls"));
        c->seat({});
        for (HandFrame& h : hands) h.valid = true;
        away(0), away(1);
        step();
    }
    void step(int frames = 1) {
        for (int i = 0; i < frames; ++i) c->update(hands, kDt);
    }
    void away(int hand) {
        hands[hand].state.palm = hands[hand].aim = translation({0, 5, 0}) * rotation({1, 0, 0}, 90);
        hands[hand].fingertip = {0, 5, 0};
        hands[hand].grip = 0;
    }
    void place(int hand, float degrees, float out = 0) {
        on_rim[hand] = degrees;
        hands[hand].state.palm = c->world(c->instances()[0]) * rotation({1, 0, 0}, -25) * rotation({0, 0, 1}, degrees) * translation({0.165f + out, 0, 0});
    }
    void take(int hand, float degrees) {
        place(hand, degrees);
        hands[hand].grip = 0;
        step();
        hands[hand].grip = 1;
        step();
        REQUIRE(c->held_by(hand) == 0);
    }
    // Both hands, or one of them, go round by `degrees` clockwise.
    void turn(float degrees, bool left, bool right) {
        for (int i = 0; i < 50; ++i) {
            if (left) place(0, on_rim[0] - degrees / 50);
            if (right) place(1, on_rim[1] - degrees / 50);
            step();
        }
    }
    float at(const std::string& channel) { return c->channels().at(channel).value; }
    float steer() { return at("wheel.steer"); }
};

}  // namespace

TEST_CASE("wheel: one hand, more than a turn, no jump at the back") {
    Car car(json{{"range_deg", 1080}});
    car.take(1, 0);
    CHECK(car.steer() == 0);
    car.turn(90, false, true);
    CHECK(car.steer() == Approx(90 / 540.0f).epsilon(0.01));
    car.turn(360, false, true);
    CHECK(car.steer() == Approx(450 / 540.0f).epsilon(0.01));
    car.turn(-900, false, true);
    CHECK(car.steer() == Approx(-450 / 540.0f).epsilon(0.01));
}

TEST_CASE("wheel: two hands turn it once, not twice, and may change their grip") {
    Car car;
    car.take(0, 180);
    car.take(1, 0);
    car.turn(90, true, true);
    CHECK(car.steer() == Approx(90 / 270.0f).epsilon(0.01));
    // Both hands drifting apart along the rim leave it alone.
    const float before = car.steer();
    for (int i = 0; i < 20; ++i) {
        car.place(0, car.on_rim[0] + 1);
        car.place(1, car.on_rim[1] - 1);
        car.step();
    }
    CHECK(car.steer() == Approx(before).epsilon(0.02));
    // Hand over hand: the right one lets go, reaches over and goes on.
    car.away(1);
    car.step();
    CHECK(car.c->held_by(0) == 0);
    CHECK(car.c->instances()[0].holder == 0);
    CHECK(car.steer() == Approx(before).epsilon(0.02));
    car.turn(45, true, false);
    car.take(1, 120);
    CHECK(car.steer() == Approx(before + 45 / 270.0f).epsilon(0.02));
    car.away(0);
    car.step();
    car.turn(45, false, true);
    CHECK(car.steer() == Approx(before + 90 / 270.0f).epsilon(0.02));
}

TEST_CASE("wheel: stops, no dead travel after them, returns by itself") {
    Car car;
    car.take(1, 0);
    car.c->take_haptic(1);
    int stops = 0;
    for (int i = 0; i < 100; ++i) {
        car.turn(4, false, true);
        if (car.c->take_haptic(1).strength == haptic::kStop.strength) ++stops;
    }
    CHECK(stops == 1);
    CHECK(car.steer() == 1);
    car.turn(-27, false, true);
    CHECK(car.steer() == Approx(0.9f).epsilon(0.01));
    car.away(1);
    car.step(10);
    CHECK(car.steer() < 0.9f);
    CHECK(car.steer() > 0.1f);
    car.step(200);
    CHECK(car.steer() == 0);

    Car stays(json{{"returns", false}});
    stays.take(1, 0);
    stays.turn(90, false, true);
    stays.away(1);
    stays.step(200);
    CHECK(stays.steer() == Approx(90 / 270.0f).epsilon(0.01));
}

TEST_CASE("wheel: a hand over the hub does not spin it") {
    Car car;
    car.take(1, 0);
    car.place(1, 0, -0.15f);
    car.step();
    car.place(1, 180, -0.15f);
    car.step();
    CHECK(car.steer() == 0);
}

TEST_CASE("wheel: the hand is drawn on the rim") {
    Car car;
    car.take(0, 180);
    car.take(1, 0);
    car.turn(60, true, true);
    for (int hand = 0; hand < 2; ++hand)
        CHECK(length(car.c->shown_palm(hand).p - car.hands[hand].state.palm.p) < 0.003f);
}

TEST_CASE("wheel: the heads with the buttons go along the rim with the hands and back") {
    Car car;
    const auto& wheel = *car.c->instances()[0].control;
    const auto moved = [&](const char* node) { return angles(rotation({1, 0, 0}, 25) * wheel.part(node) * rotation({1, 0, 0}, -25)).roll; };  // about the axis of the wheel
    const auto near = [](float a, float b) { return std::fabs(std::remainder(a - b, 360.0f)) < 0.5f; };
    CHECK(near(moved("handle_right"), 0));
    car.take(1, 60);
    CHECK(near(moved("handle_right"), 60));
    CHECK(near(moved("handle_left"), 0));
    car.turn(90, false, true);
    CHECK(near(moved("handle_right"), -30));
    CHECK(near(moved("handle_left"), -90));  // where it was on the wheel
    CHECK(near(moved("wheel"), -90));
    car.hands[1].state.lower = true;
    car.step();
    CHECK(wheel.lit("lower_right"));
    CHECK(!wheel.lit("lower_left"));
    car.hands[1].grip = 0;
    car.step();
    CHECK(!near(moved("handle_right"), -90));  // on its way, not there at once
    car.step(200);
    CHECK(near(moved("handle_right"), 0));
    CHECK(near(moved("wheel"), 0));
}

TEST_CASE("wheel: the rim makes room for the heads, wherever the hands are") {
    Car car;
    const auto& wheel = *car.c->instances()[0].control;
    // The pieces of the rim that are gone, in degrees where they would be now.
    const auto gap = [&](float turned) {
        std::pair<float, float> all{360.0f, -360.0f};
        int n = 0;
        for (int k = 0; k < 72; ++k) {
            char node[8];
            std::snprintf(node, sizeof node, "rim_%02d", k);
            if (!wheel.hidden(node)) continue;
            const float at = std::remainder(5.0f * k - turned, 360.0f);
            if (at < 90 && at > -90) all = {std::min(all.first, at), std::max(all.second, at)}, ++n;
        }
        CHECK(n == 6);
        return all;
    };
    CHECK(gap(0) == std::pair{10.0f, 35.0f});  // just above the right hand
    CHECK(!wheel.hidden("wheel"));
    car.take(1, -40);
    CHECK(gap(0) == std::pair{-30.0f, -5.0f});
    car.turn(30, false, true);
    CHECK(gap(30).first == Approx(-60).epsilon(0.02));
}

TEST_CASE("racing wheel: each hand stays on its grip, the way past a stop has to be undone") {
    const auto types = load_control_types(kRoot / "assets/controls");
    Profile p;
    p.controls = {{"w", "wheel_formula", translation({0, -0.35f, -0.45f})}};
    Cockpit c(p, types);
    c.seat({});
    std::array<HandFrame, 2> hands{};
    const auto put = [&](int hand, float clockwise, float grip) {
        hands[hand].valid = true;
        hands[hand].grip = grip;
        hands[hand].state.palm = c.world(c.instances()[0]) * rotation({1, 0, 0}, -15) * rotation({0, 0, 1}, -clockwise) * translation({hand ? 0.135f : -0.135f, 0, 0});
    };
    const auto steer = [&] { return c.channels().at("w.steer").value; };
    const auto turn = [&](float from, float to, bool left, bool right) {
        for (int i = 1; i <= 40; ++i) {
            const float at = from + (to - from) * static_cast<float>(i) / 40;
            if (left) put(0, at, 1);
            if (right) put(1, at, 1);
            c.update(hands, kDt);
        }
    };
    put(0, 0, 0), put(1, 0, 0);
    c.update(hands, kDt);
    put(0, 0, 1), put(1, 0, 1);
    c.update(hands, kDt);
    REQUIRE(c.held_by(0) == 0);
    REQUIRE(c.held_by(1) == 0);
    turn(0, 67.5f, true, true);
    CHECK(steer() == Approx(0.5f).epsilon(0.01));
    for (int hand = 0; hand < 2; ++hand) CHECK(length(c.shown_palm(hand).p - hands[hand].state.palm.p) < 0.003f);
    turn(67.5f, 160, true, true);
    CHECK(steer() == 1);
    turn(160, 67.5f, true, true);
    CHECK(steer() == Approx(0.5f).epsilon(0.01));
    // One hand goes on alone, without a jump.
    put(0, 67.5f, 0);
    c.update(hands, kDt);
    CHECK(steer() == Approx(0.5f).epsilon(0.01));
    turn(67.5f, 0, false, true);
    CHECK(steer() == Approx(0).epsilon(0.01));
    // The paddles show the pedals.
    CHECK(c.instances()[0].control->part("paddle_right").m[0][2] == Approx(0).epsilon(0.001));
    hands[1].state.trigger = 1;
    c.update(hands, kDt);
    CHECK(std::fabs(c.instances()[0].control->part("paddle_right").m[0][2]) > 0.05f);

    p.controls[0].params = {{"held", "nowhere"}};
    CHECK_THROWS(Cockpit(p, types));
}

TEST_CASE("pedals: the triggers of both hands, whatever the other one does") {
    Car car;
    car.hands[1].state.trigger = 0.5f;
    car.step();
    CHECK(car.at("wheel.gas") == 0);  // nobody drives

    car.take(0, 180);
    CHECK(car.at("wheel.gas") == 0);  // pulled since before
    car.hands[1].state.trigger = 0;
    car.step();
    car.hands[1].state.trigger = 0.5f;
    car.hands[0].state.trigger = 0.25f;
    // The free hand points at a button; the trigger is still the pedal.
    car.hands[1].aim = car.c->world(car.c->instances()[2]) * translation({0, 0.3f, 0}) * rotation({1, 0, 0}, -90);
    car.step();
    CHECK(car.at("wheel.gas") == Approx(0.5f));
    CHECK(car.at("wheel.brake") == Approx(0.25f));
    car.hands[1].state.trigger = 1;
    car.step();
    CHECK(car.at("button.press") == 0);
    CHECK(car.at("wheel.gas") == 1);

    // It is not a button of the wheel, and one of the joystick if that is held.
    CHECK(car.c->channels().count("wheel.left.trigger") == 0);
    car.hands[1].state.trigger = 0;
    car.hands[1].state.palm = car.c->world(car.c->instances()[1]) * translation(car.c->instances()[1].control->grip().center);
    car.step();
    car.hands[1].grip = 1;
    car.step();
    REQUIRE(car.c->held_by(1) == 1);
    car.hands[1].state.trigger = 1;
    car.step();
    CHECK(car.at("stick.trigger") == 1);
    CHECK(car.at("wheel.gas") == 0);

    // A short dropout of the hand keeps the pedal, letting go of the wheel does not.
    CHECK(car.at("wheel.brake") == Approx(0.25f));
    car.hands[0].valid = false;
    car.step();
    CHECK(car.at("wheel.brake") == Approx(0.25f));
    car.step(40);
    CHECK(car.c->held_by(0) == -1);
    CHECK(car.at("wheel.brake") == 0);
}

TEST_CASE("wheel: the buttons of either hand, and free axes for all of it") {
    Car car(json{{"ministick", "axis"}});
    car.take(0, 180);
    car.take(1, 0);
    car.hands[0].state.lower = true;
    car.hands[1].state.stick_x = 1;
    car.step();
    CHECK(car.at("wheel.left.lower") == 1);
    CHECK(car.at("wheel.right.lower") == 0);
    CHECK(car.at("wheel.right.mini_x") == Approx(1));
    CHECK(car.at("wheel.left.mini_x") == 0);

    Profile p;
    REQUIRE(bind_free(p, [&] {
        Channels own;
        car.c->instances()[0].control->publish("wheel", own);
        return own;
    }()));
    CHECK(user_of(p, "vjoy:1:axis:X") == "wheel.steer");
    CHECK(user_of(p, "vjoy:1:axis:Y") == "wheel.gas");
    CHECK(user_of(p, "vjoy:1:axis:Z") == "wheel.brake");
    CHECK(user_of(p, "vjoy:1:axis:RX") == "wheel.right.mini_x");
    std::set<std::string> targets;
    for (const Binding& b : p.bindings) {
        CHECK(targets.insert(b.target).second);
        CHECK(!b.channel.ends_with(".rest"));
        CHECK(channel_name(b.channel).find("mini") == std::string::npos);
    }
    CHECK(channel_name("wheel.left.lower") == "L: Button A/X");
}

namespace {

// Moves the hand on the lever in small steps: metres to the right and forward.
struct Gears {
    std::unique_ptr<IControl> c;
    HandState hand;

    explicit Gears(const std::string& gate) {
        const auto type = load_control_types(kRoot / "assets/controls").at("shifter_basic");
        json params = type.params;
        params["gate"] = gate;
        c = make_control(type.behavior, params);
        take();
    }
    void take() {
        hand.palm.p = c->grip().center + Vec3{0.02f, -0.01f, 0.01f};  // nobody grabs it in the middle
        c->grab(hand);
        c->take_haptic();
    }
    float go(float right, float forward, float seconds = 0.15f) {  // returns the strongest thing felt
        const int steps = std::max(1, static_cast<int>(seconds / kDt));
        float felt = 0;
        for (int i = 0; i < steps; ++i) {
            hand.palm.p = hand.palm.p + Vec3{right, 0, -forward} * (1.0f / static_cast<float>(steps));
            c->tick(kDt);
            c->hold(hand);
            felt = std::max(felt, c->take_haptic().strength);
        }
        return felt;
    }
    void wait(float seconds) { go(0, 0, seconds); }
    std::string gear() const {
        Channels all;
        c->publish("g", all);
        std::string s;
        for (const auto& [name, v] : all)
            if (v.value > 0) s += name.substr(2);
        return s;
    }
};

}  // namespace

TEST_CASE("gears: every one of them, up and down again") {
    Gears g("6");
    CHECK(g.gear() == "");
    g.go(-0.04f, 0);  // from between 3 and 4
    CHECK(g.go(0, 0.06f) == haptic::kNotch.strength);
    CHECK(g.gear() == "gear_1");
    g.go(0, -0.11f);
    CHECK(g.gear() == "gear_2");
    g.go(0, 0.05f);
    CHECK(g.gear() == "");
    g.go(0.04f, 0);
    g.go(0, 0.05f);
    CHECK(g.gear() == "gear_3");
    g.go(0.01f, -0.1f);  // not quite straight
    CHECK(g.gear() == "gear_4");
    g.go(0, 0.05f);
    g.go(0.035f, 0);
    g.go(0, 0.05f);
    CHECK(g.gear() == "gear_5");
    g.go(0, -0.1f, 0);  // in a single frame
    CHECK(g.gear() == "gear_6");
    g.go(-0.04f, 0.1f);  // straight across to the third
    CHECK(g.gear() == "gear_3");
}

TEST_CASE("gears: stay in when let go, half a way falls back") {
    Gears g("6");
    g.go(-0.04f, 0);
    g.go(0, 0.045f);
    REQUIRE(g.gear() == "gear_1");
    g.c->release();
    for (int i = 0; i < 100; ++i) g.c->tick(kDt);
    CHECK(g.gear() == "gear_1");
    CHECK(g.c->grip().center.z < -0.045f);
    g.take();
    CHECK(g.gear() == "gear_1");
    g.go(0, -0.1f);
    CHECK(g.gear() == "gear_2");
    g.go(0, 0.075f);
    CHECK(g.gear() == "");
    g.c->release();
    for (int i = 0; i < 100; ++i) g.c->tick(kDt);
    CHECK(g.gear() == "");
    CHECK(g.c->grip().center.x == Approx(-0.02f).epsilon(0.05));  // sprung back between 3 and 4
    CHECK(std::fabs(g.c->grip().center.z) < 0.001f);
}

TEST_CASE("gears: reverse only after a pause in neutral, and no gear where there is none") {
    Gears g("5");
    g.go(0.04f, 0);
    g.go(0, 0.05f);
    REQUIRE(g.gear() == "gear_5");
    CHECK(g.go(0, -0.1f) == haptic::kStop.strength);
    CHECK(g.gear() == "");
    g.wait(0.5f);
    CHECK(g.gear() == "");  // still pulling
    g.go(0, 0.05f);
    g.wait(0.05f);
    g.go(0, -0.05f);
    CHECK(g.gear() == "gear_r");

    Gears six("6");
    six.go(0.08f, 0);
    CHECK(six.go(0, 0.05f) == haptic::kStop.strength);
    CHECK(six.gear() == "");
    six.go(0, -0.1f);
    CHECK(six.gear() == "gear_r");  // it was at rest before
}

TEST_CASE("gears: no dead travel past the end") {
    Gears g("6");
    g.go(-0.2f, 0);
    g.go(0, 0.2f);
    REQUIRE(g.gear() == "gear_1");
    g.go(0, -0.05f);
    g.go(0.04f, 0);
    g.go(0, 0.05f);
    CHECK(g.gear() == "gear_3");
}

TEST_CASE("gears: a trembling hand neither rattles nor shifts") {
    Gears g("6");
    g.go(-0.04f, 0);
    g.go(0, 0.036f);
    g.c->take_haptic();
    int changes = 0;
    std::string last = g.gear();
    const Vec3 at = g.hand.palm.p;
    for (int i = 0; i < 200; ++i) {
        g.hand.palm.p = at + Vec3{0.003f * std::sin(0.9f * static_cast<float>(i)), 0, 0.003f * std::sin(static_cast<float>(i))};
        g.c->hold(g.hand);
        if (g.gear() != last) ++changes, last = g.gear();
    }
    CHECK(changes <= 1);
}

TEST_CASE("sequential gears: one pulse for every push, springs back") {
    Gears g("sequential");
    g.go(0, -0.05f);
    CHECK(g.gear() == "shift_up");
    g.go(0, 0.05f);
    CHECK(g.gear() == "");
    g.go(0, 0.05f);
    CHECK(g.gear() == "shift_down");
    g.c->release();
    CHECK(g.gear() == "");
    for (int i = 0; i < 100; ++i) g.c->tick(kDt);
    CHECK(std::fabs(g.c->grip().center.z) < 0.001f);
}

TEST_CASE("the pedals work with a hand on the gear lever") {
    const Profile p = parse_profile(read_json(kRoot / "templates/car.json"));
    Cockpit c(p, load_control_types(kRoot / "assets/controls"));
    c.seat({});
    const auto index = [&](const std::string& id) {
        for (size_t n = 0; n < c.instances().size(); ++n)
            if (c.instances()[n].id == id) return static_cast<int>(n);
        throw std::runtime_error("no " + id);
    };
    std::array<HandFrame, 2> hands;
    const char* ids[] = {"wheel", "shifter"};
    for (int n = 0; n < 2; ++n) {
        const auto& i = c.instances()[index(ids[n])];
        hands[n].valid = true;
        hands[n].state.palm = c.world(i) * translation(i.control->grip().center);
    }
    c.update(hands, kDt);
    hands[0].grip = hands[1].grip = 1;
    c.update(hands, kDt);
    REQUIRE(c.held_by(0) == index("wheel"));
    REQUIRE(c.held_by(1) == index("shifter"));
    hands[1].state.trigger = 0.6f;
    for (int i = 0; i < 20; ++i) {
        hands[1].state.palm.p.z += 0.003f;
        c.update(hands, kDt);
    }
    const OutputState out = route(c.bindings(p), c.channels());
    CHECK(out.at("vjoy").at("1:axis:Y") == Approx(0.2f));  // 60 % gas
    CHECK(out.at("vjoy").at("1:button:20") == 1);          // the fourth gear
    CHECK(c.channels().count("shifter.trigger") == 0);
}

#include <doctest.h>

#include <cmath>

#include "controls/control.h"
#include "core/click.h"
#include "core/haptics.h"

using namespace anycockpit;

namespace {

HandState bank(float degrees) {
    HandState h;
    h.palm = rotation({0, 0, 1}, -degrees);
    return h;
}

std::unique_ptr<IControl> stick() {
    return make_control("stick", {{"pivot", {0, 0, 0}}, {"grip", {{"center", {0, 0.1, 0}}, {"radius", 0.1}}}});
}

}  // namespace

TEST_CASE("held buttons click on press and more softly on release") {
    auto s = stick();
    HandState h = bank(0);
    s->grab(h);
    s->take_haptic();
    s->hold(h);
    CHECK(s->take_haptic().strength == 0);
    h.trigger = 1;
    s->hold(h);
    const float press = s->take_haptic().strength;
    s->hold(h);
    CHECK(s->take_haptic().strength == 0);  // held down: silent
    h.trigger = 0;
    s->hold(h);
    const float release = s->take_haptic().strength;
    CHECK(release > 0);
    CHECK(press > release);
}

TEST_CASE("a button held since before the grab does not click") {
    auto s = stick();
    HandState h = bank(0);
    h.trigger = 1;
    s->grab(h);
    CHECK(s->take_haptic().strength == 0);
    h.trigger = 0;
    s->hold(h);
    CHECK(s->take_haptic().strength == 0);
}

TEST_CASE("stick: clicks grow with deflection, stop and centre are felt once") {
    auto s = stick();  // 25 degrees
    s->grab(bank(0));
    s->take_haptic();
    int clicks = 0, stops = 0;
    float last = 0;
    const auto move = [&](float from, float to) {
        for (int i = 0; i <= 200; ++i) {
            s->hold(bank(from + (to - from) * i / 200));
            const Haptic h = s->take_haptic();
            if (h.strength >= haptic::kStop.strength) ++stops;
            else if (h.strength > 0) {
                ++clicks;
                CHECK(h.strength > last);
                last = h.strength;
            }
        }
    };
    move(0, 24);
    CHECK(clicks >= 4);
    CHECK(clicks <= 8);
    CHECK(stops == 0);
    last = 0;
    move(24, 35);
    CHECK(stops == 1);
    for (int i = 0; i < 100; ++i) {  // a trembling hand at the stop and near the centre
        s->hold(bank(25 + 0.8f * std::sin(static_cast<float>(i))));
        CHECK(s->take_haptic().strength == 0);
    }
    int centres = 0;
    for (float a = 25; a >= -1; a -= 0.1f) {
        s->hold(bank(a));
        if (s->take_haptic().strength == haptic::kCentre.strength) ++centres;
    }
    CHECK(centres == 1);
    for (int i = 0; i < 100; ++i) {
        s->hold(bank(1.5f * std::sin(static_cast<float>(i))));
        CHECK(s->take_haptic().strength == 0);
    }
}

TEST_CASE("stick: the centre lock holds every axis at zero and is felt") {
    auto s = make_control("stick", {{"pivot", {0, 0, 0}}, {"grip", {{"center", {0, 0.1, 0}}, {"radius", 0.1}}}, {"centre_lock_deg", 3}, {"deadzone", 0}, {"curve", 1}});
    HandState h;
    const auto at = [&](float roll, float pitch) {
        h.palm = rotation({1, 0, 0}, pitch) * rotation({0, 0, 1}, -roll);
        s->hold(h);
        return s->take_haptic();
    };
    const auto axis = [&](const char* name) {
        Channels c;
        s->publish("s", c);
        return c.at(name).value;
    };
    s->grab(h);
    CHECK(s->take_haptic().strength == 0);
    CHECK(at(2.8f, -2.8f).strength == 0);  // inside: silent, zero, and the handle does not move
    CHECK(axis("s.x") == 0);
    CHECK(axis("s.y") == 0);
    CHECK(std::fabs(s->part("handle").m[1][0]) < 1e-5f);
    at(3.2f, 0);  // no jump on the way out
    CHECK(axis("s.x") > 0);
    CHECK(axis("s.x") < 0.02f);
    CHECK(at(12, 0).strength > 0);
    CHECK(axis("s.x") == doctest::Approx(9.0f / 22).epsilon(0.01));
    CHECK(axis("s.y") == 0);
    at(12, 12);
    at(25, 12);
    CHECK(axis("s.x") == doctest::Approx(1).epsilon(0.01));  // the full travel is still there
    at(12, 12);
    CHECK(at(12, 2).strength == haptic::kAxisLock.strength);  // one axis came to zero
    CHECK(at(2, 2).strength == haptic::kLock.strength);       // all of them
    for (int i = 0; i < 100; ++i) CHECK(at(3 + 0.8f * std::sin(static_cast<float>(i)), 0).strength == 0);  // trembling on the edge
    CHECK_THROWS(make_control("stick", {{"pivot", {0, 0, 0}}, {"grip", {{"center", {0, 0.1, 0}}, {"radius", 0.1}}}, {"centre_lock_deg", 25}}));
}

TEST_CASE("lever: fine clicks between notches, a thump at the end") {
    auto l = make_control("lever", {{"travel", {0, 0, -0.2}}, {"notches_percent", {0, 50, 100}},
                                    {"grip", {{"center", {0, 0, 0}}, {"radius", 0.1}}}});
    HandState h;
    l->grab(h);
    l->take_haptic();
    int fine = 0, notches = 0, stops = 0;
    for (int i = 0; i <= 250; ++i) {
        h.palm.p.z = -0.001f * i;
        l->hold(h);
        const float s = l->take_haptic().strength;
        if (s >= haptic::kStop.strength) ++stops;
        else if (s >= haptic::kNotch.strength) ++notches;
        else if (s > 0) ++fine;
    }
    CHECK(fine >= 15);
    CHECK(notches == 1);
    CHECK(stops == 1);
}

TEST_CASE("lever: it locks in the middle") {
    auto l = make_control("lever", {{"travel", {0, 0, -0.2}}, {"initial", 0.5}, {"middle_zone", 0.2}, {"grip", {{"center", {0, 0, 0}}, {"radius", 0.1}}}});
    HandState h;
    const auto at = [&](float metres) {  // from the middle, + forward
        h.palm.p.z = -metres;
        l->hold(h);
        return l->take_haptic().strength;
    };
    const auto value = [&] {
        Channels c;
        l->publish("t", c);
        return c.at("t.value").value;
    };
    const auto handle = [&] { return -l->part("handle").p.z; };
    l->grab(h);
    CHECK(l->take_haptic().strength == 0);
    CHECK(at(0.019f) == 0);  // 20 % of 10 cm is 2 cm: silent, and the handle stands
    CHECK(value() == 0.5f);
    CHECK(handle() == doctest::Approx(0.1f));
    at(0.021f);  // no jump on the way out
    CHECK(value() > 0.5f);
    CHECK(value() < 0.51f);
    at(0.1f);
    CHECK(value() == doctest::Approx(1));
    at(0.05f);
    int locks = 0;
    for (float m = 0.05f; m > -0.05f; m -= 0.001f) locks += at(m) == haptic::kLock.strength;
    CHECK(locks == 1);
    at(0.015f);  // let go off the centre, but inside: the next grab starts from the very middle
    l->release(1);
    h.palm.p.z = 0;
    l->grab(h);
    CHECK(at(0.019f) == 0);
    CHECK(value() == 0.5f);
}

TEST_CASE("lever: one-sided, with detents at 0, 80 and 100 %") {
    nlohmann::json p{{"travel", {0, 0, -0.2}}, {"mode", "one-sided"}, {"middle_zone", 0.15}, {"grip", {{"center", {0, 0, 0}}, {"radius", 0.1}}}};
    auto l = make_control("lever", p);
    HandState h;
    const auto value = [&] {
        Channels c;
        l->publish("t", c);
        return c.at("t.value").value;
    };
    const auto at = [&](float share) {
        h.palm.p.z = -0.2f * share;
        l->hold(h);
        return l->take_haptic().strength;
    };
    CHECK(value() == 0);
    l->grab(h);
    at(0.02f);
    CHECK(value() == 0);
    int locks = 0;
    float last = 0;
    for (int i = 0; i <= 1000; ++i) {
        locks += at(0.001f * i) == haptic::kLock.strength;
        CHECK(value() >= last);
        CHECK(value() - last < 0.003f);  // no jumps
        last = value();
        if (i == 740 || i == 860) CHECK(value() == 0.8f);
        if (i == 980) CHECK(value() == 1);
    }
    CHECK(locks == 1);
    at(0.75f);
    l->release(1);
    CHECK(value() == 0.8f);
    p["detent_percent"] = 95;  // little room above it
    p["middle_zone"] = 0.4;
    l = make_control("lever", p);
    h = {};
    l->grab(h);
    for (int i = 0; i <= 1000; ++i) at(0.001f * i);
    CHECK(value() == 1);
    p["mode"] = "two-sided";
    l = make_control("lever", p);
    CHECK(value() == 0.5f);  // rests at zero thrust
    p["mode"] = "both";
    CHECK_THROWS(make_control("lever", p));
}

TEST_CASE("a weak pulse does not cut a strong one") {
    HapticPlayer p;
    CHECK(p.next(haptic::kStop, 0.01f).strength > 0);
    CHECK(p.next(haptic::step(0.2f), 0.01f).strength == 0);
    CHECK(p.next(haptic::kStop, 0.01f).strength > 0);
    CHECK(p.next(haptic::step(0.2f), 0.05f).strength > 0);
}

TEST_CASE("the vibration of the game goes on behind the pulses of the cockpit") {
    HapticPlayer p;
    const Haptic game = feel_of({0.8f, 0}, 0.5f);
    CHECK(game.strength == doctest::Approx(0.4f));
    CHECK(feel_of({0, 1}, 1).hz > feel_of({1, 0}, 1).hz);
    CHECK(feel_of({}, 1).strength == 0);
    // Without gaps, and not a new pulse every frame.
    float left = 0;
    int started = 0;
    for (int i = 0; i < 90; ++i) {
        left -= 0.011f;
        const Haptic h = p.next({}, 0.011f, game);
        if (h.strength > 0) left = h.seconds, ++started;
        CHECK(left > 0);
    }
    CHECK(started < 45);
    // Even a weak pulse of ours is felt at once, and to its end.
    CHECK(p.next(haptic::step(0.2f), 0.011f, game).strength == 0.2f);
    CHECK(p.next(haptic::kStop, 0.005f, game).strength == 1);
    CHECK(p.next({}, 0.011f, game).strength == 0);
    CHECK(p.next({}, 0.011f, game).strength == 0);
    CHECK(p.next({}, 0.03f, game).strength == game.strength);
    // A shot is not late.
    CHECK(p.next({}, 0.005f, feel_of({1, 1}, 1)).strength == 1);
    CHECK(p.next({}, 0.011f).strength == 0);
}

TEST_CASE("clicks are short and start and end in silence") {
    for (const Haptic& h : {haptic::kPress, haptic::kRelease, haptic::kStop, haptic::kGrab}) {
        const auto s = click_samples(h.tone);
        CHECK(s.size() < kSampleRate / 8);
        CHECK(s.front() == 0);
        CHECK(std::fabs(s.back()) < 0.01f);
    }
}

TEST_CASE("a key follows the finger") {
    auto k = make_control("keyboard", {{"rows", {{"A", "B"}}}});
    const auto height = [&] {
        Decoration d;
        k->decorate(d);
        return d.blocks.at(0).center.y;
    };
    const float up = height();
    k->press(0);
    k->sink(0, 0.002f);
    const float touched = height();
    k->sink(0, 0.004f);
    CHECK(touched < up);
    CHECK(height() < touched);
    k->sink(0, 0.05f);
    CHECK(up - height() < 0.007f);  // it has a bottom
    k->unpress(0);
    CHECK(height() == up);
}

TEST_CASE("thumbrest: a tap is a button, a resting thumb is not") {
    auto s = stick();
    HandState h = bank(0);
    h.thumbrest = true;
    s->grab(h);
    const auto step = [&](bool touched, float dt) {
        h.thumbrest = touched;
        s->tick(dt);
        s->hold(h);
        Channels c;
        s->publish("s", c);
        return std::pair{c.at("s.rest").value > 0, c.at("s.rest_tap").value > 0};
    };
    CHECK(step(true, 0.05f) == std::pair{false, false});
    CHECK(step(false, 0.05f) == std::pair{false, false});  // it lay there since before the grab
    CHECK(step(true, 0.05f) == std::pair{true, false});
    CHECK(step(true, 0.05f) == std::pair{true, false});
    CHECK(step(false, 0.05f) == std::pair{false, true});
    CHECK(step(false, 0.05f) == std::pair{false, true});  // lasts long enough for the game
    CHECK(step(false, 0.2f) == std::pair{false, false});
    for (int i = 0; i < 10; ++i) CHECK(step(true, 0.05f) == std::pair{true, false});
    CHECK(step(false, 0.05f) == std::pair{false, false});  // rested, not tapped
}

TEST_CASE("thumbstick: a small joystick or a hat, never both") {
    const auto channels = [](const char* mode, float x, float y) {
        auto s = make_control("stick", {{"pivot", {0, 0, 0}}, {"grip", {{"center", {0, 0.1, 0}}, {"radius", 0.1}}}, {"ministick", mode}});
        HandState h = bank(0);
        s->grab(h);
        h.stick_x = x;
        h.stick_y = y;
        s->hold(h);
        Channels c;
        s->publish("s", c);
        return c;
    };
    Channels c = channels("axis", 0.5f, 0.5f);
    CHECK(c["s.mini_x"].value > 0.3f);
    CHECK(c["s.mini_x"].value == c["s.mini_y"].value);
    CHECK(c["s.hat_up"].value == 0);
    CHECK(c["s.hat_right"].value == 0);
    CHECK(channels("axis", 0, 1)["s.mini_y"].value == doctest::Approx(1));
    CHECK(channels("axis", 0.08f, -0.05f)["s.mini_x"].value == 0);  // a worn stick does not drift
    c = channels("hat", 0, 1);
    CHECK(c["s.hat_up"].value == 1);
    CHECK(c["s.mini_y"].value == 0);
    CHECK_THROWS(channels("wheel", 0, 0));
}

TEST_CASE("lever: with rest_mm a standing lever ignores a trembling hand") {
    nlohmann::json p{{"travel", {0, 0, -0.2}}, {"mode", "one-sided"}, {"rest_mm", 10}, {"grip", {{"center", {0, 0, 0}}, {"radius", 0.1}}}};
    auto lever = make_control("lever", p);
    HandState hand;
    hand.palm = translation({0, 0, 0});
    lever->grab(hand);
    const auto to = [&](float metres, int frames = 1) {
        hand.palm = translation({0, 0, -metres});
        for (int i = 0; i < frames; ++i) lever->hold(hand), lever->tick(0.011f);
        Channels c;
        lever->publish("t", c);
        return c.at("t.value").value;
    };
    CHECK(to(0.008f) == 0);
    CHECK(to(0.012f) == doctest::Approx(0));  // comes loose without a jump
    CHECK(to(0.112f) == doctest::Approx(0.5f));
    CHECK(to(0.114f) == doctest::Approx(0.51f));  // and follows exactly while it moves
    const float at = to(0.114f, 60);              // stands
    CHECK(to(0.120f) == at);
    CHECK(to(0.108f, 60) == at);
    CHECK(to(0.103f) == at);
    CHECK(to(0.083f) == doctest::Approx(at - 0.1f));
    p["rest_mm"] = 50;
    CHECK_THROWS(make_control("lever", p));
}

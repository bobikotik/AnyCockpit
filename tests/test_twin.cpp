#include <doctest.h>

#include "interact/cockpit.h"

using namespace anycockpit;
using doctest::Approx;
using nlohmann::json;

namespace {

const std::filesystem::path kRoot = ANYCOCKPIT_ROOT;

struct Twin {
    Profile profile;
    std::unique_ptr<Cockpit> c;
    std::array<HandFrame, 2> hands;  // the right one holds the handle, the left one works the switch

    explicit Twin(json params = json::object()) {
        params["middle_zone"] = 0;
        profile.controls = {{"t", "throttle_twin", translation({0.1f, -0.4f, -0.4f}), params}};
        c = std::make_unique<Cockpit>(profile, load_control_types(kRoot / "assets/controls"));
        c->seat({});
        for (HandFrame& h : hands) h.valid = true, h.state.palm = h.aim = translation({0, 5, 0}), h.fingertip = {0, 5, 0};
        step();
    }
    const IControl& control() const { return *c->instances()[0].control; }
    Vec3 world(Vec3 v) const { return c->world(c->instances()[0]).apply(v); }
    void step(int frames = 1) {
        for (int i = 0; i < frames; ++i) c->update(hands, 1 / 72.0f);
    }
    void take() {
        hands[1].state.palm = translation(world(control().grip().center));
        hands[1].grip = 0;
        step();
        hands[1].grip = 1;
        step();
        REQUIRE(c->held_by(1) == 0);
    }
    void push(float share) {  // of the travel
        for (int i = 0; i < 40; ++i) hands[1].state.palm.p.z -= 0.16f * c->instances()[0].base.z * share / 40, step();
    }
    void let_go() { hands[1].grip = 0, step(); }
    void choose(int pad) {
        const Vec3 at = control().pads()[static_cast<size_t>(pad)].center;
        for (const float y : {0.03f, 0.01f, -0.002f, 0.03f}) hands[0].fingertip = world(at + Vec3{0, y, 0}), step();
        hands[0].fingertip = {0, 5, 0};
        step();
    }
    float left() const { return c->channels().at("t.left").value; }
    float right() const { return c->channels().at("t.right").value; }
    float side() const { return control().grip().center.x; }
};

}  // namespace

TEST_CASE("twin throttle: both levers go with the hand, or the one the switch says") {
    for (const float size : {1.0f, 0.7f, 1.3f}) {
        CAPTURE(size);
        Twin t({{"size", size}});
        CHECK(t.c->channels().count("t.value") == 0);
        CHECK(t.c->channels().count("t.trigger") == 1);
        CHECK(t.side() == 0);
        t.take();
        t.push(0.5f);
        CHECK(t.left() == Approx(0.5f).epsilon(0.01));
        CHECK(t.right() == t.left());
        t.let_go();

        t.choose(0);
        CHECK(t.side() == Approx(-0.017f * size));
        t.take();
        t.push(0.3f);
        t.let_go();
        CHECK(t.left() == Approx(0.8f).epsilon(0.01));
        CHECK(t.right() == Approx(0.5f).epsilon(0.01));

        t.choose(2);
        CHECK(t.side() == Approx(0.017f * size));
        CHECK(t.left() == Approx(0.8f).epsilon(0.01));  // choosing moves nothing
        CHECK(t.right() == Approx(0.5f).epsilon(0.01));
        t.take();
        t.push(-0.3f);
        t.let_go();
        CHECK(t.left() == Approx(0.8f).epsilon(0.01));
        CHECK(t.right() == Approx(0.2f).epsilon(0.01));
    }
}

TEST_CASE("twin throttle: levers that are not level are taken along where they stand") {
    Twin t({{"levers", "left"}});
    t.take();
    t.push(0.6f);
    t.let_go();
    CHECK(t.right() == 0);
    t.choose(1);
    CHECK(t.left() == Approx(0.6f).epsilon(0.01));
    CHECK(t.right() == 0);
    t.take();
    float last = t.right();
    for (int i = 0; i < 8; ++i) {
        t.push(-0.05f);
        CHECK(t.right() == last);  // not met yet
    }
    t.push(-0.3f);
    CHECK(t.left() == 0);
    CHECK(t.right() == 0);
    t.push(0.4f);
    CHECK(t.left() == Approx(0.4f).epsilon(0.02));
    CHECK(t.right() == t.left());
}

TEST_CASE("twin throttle: no engine jumps, however the levers and the switch are moved") {
    Twin t;
    float left = t.left(), right = t.right();
    const auto calm = [&] {
        CHECK(std::fabs(t.left() - left) < 0.02f);
        CHECK(std::fabs(t.right() - right) < 0.02f);
        left = t.left(), right = t.right();
    };
    const int order[] = {0, 1, 2, 1, 0, 2, 1};
    const float ways[] = {0.7f, -0.2f, 0.9f, -0.6f, 0.5f, -0.4f, 0.3f};
    for (int n = 0; n < 7; ++n) {
        t.choose(order[n]);
        calm();
        t.take();
        for (int i = 0; i < 80; ++i) t.push(ways[n] / 80), calm();
        t.let_go();
        calm();
    }
}

TEST_CASE("twin throttle: the switch works while the other hand holds the handle") {
    Twin t;
    t.take();
    t.push(0.4f);
    t.choose(2);
    CHECK(t.c->held_by(1) == 0);
    CHECK(t.left() == Approx(0.4f).epsilon(0.01));
    CHECK(t.right() == Approx(0.4f).epsilon(0.01));
    t.push(0.2f);
    CHECK(t.left() == Approx(0.4f).epsilon(0.01));
    CHECK(t.right() == Approx(0.6f).epsilon(0.01));
    t.hands[1].state.lower = true;
    t.step();
    CHECK(t.c->channels().at("t.lower").value == 1);
}

TEST_CASE("twin throttle: the knob of the switch is moved with the trigger") {
    Twin t;
    const auto drag = [&](float by) {
        HandFrame& h = t.hands[0];
        const Vec3 at = t.world(t.control().pinch().center);
        const auto put = [&](Vec3 v) { h.state.palm = h.aim = translation(v), h.fingertip = v; };
        put(at);
        h.state.trigger = 0;
        t.step();
        h.state.trigger = 1;
        t.step();
        for (int i = 1; i <= 20; ++i) put(at + Vec3{by * static_cast<float>(i) / 20, 0, 0}), t.step();
        h.state.trigger = 0;
        t.step();
        put({0, 5, 0});
        t.step();
    };
    drag(0.029f);
    CHECK(t.side() > 0);
    drag(-0.029f);
    CHECK(t.side() == 0);
    drag(-0.1f);
    CHECK(t.side() < 0);
    drag(0.1f);  // from one end to the other
    CHECK(t.side() > 0);
}

TEST_CASE("twin throttle: the hand that holds it chooses by moving sideways") {
    for (const bool on : {true, false}) {
        Twin t({{"slide", on}, {"initial", 0.5}});
        const auto aside = [&](float by, float forward = 0, float tremble = 0) {
            const Vec3 from = t.hands[1].state.palm.p;
            for (int i = 1; i <= 40; ++i) {
                const float share = static_cast<float>(i) / 40;
                t.hands[1].state.palm.p = from + Vec3{by * share, 0, -forward * share + (i % 2 ? tremble : 0)};
                t.step();
            }
        };
        const auto name = [&] {
            Decoration d;
            t.control().decorate(d);
            for (const Label& l : d.labels)
                if (l.on_light) return l.text;
            return std::string();
        };
        t.take();
        aside(0.015f);
        CHECK(name() == "L+R");
        aside(0.015f, 0, 0.002f);
        CHECK(name() == (on ? "R" : "L+R"));
        aside(0.10f);  // far beyond the end
        CHECK(name() == (on ? "R" : "L+R"));
        aside(-0.028f);  // and at once back
        CHECK(name() == "L+R");
        aside(-0.03f);
        CHECK(name() == (on ? "L" : "L+R"));
        CHECK(t.left() == Approx(0.5f).epsilon(0.02));
        CHECK(t.right() == Approx(0.5f).epsilon(0.02));
        aside(0.03f);
        CHECK(name() == "L+R");
        for (const float way : {0.07f, -0.14f, 0.14f}) aside(way * 0.35f, way);  // the arc of an arm that only pushes
        CHECK(name() == "L+R");
        CHECK(t.c->held_by(1) == 0);
    }
}

TEST_CASE("twin throttle: the handle turns about the palm, for each hand to its own side") {
    const auto types = load_control_types(kRoot / "assets/controls");
    json p = types.at("throttle_twin").params;
    const auto make = [&](float degrees) { return p["handle_deg"] = degrees, make_control("twin_lever", p); };
    const auto a = make(30), b = make(60);  // 30: as the model is
    for (int hand = 0; hand < 2; ++hand) {
        const char* side = hand ? "handle_right" : "handle_left";
        CHECK(length(a->part(side).apply({0.1f, 0, 0}) - Vec3{0.1f, 0, 0}) < 1e-4f);
        const Pose before = a->hand_anchor(hand), after = b->hand_anchor(hand);
        CHECK(length(before.p - after.p) < 1e-4f);
        CHECK(dot(before.rotate({0, 0, -1}), after.rotate({0, 0, -1})) < 0.95f);
        CHECK(length(b->part(side).apply(before.p) - after.p) < 1e-4f);
        CHECK(length(b->part(side).rotate(before.rotate({0, 0, -1})) - after.rotate({0, 0, -1})) < 1e-4f);
    }
}

TEST_CASE("twin throttle: wrong settings") {
    CHECK_THROWS(Twin({{"levers", "none"}}));
}

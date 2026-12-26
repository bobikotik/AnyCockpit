#include <doctest.h>

#include "interact/cockpit.h"

using namespace anycockpit;
using doctest::Approx;
using nlohmann::json;

namespace {

const std::filesystem::path kRoot = ANYCOCKPIT_ROOT;

struct Brake {
    Profile profile;
    std::unique_ptr<Cockpit> c;
    std::array<HandFrame, 2> hands;
    Vec3 pivot{0, 0.05f, 0.15f}, palm{0, 0.1054f, -0.0453f};
    float at_degrees = 0;

    explicit Brake(const json& params = json::object()) {
        profile.controls = {{"brake", "handbrake_basic", translation({0.3f, -0.6f, -0.2f}), params}};
        c = std::make_unique<Cockpit>(profile, load_control_types(kRoot / "assets/controls"));
        c->seat({});
        for (HandFrame& h : hands) h.valid = true, h.state.palm = h.aim = translation({0, 5, 0}), h.fingertip = {0, 5, 0};
        step();
    }
    void step(int frames = 1) {
        for (int i = 0; i < frames; ++i) c->update(hands, 1 / 72.0f);
    }
    void place(float degrees) {
        at_degrees = degrees;
        const Pose turned = translation(pivot) * rotation({1, 0, 0}, degrees) * translation(pivot * -1.0f);
        hands[1].state.palm = c->world(c->instances()[0]) * translation(turned.apply(palm));
    }
    void take() {
        place(at("brake.value") * 35);
        hands[1].grip = 0;
        step();
        hands[1].grip = 1;
        step();
        REQUIRE(c->held_by(1) == 0);
    }
    void go(float degrees) {
        const float from = at_degrees;
        for (int i = 1; i <= 40; ++i) place(from + (degrees - from) * static_cast<float>(i) / 40), step();
    }
    void let_go() { hands[1].grip = 0, step(); }
    float at(const std::string& channel) { return c->channels().at(channel).value; }
};

}  // namespace

TEST_CASE("handbrake with a lock: stays on its teeth, goes down only with the button") {
    Brake b;
    CHECK(b.at("brake.value") == 0);
    b.take();
    b.go(24.5f);
    CHECK(b.at("brake.value") == Approx(0.7f).epsilon(0.01));
    CHECK(b.at("brake.on") == 1);
    b.go(10);  // the teeth hold it against the hand
    CHECK(b.at("brake.value") == Approx(0.7f).epsilon(0.01));
    b.let_go();
    b.step(100);
    CHECK(b.at("brake.value") == Approx(9 / 14.0f).epsilon(0.001));  // on the tooth below
    CHECK(b.at("brake.on") == 1);

    b.take();
    b.hands[1].state.lower = true;
    b.go(0);
    CHECK(b.at("brake.value") == Approx(0).epsilon(0.01));
    CHECK(b.at("brake.on") == 0);
    CHECK(b.at("brake.lower") == 0);  // the game does not get it
    b.hands[1].state.lower = false;
    b.let_go();
    CHECK(b.at("brake.value") == 0);
}

TEST_CASE("handbrake with a lock: pressing the button lets it go to where the hand already is") {
    Brake b;
    b.take();
    b.go(35);
    CHECK(b.at("brake.value") == Approx(1));
    b.go(7);
    CHECK(b.at("brake.value") == Approx(1));
    b.hands[1].state.lower = true;
    b.step();
    CHECK(b.at("brake.value") == Approx(0.2f).epsilon(0.02));
}

TEST_CASE("handbrake without a lock: follows the hand and falls when let go") {
    Brake b(json{{"lock", false}});
    b.take();
    b.go(28);
    CHECK(b.at("brake.value") == Approx(0.8f).epsilon(0.01));
    b.go(14);
    CHECK(b.at("brake.value") == Approx(0.4f).epsilon(0.01));
    b.hands[1].state.lower = true;
    b.step();
    CHECK(b.at("brake.lower") == 1);
    CHECK(b.at("brake.value") == Approx(0.4f).epsilon(0.01));
    b.let_go();
    b.step(15);
    CHECK(b.at("brake.value") == 0);
    CHECK(b.at("brake.on") == 0);
}

TEST_CASE("handbrake: a pull past the end does not have to be undone") {
    Brake b(json{{"lock", false}});
    b.take();
    b.go(60);
    CHECK(b.at("brake.value") == Approx(1));
    b.go(42.5f);
    CHECK(b.at("brake.value") == Approx(0.5f).epsilon(0.02));
}
